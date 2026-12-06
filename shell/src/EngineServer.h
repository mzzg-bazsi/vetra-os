// Accepts phone-engine connections (protocol/PROTOCOL.md) and exposes one Engine object per
// phone system to QML. The Engine objects live for the whole run; a socket attaches when the
// engine process connects.
#pragma once

#include <QHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QSize>

#include "Media.h"

class QQuickItem;
class Settings;

class Engine : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool online READ online NOTIFY onlineChanged)          // engine process is running
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)          // idle/waiting/connecting/connected/error
    Q_PROPERTY(QString phone READ phone NOTIFY stateChanged)
    Q_PROPERTY(QString transport READ transport NOTIFY stateChanged)
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(QSize videoSize READ videoSize NOTIFY videoSizeChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY hasVideoChanged)
public:
    Engine(const QString &name, Settings *settings, QObject *parent);

    QString name() const { return m_name; }
    bool online() const { return m_socket != nullptr; }
    QString state() const { return m_state; }
    QString phone() const { return m_phone; }
    QString transport() const { return m_transport; }
    QString message() const { return m_message; }
    bool connected() const { return m_state == QLatin1String("connected"); }
    QSize videoSize() const { return m_videoSize; }
    bool hasVideo() const { return m_hasVideo; }

    void attach(QLocalSocket *socket, const QByteArray &pending);   // after HELLO
    void handleFrame(quint8 type, const QByteArray &payload);
    void sendDisplay(QSize screen);
    void sendSettings();

    Q_INVOKABLE void attachVideo(QQuickItem *item);   // the GstGLQt6VideoItem for this phone
    // action: 0 down, 1 move, 2 up, 3 cancel. points: [{id, x, y}] already in video pixels.
    Q_INVOKABLE void touch(int action, const QVariantList &points);
    Q_INVOKABLE void key(const QString &key, bool down);
    Q_INVOKABLE void setVisible(bool visible);
    Q_INVOKABLE void command(const QString &command);

signals:
    void onlineChanged();
    void stateChanged();
    void videoSizeChanged();
    void hasVideoChanged();
    void focusRequested(bool focus);
    void logLine(const QString &line);

private:
    void send(quint8 type, const QByteArray &payload);
    void sendJson(quint8 type, const QVariantMap &map);
    void detach();
    void setHasVideo(bool v);

    QString m_name;
    Settings *m_settings;
    QPointer<QLocalSocket> m_socket;
    QString m_state = "idle", m_phone, m_transport, m_message;
    QSize m_videoSize, m_screen;
    bool m_hasVideo = false;
    bool m_visible = false;
    bool m_ducked = false;
    VideoPipeline m_video;
    QHash<quint8, AudioPipeline *> m_audio;
};

class EngineServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(Engine *carplay READ carplay CONSTANT)
    Q_PROPERTY(Engine *androidAuto READ androidAuto CONSTANT)
    Q_PROPERTY(QStringList log READ log NOTIFY logChanged)
public:
    EngineServer(Settings *settings, QObject *parent = nullptr);
    bool listen(const QString &path);
    void setScreenSize(QSize size);

    Engine *carplay() const { return m_carplay; }
    Engine *androidAuto() const { return m_aa; }
    QStringList log() const { return m_log; }

signals:
    void logChanged();

private:
    void onNewConnection();
    void appendLog(const QString &line);

    QLocalServer m_server;
    Engine *m_carplay;
    Engine *m_aa;
    QSize m_screen;
    QStringList m_log;
};
