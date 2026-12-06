// GStreamer pipelines: hardware H.264 decode into a QML item, and decoded audio into PipeWire.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

typedef struct _GstElement GstElement;
class QQuickItem;

namespace media {
// Call once before the QML engine loads (registers the GstGLQt6VideoItem QML type).
void init(int *argc, char ***argv);
}

class VideoPipeline : public QObject {
    Q_OBJECT
public:
    explicit VideoPipeline(QObject *parent = nullptr);
    ~VideoPipeline() override;

    void setItem(QQuickItem *item);   // the GstGLQt6VideoItem that shows this phone
    void start();                     // (re)build the pipeline; needs an item
    void stop();
    void push(const QByteArray &annexB, quint64 ptsUs);
    bool running() const { return m_pipeline != nullptr; }

signals:
    void needKeyframe();              // decoder (re)started or lost sync

private:
    void onBusError(const QString &message);
    QPointer<QQuickItem> m_item;
    GstElement *m_pipeline = nullptr;
    GstElement *m_src = nullptr;
    bool m_waitIdr = true;
    bool m_rebuildPending = false;
};

class AudioPipeline : public QObject {
    Q_OBJECT
public:
    // config is the AUDIO_CONFIG JSON (see PROTOCOL.md).
    explicit AudioPipeline(const QVariantMap &config, QObject *parent = nullptr);
    ~AudioPipeline() override;

    void push(const QByteArray &data, quint64 ptsUs);
    void setDucked(bool ducked);
    QString purpose() const { return m_purpose; }
    bool ok() const { return m_pipeline != nullptr; }

private:
    GstElement *m_pipeline = nullptr;
    GstElement *m_src = nullptr;
    GstElement *m_volume = nullptr;
    QString m_purpose;
};
