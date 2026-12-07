#include "Media.h"

#include <QLoggingCategory>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRunnable>
#include <QTimer>

#include <gst/app/gstappsrc.h>
#include <gst/gst.h>

Q_LOGGING_CATEGORY(lcMedia, "vetra.media")

namespace media {
void init(int *argc, char ***argv) {
    gst_init(argc, argv);
    // Creating the sink once loads the plugin, which registers GstGLQt6VideoItem for QML.
    if (GstElement *sink = gst_element_factory_make("qml6glsink", nullptr)) {
        gst_object_unref(sink);
    } else {
        qCCritical(lcMedia) << "qml6glsink missing (gstreamer1.0-qt6): no phone video";
    }
}
}

namespace {

bool hasElement(const char *name) {
    GstElementFactory *f = gst_element_factory_find(name);
    if (f) gst_object_unref(f);
    return f != nullptr;
}

// True when an Annex-B access unit contains an IDR slice or SPS (a point the decoder can start at).
bool startsDecodable(const QByteArray &au) {
    const auto *p = reinterpret_cast<const uint8_t *>(au.constData());
    const int n = au.size();
    for (int i = 0; i + 3 < n; ++i) {
        if (p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1) {
            const int type = p[i + 3] & 0x1f;
            if (type == 5 || type == 7) return true;
            i += 2;
        }
    }
    return false;
}

GstBuffer *bufferFrom(const QByteArray &data, quint64 ptsUs) {
    GstBuffer *buf = gst_buffer_new_memdup(data.constData(), gsize(data.size()));
    if (ptsUs) GST_BUFFER_PTS(buf) = ptsUs * GST_USECOND;
    return buf;
}

class SetPlaying : public QRunnable {
public:
    explicit SetPlaying(GstElement *p) : m_p(GST_ELEMENT(gst_object_ref(p))) {}
    ~SetPlaying() override { gst_object_unref(m_p); }
    void run() override { gst_element_set_state(m_p, GST_STATE_PLAYING); }
private:
    GstElement *m_p;
};

template <typename F>
void watchErrors(GstElement *pipeline, F onError) {
    GstBus *bus = gst_element_get_bus(pipeline);
    auto *fn = new F(std::move(onError));
    gst_bus_add_watch_full(bus, G_PRIORITY_DEFAULT, [](GstBus *, GstMessage *msg, gpointer data) -> gboolean {
        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *err = nullptr;
            gchar *dbg = nullptr;
            gst_message_parse_error(msg, &err, &dbg);
            QString text = QString::fromUtf8(err ? err->message : "unknown");
            qCWarning(lcMedia) << GST_OBJECT_NAME(msg->src) << text << (dbg ? dbg : "");
            g_clear_error(&err);
            g_free(dbg);
            (*static_cast<F *>(data))(text);
        }
        return G_SOURCE_CONTINUE;
    }, fn, [](gpointer data) { delete static_cast<F *>(data); });
    gst_object_unref(bus);
}

void destroyPipeline(GstElement *&pipeline, GstElement *&src) {
    if (!pipeline) return;
    GstBus *bus = gst_element_get_bus(pipeline);
    gst_bus_remove_watch(bus);
    gst_object_unref(bus);
    gst_element_set_state(pipeline, GST_STATE_NULL);
    if (src) gst_object_unref(src);
    gst_object_unref(pipeline);
    pipeline = nullptr;
    src = nullptr;
}

} // namespace

// ------------------------------------------------------------------ video

VideoPipeline::VideoPipeline(QObject *parent) : QObject(parent) {}
VideoPipeline::~VideoPipeline() { stop(); }

void VideoPipeline::setItem(QQuickItem *item) {
    if (m_item == item) return;
    m_item = item;
    if (running()) start();
}

