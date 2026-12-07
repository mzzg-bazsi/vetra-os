#include "SystemControl.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QLoggingCategory>
#include <QNetworkInterface>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <functional>
#include <QStorageInfo>

#include "Settings.h"

Q_LOGGING_CATEGORY(lcSys, "vetra.system")

namespace {
constexpr auto kEqSink = "vetra_eq";                       // node.name in 20-vetra-eq.conf
constexpr auto kHelper = "/usr/lib/vetra/vetra-helper";    // root helper, allowed via sudoers
constexpr auto kMfiDir = "/var/lib/vetra/mfi";
constexpr auto kSplashStaging = "/run/vetra/splash.png";   // the only path the helper accepts

// Fire-and-forget command; finished(ok, stdout) is optional.
void run(const QString &program, const QStringList &args,
         std::function<void(bool, const QString &)> finished = {}, QObject *ctx = nullptr) {
    auto *p = new QProcess(ctx);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, p, [p, finished](int code, QProcess::ExitStatus st) {
        if (finished) finished(st == QProcess::NormalExit && code == 0, QString::fromUtf8(p->readAll()).trimmed());
        p->deleteLater();
    });
    QObject::connect(p, &QProcess::errorOccurred, p, [p, finished, program](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            qCWarning(lcSys) << "cannot start" << program;
            if (finished) finished(false, QStringLiteral("%1 nem indítható").arg(program));
            p->deleteLater();
        }
    });
    p->start(program, args);
}

QString readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

// nmcli -t escapes ':' and '\' with a backslash.
QStringList splitTerse(const QString &line) {
    QStringList out;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == '\\' && i + 1 < line.size()) {
            cur += line[++i];
        } else if (c == ':') {
            out << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    out << cur;
    return out;
}
} // namespace

// ------------------------------------------------------------------ audio

namespace {
QString outputLabel(const QString &name, const QString &description) {
    const QString n = name.toLower();
    if (n.contains("hdmi")) return QStringLiteral("HDMI");
    if (n.contains("headphones") || n.contains("analog") || n.contains("bcm2835"))
        return QStringLiteral("3,5 mm jack");
    if (n.startsWith("bluez")) return QStringLiteral("Bluetooth: ") + description;
    return description.isEmpty() ? name : description;
}

// pw-dump stores metadata values either as a JSON object or as a JSON string.
QString metadataName(const QJsonValue &v) {
    if (v.isObject()) return v.toObject().value("name").toString();
    return QJsonDocument::fromJson(v.toString().toUtf8()).object().value("name").toString();
}
} // namespace


AudioControl::AudioControl(Settings *settings, QObject *parent) : QObject(parent), m_settings(settings) {
    m_eqDebounce.setSingleShot(true);
    m_eqDebounce.setInterval(60);   // slider drags send many values; pw-cli once per frame-ish
    connect(&m_eqDebounce, &QTimer::timeout, this, &AudioControl::applyEq);
    connect(settings, &Settings::changed, this, [this](const QString &key) {
        if (key == "audioVolume" || key == "audioMuted") applyVolume();
        else if (key.startsWith("eq")) m_eqDebounce.start();
    });
}

void AudioControl::applyAll() {
    // The jack's own mixer goes up to +4 dB and clips; PipeWire does the volume in software
    // (51-vetra-soft-volume.conf), so keep the hardware at unity gain.
    run("amixer", {"-q", "-c", "Headphones", "sset", "PCM", "0dB"}, {}, this);
    applyOutput();
    applyEq();
}


