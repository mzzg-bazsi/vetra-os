#include "EngineServer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QQuickItem>

#include "Settings.h"
#include "vetra_protocol.h"

Q_LOGGING_CATEGORY(lcEngine, "vetra.engine")

namespace proto = vetra::proto;

namespace {
QVariantMap parseJson(const QByteArray &bytes) {
    return QJsonDocument::fromJson(bytes).object().toVariantMap();
}

// Reads whole frames from a socket's buffer; returns false on a protocol violation.
// onFrame returns false to stop early (the rest stays in buffer).
template <typename F>
bool drainFrames(QLocalSocket *s, QByteArray &buffer, F &&onFrame) {
    buffer += s->readAll();
    int offset = 0;
    bool ok = true;
    while (buffer.size() - offset >= 5) {
        const auto *p = reinterpret_cast<const uint8_t *>(buffer.constData() + offset);
        const quint32 len = proto::getU32(p);
        if (len < 1 || len > proto::kMaxFrame || !proto::isEngineToShell(p[4])) {
            ok = false;
            break;
        }
        if (buffer.size() - offset < int(4 + len)) break;
        const bool more = onFrame(p[4], QByteArray(buffer.constData() + offset + 5, int(len - 1)));
        offset += int(4 + len);
        if (!more || !s->isValid()) break;   // handler may have closed it
    }
    buffer.remove(0, offset);
    return ok;
}
} // namespace

// ------------------------------------------------------------------ Engine

Engine::Engine(const QString &name, Settings *settings, QObject *parent)
    : QObject(parent), m_name(name), m_settings(settings) {
    connect(&m_video, &VideoPipeline::needKeyframe, this, [this] { send(proto::Keyframe, {}); });
    connect(settings, &Settings::changed, this, [this](const QString &key) {
        const bool mine = m_name == "carplay" ? key.startsWith("carplay") : key.startsWith("aa");
        if (mine) sendSettings();
    });
}

void Engine::attach(QLocalSocket *socket, const QByteArray &pending) {
    detach();
    m_socket = socket;
    socket->setParent(this);
    auto buffer = std::make_shared<QByteArray>(pending);
    auto read = [this, socket, buffer] {
        const bool ok = drainFrames(socket, *buffer, [this](quint8 t, const QByteArray &p) {
            handleFrame(t, p);
            return true;
        });
        if (!ok) {
            qCWarning(lcEngine) << m_name << "protocol error, dropping connection";
            socket->abort();
        }
    };
    connect(socket, &QLocalSocket::readyRead, this, read);
    connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
        if (m_socket == socket) detach();
        socket->deleteLater();
    });
    emit onlineChanged();
    if (m_screen.isValid()) sendDisplay(m_screen);
    sendSettings();
    sendJson(proto::Focus, {{"visible", m_visible}});
    if (!pending.isEmpty()) QMetaObject::invokeMethod(this, read, Qt::QueuedConnection);
}

void Engine::detach() {
    if (!m_socket) return;
    QLocalSocket *s = m_socket;
    m_socket = nullptr;
    s->disconnect(this);
    s->abort();
    s->deleteLater();
    qDeleteAll(m_audio);
    m_audio.clear();
    m_video.stop();
    setHasVideo(false);
    m_state = "idle";
    m_phone.clear();
    m_message.clear();
    emit stateChanged();
    emit onlineChanged();
}

void Engine::handleFrame(quint8 type, const QByteArray &payload) {
    switch (type) {
    case proto::State: {
        const QVariantMap m = parseJson(payload);
        const QString was = m_state;
        m_state = m.value("state", "idle").toString();
        m_phone = m.value("phone").toString();
        m_transport = m.value("transport").toString();
        m_message = m.value("message").toString();
        emit stateChanged();
        if (was == "connected" && m_state != "connected") {
            qDeleteAll(m_audio);
            m_audio.clear();
            m_video.stop();
            setHasVideo(false);
        }
        break;
    }
    case proto::VideoConfig: {
        const QVariantMap m = parseJson(payload);
        const QSize size(m.value("width").toInt(), m.value("height").toInt());
        // Only (re)build on a new size: the phone repeats its config with every keyframe, and a
        // rebuild asks for a keyframe, so rebuilding each time is an endless loop.
        if (size != m_videoSize || !m_video.running()) {
            m_videoSize = size;
            emit videoSizeChanged();
            m_video.start();
        }
        setHasVideo(m_video.running());
        break;
    }
    case proto::Video:
        if (payload.size() > 8) {
            if (!m_video.running()) {   // engine skipped VIDEO_CONFIG after a shell-side restart
                m_video.start();
                setHasVideo(m_video.running());
            }
            const auto *p = reinterpret_cast<const uint8_t *>(payload.constData());
            m_video.push(payload.mid(8), proto::getU64(p));
        }
        break;
    case proto::AudioConfig: {
        const QVariantMap m = parseJson(payload);
        const quint8 stream = quint8(m.value("stream").toUInt());
        delete m_audio.take(stream);
        auto *a = new AudioPipeline(m, this);
        if (a->ok()) {
            a->setDucked(m_ducked);
            m_audio.insert(stream, a);
        } else {
            delete a;
        }
        break;
    }
    case proto::Audio:
        if (payload.size() > 9) {
            const auto *p = reinterpret_cast<const uint8_t *>(payload.constData());
            if (AudioPipeline *a = m_audio.value(p[0])) a->push(payload.mid(9), proto::getU64(p + 1));
        }
        break;
    case proto::AudioStop:
        if (!payload.isEmpty()) delete m_audio.take(quint8(payload[0]));
        break;
    case proto::RequestFocus:
        emit focusRequested(parseJson(payload).value("focus").toBool());
        break;
    case proto::Duck:
        m_ducked = parseJson(payload).value("ducked").toBool();
        for (AudioPipeline *a : std::as_const(m_audio)) a->setDucked(m_ducked);
        break;
    case proto::Log:
        emit logLine(QString::fromUtf8(payload));
        break;
    default:
        break;
    }
}