void VideoPipeline::start() {
    stop();
    if (!m_item || !m_item->window()) {
        qCWarning(lcMedia) << "video item not ready; pipeline not started";
        return;
    }
    // Software decoding: 800x480 H.264 is light for the Pi 4's CPU, and the Pi 4's hardware decoder
    // (bcm2835-codec) wedges on current kernels when it is restarted (green picture, then a process
    // the kernel cannot kill). Overridable from the unit's environment for testing on a device.
    QByteArray decoder = qgetenv("VETRA_VIDEO_DECODER");
    // Colour conversion on the CPU: videoconvert honours the stream's range/matrix, the GL
    // converter showed the phone's limited-range video washed out (grey blacks, pale colours).
    if (decoder.isEmpty()) decoder = "avdec_h264 max-threads=3 ! videoconvert ! video/x-raw,format=RGBA";
    QByteArray upload = qgetenv("VETRA_VIDEO_UPLOAD");
    if (upload.isEmpty()) upload = "glupload ! glcolorconvert";
    const QByteArray desc =
        "appsrc name=src is-live=true format=time do-timestamp=true max-bytes=8388608 "
        "caps=video/x-h264,stream-format=byte-stream,alignment=au "
        "! h264parse ! " + decoder + " ! " + upload + " ! qml6glsink name=sink sync=false";
    qCInfo(lcMedia) << "video pipeline:" << desc;
    GError *err = nullptr;
    m_pipeline = gst_parse_launch(desc.constData(), &err);
    if (!m_pipeline) {
        qCCritical(lcMedia) << "video pipeline:" << (err ? err->message : "?");
        g_clear_error(&err);
        return;
    }
    m_src = gst_bin_get_by_name(GST_BIN(m_pipeline), "src");
    GstElement *sink = gst_bin_get_by_name(GST_BIN(m_pipeline), "sink");
    g_object_set(sink, "widget", m_item.data(), nullptr);
    gst_object_unref(sink);
    watchErrors(m_pipeline, [this](const QString &m) { onBusError(m); });
    gst_element_set_state(m_pipeline, GST_STATE_READY);
    m_item->window()->scheduleRenderJob(new SetPlaying(m_pipeline), QQuickWindow::BeforeSynchronizingStage);
    m_waitIdr = true;
    emit needKeyframe();
}

void VideoPipeline::stop() { destroyPipeline(m_pipeline, m_src); }

void VideoPipeline::push(const QByteArray &annexB, quint64 ptsUs) {
    if (!m_src) return;
    // appsrc keeps queueing past max-bytes: if the decoder falls behind, memory fills until the Pi
    // freezes. Drop the backlog instead and restart from the next keyframe.
    if (gst_app_src_get_current_level_bytes(GST_APP_SRC(m_src)) > 4 * 1024 * 1024) {
        if (!m_waitIdr) qCWarning(lcMedia) << "video decoder behind; dropping until the next keyframe";
        m_waitIdr = true;
        emit needKeyframe();
    }
    if (m_waitIdr) {
        if (!startsDecodable(annexB)) return;   // a P-frame without its reference only shows garbage
        m_waitIdr = false;
    }
    gst_app_src_push_buffer(GST_APP_SRC(m_src), bufferFrom(annexB, ptsUs));
}

void VideoPipeline::onBusError(const QString &) {
    // Rebuild outside the bus callback, at most once a second so a failing decoder cannot spin.
    if (m_rebuildPending) return;
    m_rebuildPending = true;
    QTimer::singleShot(1000, this, [this] {
        m_rebuildPending = false;
        if (m_item) start();
    });
}

// ------------------------------------------------------------------ audio