void AudioControl::refreshOutputs() {
    run("pw-dump", {}, [this](bool ok, const QString &out) {
        if (!ok) return;
        QString current;
        QList<QPair<QString, QString>> sinks;   // node.name, label
        for (const QJsonValue &v : QJsonDocument::fromJson(out.toUtf8()).array()) {
            const QJsonObject o = v.toObject();
            const QString type = o.value("type").toString();
            if (type == "PipeWire:Interface:Node") {
                const QJsonObject props = o["info"].toObject()["props"].toObject();
                const QString name = props["node.name"].toString();
                if (props["media.class"].toString() == "Audio/Sink" && name != kEqSink)
                    sinks.append({name, outputLabel(name, props["node.description"].toString())});
            } else if (type == "PipeWire:Interface:Metadata") {
                for (const QJsonValue &m : o["metadata"].toArray()) {
                    const QJsonObject e = m.toObject();
                    if (e["key"].toString() == "default.audio.sink") current = metadataName(e["value"]);
                }
            }
        }
        QVariantList list;
        for (const auto &[name, label] : sinks)
            list.append(QVariantMap{{"name", name}, {"label", label}, {"active", name == current}});
        if (list != m_outputs) {
            m_outputs = list;
            emit outputsChanged();
        }
    }, this);
}

void AudioControl::setOutput(const QString &nodeName) {
    m_settings->set("audioOutput", nodeName);
    applyOutput();
}

void AudioControl::applyOutput() {
    const QString wanted = m_settings->value("audioOutput").toString();
    if (wanted.isEmpty()) {   // automatic: whatever WirePlumber picked
        applyVolume();
        refreshOutputs();
        return;
    }
    // wpctl set-default wants the node id, which changes when PipeWire restarts.
    run("pw-dump", {}, [this, wanted](bool ok, const QString &out) {
        int id = -1;
        if (ok) {
            for (const QJsonValue &v : QJsonDocument::fromJson(out.toUtf8()).array()) {
                const QJsonObject o = v.toObject();
                if (o.value("type").toString() == "PipeWire:Interface:Node" &&
                    o["info"].toObject()["props"].toObject()["node.name"].toString() == wanted)
                    id = o.value("id").toInt();
            }
        }
        if (id < 0) {
            qCWarning(lcSys) << "audio output" << wanted << "not present";
            applyVolume();
            refreshOutputs();
            return;
        }
        run("wpctl", {"set-default", QString::number(id)}, [this](bool, const QString &) {
            applyVolume();   // the volume belongs to the sink, so set it on the new one
            refreshOutputs();
        }, this);
    }, this);
}

void AudioControl::applyVolume() {
    // By node id, not @DEFAULT_AUDIO_SINK@: with the EQ smart filter in front that resolved to the
    // filter, so the jack itself stayed at its own (muted) state. The EQ is kept at unity.
    const QString volume = QString::number(m_settings->value("audioVolume").toInt() / 100.0, 'f', 2);
    const QString mute = m_settings->value("audioMuted").toBool() ? "1" : "0";
    run("pw-dump", {}, [this, volume, mute](bool ok, const QString &out) {
        if (!ok) return;
        QString current;
        QMap<QString, int> ids;   // node.name -> id of every output (EQ included)
        for (const QJsonValue &v : QJsonDocument::fromJson(out.toUtf8()).array()) {
            const QJsonObject o = v.toObject();
            const QString type = o.value("type").toString();
            if (type == "PipeWire:Interface:Node") {
                const QJsonObject props = o["info"].toObject()["props"].toObject();
                if (props["media.class"].toString() == "Audio/Sink")
                    ids.insert(props["node.name"].toString(), o.value("id").toInt());
            } else if (type == "PipeWire:Interface:Metadata") {
                for (const QJsonValue &m : o["metadata"].toArray()) {
                    const QJsonObject e = m.toObject();
                    if (e["key"].toString() == "default.audio.sink") current = metadataName(e["value"]);
                }
            }
        }
        if (ids.contains(kEqSink)) {
            const QString eq = QString::number(ids.take(kEqSink));
            run("wpctl", {"set-volume", eq, "1.0"}, {}, this);
            run("wpctl", {"set-mute", eq, "0"}, {}, this);
        }
        // The chosen output, else every hardware output (there is normally just the jack).
        const QList<int> targets = ids.contains(current) ? QList<int>{ids.value(current)} : ids.values();
        for (int id : targets) {
            run("wpctl", {"set-volume", QString::number(id), volume}, {}, this);
            run("wpctl", {"set-mute", QString::number(id), mute}, {}, this);
        }
    }, this);
}