void Engine::sendDisplay(QSize screen) {
    m_screen = screen;
    // The Pi's 7" panels are ~133 dpi (v1, 800x480) and ~210 dpi (v2, 720x1280).
    const int dpi = screen.width() * screen.height() > 800 * 600 ? 210 : 133;
    sendJson(proto::Display, {{"width", screen.width()},
                              {"height", screen.height()},
                              {"dpi", dpi},
                              {"fps", 60},
                              {"theme", m_settings->value("carplayTheme")},
                              {"rightHand", m_settings->value("carplayRightHand")}});
}

void Engine::sendSettings() { sendJson(proto::Settings, m_settings->engineSettings(m_name)); }

void Engine::attachVideo(QQuickItem *item) { m_video.setItem(item); }

void Engine::touch(int action, const QVariantList &points) {
    if (!m_socket || action < 0 || action > 3) return;
    std::vector<uint8_t> out;
    const int count = std::min<int>(int(points.size()), 10);
    out.push_back(uint8_t(action));
    out.push_back(uint8_t(count));
    for (int i = 0; i < count; ++i) {
        const QVariantMap pt = points[i].toMap();
        out.push_back(uint8_t(pt.value("id").toInt()));
        proto::putU16(out, uint16_t(std::clamp(pt.value("x").toInt(), 0, 65535)));
        proto::putU16(out, uint16_t(std::clamp(pt.value("y").toInt(), 0, 65535)));
    }
    send(proto::Touch, QByteArray(reinterpret_cast<const char *>(out.data()), int(out.size())));
}

void Engine::key(const QString &key, bool down) { sendJson(proto::Key, {{"key", key}, {"down", down}}); }

void Engine::setVisible(bool visible) {
    if (m_visible == visible) return;
    m_visible = visible;
    sendJson(proto::Focus, {{"visible", visible}});
}

void Engine::command(const QString &command) { sendJson(proto::Command, {{"command", command}}); }

void Engine::send(quint8 type, const QByteArray &payload) {
    if (!m_socket) return;
    const auto f = proto::frame(type, reinterpret_cast<const uint8_t *>(payload.constData()), size_t(payload.size()));
    m_socket->write(reinterpret_cast<const char *>(f.data()), qint64(f.size()));
}

void Engine::sendJson(quint8 type, const QVariantMap &map) {
    send(type, QJsonDocument(QJsonObject::fromVariantMap(map)).toJson(QJsonDocument::Compact));
}

void Engine::setHasVideo(bool v) {
    if (m_hasVideo == v) return;
    m_hasVideo = v;
    emit hasVideoChanged();
}

// ------------------------------------------------------------------ EngineServer

EngineServer::EngineServer(Settings *settings, QObject *parent)
    : QObject(parent),
      m_carplay(new Engine("carplay", settings, this)),
      m_aa(new Engine("androidauto", settings, this)) {
    connect(&m_server, &QLocalServer::newConnection, this, &EngineServer::onNewConnection);
    for (Engine *e : {m_carplay, m_aa}) {
        connect(e, &Engine::logLine, this, [this, e](const QString &l) { appendLog(e->name() + ": " + l); });
        connect(e, &Engine::stateChanged, this, [this, e] {
            appendLog(e->name() + ": " + e->state() + (e->message().isEmpty() ? "" : " – " + e->message()));
        });
    }
}

bool EngineServer::listen(const QString &path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QLocalServer::removeServer(path);
    m_server.setSocketOptions(QLocalServer::UserAccessOption | QLocalServer::GroupAccessOption);
    if (!m_server.listen(path)) {
        qCCritical(lcEngine) << "cannot listen on" << path << m_server.errorString();
        return false;
    }
    return true;
}

void EngineServer::setScreenSize(QSize size) {
    m_screen = size;
    for (Engine *e : {m_carplay, m_aa}) e->sendDisplay(size);
}

void EngineServer::onNewConnection() {
    while (QLocalSocket *s = m_server.nextPendingConnection()) {
        // Until HELLO arrives the socket belongs to the server; HELLO hands it to its Engine.
        s->setParent(this);
        auto buffer = std::make_shared<QByteArray>();
        auto handshake = std::make_shared<QMetaObject::Connection>();
        *handshake = connect(s, &QLocalSocket::readyRead, this, [this, s, buffer, handshake] {
            Engine *target = nullptr;
            bool gotFrame = false;
            const bool ok = drainFrames(s, *buffer, [&](quint8 t, const QByteArray &p) {
                gotFrame = true;
                const QString name = t == proto::Hello ? parseJson(p).value("engine").toString() : QString();
                target = name == "carplay" ? m_carplay : name == "androidauto" ? m_aa : nullptr;
                return false;   // only the first frame is ours
            });
            if (!ok || (gotFrame && !target)) {
                qCWarning(lcEngine) << "first frame was not a valid HELLO";
                s->abort();
                return;
            }
            if (!target) return;   // HELLO not complete yet
            disconnect(*handshake);
            target->attach(s, *buffer);
        });
        connect(s, &QLocalSocket::disconnected, this, [s, handshake] {
            if (*handshake) s->deleteLater();   // never handed to an Engine
        });
    }
}

void EngineServer::appendLog(const QString &line) {
    m_log.append(QDateTime::currentDateTime().toString("HH:mm:ss ") + line);
    if (m_log.size() > 300) m_log.removeFirst();
    emit logChanged();
}