namespace {
GstCaps *audioCaps(const QVariantMap &c) {
    const QString codec = c.value("codec").toString();
    const int rate = c.value("rate", 48000).toInt();
    const int channels = c.value("channels", 2).toInt();
    const QByteArray codecData = QByteArray::fromBase64(c.value("codecData").toByteArray());

    GstCaps *caps = nullptr;
    if (codec == "pcm") {
        const int bits = c.value("bits", 16).toInt();
        caps = gst_caps_new_simple("audio/x-raw", "format", G_TYPE_STRING, bits == 24 ? "S24LE" : "S16LE",
                                   "layout", G_TYPE_STRING, "interleaved", "rate", G_TYPE_INT, rate,
                                   "channels", G_TYPE_INT, channels, nullptr);
    } else if (codec == "aac" || codec == "aac-eld") {
        caps = gst_caps_new_simple("audio/mpeg", "mpegversion", G_TYPE_INT, 4, "stream-format", G_TYPE_STRING,
                                   "raw", "rate", G_TYPE_INT, rate, "channels", G_TYPE_INT, channels, nullptr);
    } else if (codec == "alac") {
        caps = gst_caps_new_simple("audio/x-alac", "rate", G_TYPE_INT, rate, "channels", G_TYPE_INT, channels,
                                   nullptr);
    } else if (codec == "opus") {
        caps = gst_caps_new_simple("audio/x-opus", "rate", G_TYPE_INT, rate, "channels", G_TYPE_INT, channels,
                                   "channel-mapping-family", G_TYPE_INT, 0, nullptr);
    } else {
        return nullptr;
    }
    if (!codecData.isEmpty()) {
        GstBuffer *cd = gst_buffer_new_memdup(codecData.constData(), gsize(codecData.size()));
        gst_caps_set_simple(caps, "codec_data", GST_TYPE_BUFFER, cd, nullptr);
        gst_buffer_unref(cd);
    }
    return caps;
}

const char *roleFor(const QString &purpose) {
    if (purpose == "navigation") return "Navigation";
    if (purpose == "voice") return "Assistant";
    if (purpose == "call") return "Communication";
    if (purpose == "alert") return "Notification";
    return "Music";
}
} // namespace

AudioPipeline::AudioPipeline(const QVariantMap &config, QObject *parent)
    : QObject(parent), m_purpose(config.value("purpose", "media").toString()) {
    GstCaps *caps = audioCaps(config);
    if (!caps) {
        qCWarning(lcMedia) << "unsupported audio codec" << config.value("codec");
        return;
    }
    const QByteArray desc = QByteArray(
        "appsrc name=src is-live=true format=time do-timestamp=true max-bytes=1048576 "
        "! queue max-size-time=1000000000 leaky=downstream ! decodebin ! audioconvert ! audioresample "
        // Jitter buffer: hold back this much decoded audio before playing; pipewiresink takes
        // buffers at the graph's pace, so the cushion stays and Wi-Fi hiccups do not stutter.
        "! queue max-size-buffers=0 max-size-bytes=0 max-size-time=2000000000 min-threshold-time="
        + QByteArray::number(m_purpose == "media" ? 400000000 : 120000000) + " "
        // sync=false: the phone already paces the stream in real time, and with this live appsrc a
        // syncing pipewiresink waited on the clock and played nothing.
        "! volume name=vol ! pipewiresink client-name=vetra sync=false stream-properties=\"props,media.role=")
        + roleFor(m_purpose) + "\"";
    GError *err = nullptr;
    m_pipeline = gst_parse_launch(desc.constData(), &err);
    if (!m_pipeline) {
        qCCritical(lcMedia) << "audio pipeline:" << (err ? err->message : "?");
        g_clear_error(&err);
        gst_caps_unref(caps);
        return;
    }
    m_src = gst_bin_get_by_name(GST_BIN(m_pipeline), "src");
    m_volume = gst_bin_get_by_name(GST_BIN(m_pipeline), "vol");
    gst_app_src_set_caps(GST_APP_SRC(m_src), caps);
    gst_caps_unref(caps);
    watchErrors(m_pipeline, [](const QString &) {});
    const GstStateChangeReturn r = gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
    qCWarning(lcMedia) << "audio stream" << m_purpose << config.value("codec") << config.value("rate")
                       << "state change:" << r;
}

AudioPipeline::~AudioPipeline() {
    if (m_volume) gst_object_unref(m_volume);
    m_volume = nullptr;
    destroyPipeline(m_pipeline, m_src);
}

void AudioPipeline::push(const QByteArray &data, quint64 ptsUs) {
    if (!m_src) return;
    // Bounded like the video: a stalled audio pipeline must not eat the Pi's memory.
    if (gst_app_src_get_current_level_bytes(GST_APP_SRC(m_src)) > 1024 * 1024) return;
    gst_app_src_push_buffer(GST_APP_SRC(m_src), bufferFrom(data, ptsUs));
}

void AudioPipeline::setDucked(bool ducked) {
    if (m_volume && m_purpose == "media") g_object_set(m_volume, "volume", ducked ? 0.3 : 1.0, nullptr);
}