constexpr int kEqBands = 8;   // eq0..eq7 in 20-vetra-eq.conf

void AudioControl::applyEq() {
    double gain[kEqBands];
    QString gains;
    for (int band = 0; band < kEqBands; ++band) {
        gain[band] = m_settings->value(QStringLiteral("eq%1").arg(band)).toDouble();
        gains += QStringLiteral(" \"eq%1:Gain\" %2").arg(band).arg(gain[band], 0, 'f', 1);
    }
    // Turn the whole signal down by the largest boost, so boosted bands do not clip. Octave-spaced
    // bands overlap: a neighbour adds roughly half its boost at this band's centre.
    double maxBoost = 0;
    for (int band = 0; band < kEqBands; ++band) {
        double b = gain[band];
        if (band > 0) b += std::max(0.0, gain[band - 1]) / 2;
        if (band + 1 < kEqBands) b += std::max(0.0, gain[band + 1]) / 2;
        maxBoost = std::max(maxBoost, b);
    }
    const QString params = QStringLiteral("{ params = [ \"pre:Mult\" %1%2 ] }")
                               .arg(std::pow(10.0, -maxBoost / 20.0), 0, 'f', 4)
                               .arg(gains);
    // The filter node id changes when PipeWire restarts, so look it up each time (cheap, async).
    run("pw-dump", {}, [this, params](bool ok, const QString &out) {
        if (!ok) return;
        for (const QJsonValue &v : QJsonDocument::fromJson(out.toUtf8()).array()) {
            const QJsonObject o = v.toObject();
            if (o.value("type").toString() == "PipeWire:Interface:Node" &&
                o["info"].toObject()["props"].toObject()["node.name"].toString() == kEqSink) {
                run("pw-cli", {"s", QString::number(o.value("id").toInt()), "Props", params}, {}, this);
                return;
            }
        }
        qCWarning(lcSys) << "EQ node" << kEqSink << "not found";
    }, this);
}

// ------------------------------------------------------------------ display

DisplayControl::DisplayControl(Settings *settings, QObject *parent) : QObject(parent), m_settings(settings) {
    const QStringList devs = QDir("/sys/class/backlight").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!devs.isEmpty()) {
        m_backlight = "/sys/class/backlight/" + devs.first();
        m_max = qMax(1, readFile(m_backlight + "/max_brightness").toInt());
    }
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] { if (!m_keepAwake) setAsleep(true); });
    connect(settings, &Settings::changed, this, [this](const QString &key) {
        if (key == "displayBrightness") applyBrightness();
        else if (key == "displaySleepMinutes") restartIdleTimer();
    });
    applyBrightness();
    restartIdleTimer();
}

bool DisplayControl::userActivity() {
    restartIdleTimer();
    if (!m_asleep) return false;
    setAsleep(false);
    return true;
}

void DisplayControl::setKeepAwake(bool keep) {
    m_keepAwake = keep;
    if (keep) setAsleep(false);
    restartIdleTimer();
}

void DisplayControl::applyBrightness() {
    if (m_backlight.isEmpty() || m_asleep) return;
    // Never fully dark from the slider: 5 % minimum keeps the screen findable.
    const int pct = std::clamp(m_settings->value("displayBrightness").toInt(), 5, 100);
    QFile f(m_backlight + "/brightness");
    if (f.open(QIODevice::WriteOnly)) f.write(QByteArray::number(m_max * pct / 100));
}

void DisplayControl::setAsleep(bool asleep) {
    if (m_asleep == asleep) return;
    m_asleep = asleep;
    if (!m_backlight.isEmpty()) {
        QFile f(m_backlight + "/bl_power");
        if (f.open(QIODevice::WriteOnly)) f.write(asleep ? "4" : "0");
        if (!asleep) applyBrightness();
    }
    emit asleepChanged();
}

void DisplayControl::restartIdleTimer() {
    const int minutes = m_settings->value("displaySleepMinutes").toInt();
    if (minutes > 0) m_idle.start(minutes * 60 * 1000);
    else m_idle.stop();
}

// ------------------------------------------------------------------ wifi

WifiControl::WifiControl(QObject *parent) : QObject(parent) {
    m_poll.setInterval(10000);
    connect(&m_poll, &QTimer::timeout, this, [this] { refresh(false); });
    m_poll.start();
    refresh(false);
}

void WifiControl::scan() { refresh(true); }

void WifiControl::refresh(bool rescan) {
    run("nmcli", {"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device", "wifi", "list", "--rescan",
                  rescan ? "yes" : "no"},
        [this](bool ok, const QString &out) {
            if (!ok) return;
            run("nmcli", {"-t", "-f", "NAME,TYPE", "connection", "show"}, [this, out](bool, const QString &known) {
                QSet<QString> knownSet;
                for (const QString &l : known.split('\n')) {
                    const QStringList f = splitTerse(l);
                    if (f.size() >= 2 && f[1].contains("wireless")) knownSet.insert(f[0]);
                }
                QMap<QString, QVariantMap> best;   // one row per SSID, strongest wins
                m_current.clear();
                m_signal = 0;
                for (const QString &l : out.split('\n')) {
                    const QStringList f = splitTerse(l);
                    if (f.size() < 4 || f[1].isEmpty()) continue;
                    const bool active = f[0] == "*";
                    const int sig = f[2].toInt();
                    if (active) {
                        m_current = f[1];
                        m_signal = sig;
                    }
                    QVariantMap &row = best[f[1]];
                    if (row.isEmpty() || sig > row.value("signal").toInt() || active) {
                        row = {{"ssid", f[1]}, {"signal", sig}, {"secure", !f[3].isEmpty() && f[3] != "--"},
                               {"active", active || row.value("active").toBool()}, {"known", knownSet.contains(f[1])}};
                    }
                }
                QList<QVariantMap> rows = best.values();
                std::sort(rows.begin(), rows.end(), [](const QVariantMap &a, const QVariantMap &b) {
                    if (a.value("active") != b.value("active")) return a.value("active").toBool();
                    return a.value("signal").toInt() > b.value("signal").toInt();
                });
                m_networks.clear();
                for (const auto &r : rows) m_networks << r;
                emit networksChanged();
            }, this);
        }, this);
}

void WifiControl::connectTo(const QString &ssid, const QString &password) {
    setBusy(true);
    QStringList args = {"device", "wifi", "connect", ssid};
    if (!password.isEmpty()) args << "password" << password;
    run("nmcli", args, [this](bool ok, const QString &out) {
        setBusy(false);
        emit result(ok, ok ? QStringLiteral("Csatlakozva") : out.section('\n', -1));
        refresh(false);
    }, this);
}

void WifiControl::forget(const QString &ssid) {
    run("nmcli", {"connection", "delete", "id", ssid}, [this](bool, const QString &) { refresh(false); }, this);
}

void WifiControl::setBusy(bool b) {
    if (m_busy == b) return;
    m_busy = b;
    emit busyChanged();
}

// ------------------------------------------------------------------ system

SystemControl::SystemControl(QObject *parent) : QObject(parent) {
    auto *t = new QTimer(this);
    t->setInterval(5000);
    connect(t, &QTimer::timeout, this, &SystemControl::refreshInfo);
    t->start();
    refreshInfo();
}

QString SystemControl::version() const { return QStringLiteral(VETRA_VERSION); }

bool SystemControl::mfiInstalled() const {
    return QFileInfo::exists(QString(kMfiDir) + "/certificate.p7b") &&
           QFileInfo::exists(QString(kMfiDir) + "/identity.pk8");
}

void SystemControl::refreshInfo() {
    QStringList ips;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        if (i.flags().testFlag(QNetworkInterface::IsLoopBack) || !i.flags().testFlag(QNetworkInterface::IsUp)) continue;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol) ips << e.ip().toString();
    }
    const double temp = readFile("/sys/class/thermal/thermal_zone0/temp").toDouble() / 1000.0;
    const qint64 up = qint64(readFile("/proc/uptime").section(' ', 0, 0).toDouble());
    qint64 memTotal = 0, memAvail = 0;
    for (const QString &l : readFile("/proc/meminfo").split('\n')) {
        if (l.startsWith("MemTotal:")) memTotal = l.section(QRegularExpression("\\s+"), 1, 1).toLongLong();
        if (l.startsWith("MemAvailable:")) memAvail = l.section(QRegularExpression("\\s+"), 1, 1).toLongLong();
    }
    const QStorageInfo root = QStorageInfo::root();
    m_info = {
        {"hostname", QHostInfo::localHostName()},
        {"ip", ips.join(", ")},
        {"model", readFile("/proc/device-tree/model").remove(QChar('\0'))},
        {"temperature", temp > 0 ? QString::number(temp, 'f', 1) + " °C" : QString("–")},
        {"uptime", QStringLiteral("%1 ó %2 p").arg(up / 3600).arg((up / 60) % 60)},
        {"memory", memTotal ? QStringLiteral("%1 / %2 MB").arg((memTotal - memAvail) / 1024).arg(memTotal / 1024) : QString("–")},
        {"disk", QStringLiteral("%1 / %2 GB").arg((root.bytesTotal() - root.bytesAvailable()) / 1e9, 0, 'f', 1)
                     .arg(root.bytesTotal() / 1e9, 0, 'f', 1)},
    };
    emit infoChanged();
}

void SystemControl::reboot() { run("systemctl", {"reboot"}); }
void SystemControl::powerOff() { run("systemctl", {"poweroff"}); }
void SystemControl::restartEngines() { helper("restart-engines", {}); }
void SystemControl::exportLogs() { helper("export-logs", {}); }
void SystemControl::resetSplash() { helper("splash-reset", {}); }
void SystemControl::setHotspot(bool on) { helper("hotspot", {on ? "on" : "off"}); }

void SystemControl::findSplashImages() {
    // The helper mounts the first USB stick read-only at /run/vetra/usb (no-op without one).
    run("sudo", {"-n", kHelper, "mount-usb"}, [this](bool, const QString &) {
        m_splash.clear();
        for (const QString &dir : {QStringLiteral("/run/vetra/usb"), QStringLiteral("/boot/firmware")}) {
            const QFileInfoList files = QDir(dir).entryInfoList({"*.png", "*.jpg", "*.jpeg", "*.PNG", "*.JPG", "*.JPEG"},
                                                                 QDir::Files | QDir::Readable);
            for (const QFileInfo &f : files) {
                if (f.size() > 30 * 1024 * 1024) continue;
                m_splash << QVariantMap{{"path", f.absoluteFilePath()}, {"name", f.fileName()},
                                        {"source", dir.startsWith("/run") ? "USB" : "boot"}};
            }
        }
        emit splashCandidatesChanged();
    }, this);
}

void SystemControl::applySplash(const QString &path, int width, int height) {
    // Decode and scale here (Qt handles PNG/JPEG and EXIF orientation); the root helper
    // only ever copies our fixed staging file, so it never parses untrusted images.
    QImage img(path);
    if (img.isNull() || width <= 0 || height <= 0) {
        emit helperFinished("splash-apply", false, QStringLiteral("A kép nem olvasható"));
        return;
    }
    QImage out(width, height, QImage::Format_RGB32);
    out.fill(Qt::black);
    const QImage scaled = img.scaled(width, height, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPainter(&out).drawImage((width - scaled.width()) / 2, (height - scaled.height()) / 2, scaled);
    QDir().mkpath(QFileInfo(kSplashStaging).absolutePath());
    if (!out.save(kSplashStaging, "PNG")) {
        emit helperFinished("splash-apply", false, QStringLiteral("Nem sikerült menteni"));
        return;
    }
    helper("splash-apply", {});
}

void SystemControl::helper(const QString &action, const QStringList &args) {
    run("sudo", QStringList{"-n", kHelper, action} + args, [this, action](bool ok, const QString &out) {
        emit helperFinished(action, ok, out.section('\n', -1));
    }, this);
}
