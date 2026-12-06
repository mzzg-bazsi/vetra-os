// Vetra Android Auto engine - one phone session (USB or wireless) on top of aasdk.
//
// The control flow and service set follow openauto's autoapp (AndroidAutoEntity and the
// Service/* classes, github.com/opencardev/openauto, GPL-3.0, (C) 2018 f1x.studio / Michal
// Szwaj and contributors). Instead of decoding and playing anything, each service hands the
// phone's H.264 and PCM to the Vetra shell, which owns the screen, decoders and audio output.
#include "Session.hpp"

#include "ShellLink.hpp"

#include <aasdk/Channel/Bluetooth/BluetoothService.hpp>
#include <aasdk/Channel/Control/ControlServiceChannel.hpp>
#include <aasdk/Channel/InputSource/InputSourceService.hpp>
#include <aasdk/Channel/MediaSink/Audio/Channel/GuidanceAudioChannel.hpp>
#include <aasdk/Channel/MediaSink/Audio/Channel/MediaAudioChannel.hpp>
#include <aasdk/Channel/MediaSink/Audio/Channel/SystemAudioChannel.hpp>
#include <aasdk/Channel/MediaSink/Video/Channel/VideoChannel.hpp>
#include <aasdk/Channel/SensorSource/SensorSourceService.hpp>
#include <aasdk/Messenger/Cryptor.hpp>
#include <aasdk/Messenger/MessageInStream.hpp>
#include <aasdk/Messenger/MessageOutStream.hpp>
#include <aasdk/Messenger/Messenger.hpp>
#include <aasdk/Transport/SSLWrapper.hpp>

#include <aap_protobuf/service/bluetooth/message/BluetoothPairingResponse.pb.h>
#include <aap_protobuf/service/control/message/AudioFocusNotification.pb.h>
#include <aap_protobuf/service/control/message/AuthResponse.pb.h>
#include <aap_protobuf/service/control/message/ByeByeResponse.pb.h>
#include <aap_protobuf/service/control/message/ChannelOpenResponse.pb.h>
#include <aap_protobuf/service/control/message/NavFocusNotification.pb.h>
#include <aap_protobuf/service/control/message/PingResponse.pb.h>
#include <aap_protobuf/service/control/message/ServiceDiscoveryResponse.pb.h>
#include <aap_protobuf/service/inputsource/message/InputReport.pb.h>
#include <aap_protobuf/service/media/shared/message/Config.pb.h>
#include <aap_protobuf/service/media/sink/message/KeyBindingResponse.pb.h>
#include <aap_protobuf/service/media/source/message/Ack.pb.h>
#include <aap_protobuf/service/media/video/message/VideoFocusNotification.pb.h>
#include <aap_protobuf/service/sensorsource/message/DrivingStatus.pb.h>
#include <aap_protobuf/service/sensorsource/message/SensorBatch.pb.h>
#include <aap_protobuf/service/sensorsource/message/SensorStartResponseMessage.pb.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>

namespace vetra {
namespace {

namespace ctl = aap_protobuf::service::control::message;
namespace media = aap_protobuf::service::media;
namespace sensor = aap_protobuf::service::sensorsource::message;
using aap_protobuf::shared::MessageStatus;
using Strand = boost::asio::io_service::strand;

uint64_t nowUs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool isAbort(const aasdk::error::Error &e) { return e.getCode() == aasdk::error::ErrorCode::OPERATION_ABORTED; }

// A send promise that only reports failures.
template <class Self>
aasdk::channel::SendPromise::Pointer promiseFor(Strand &strand, std::shared_ptr<Self> self) {
    auto p = aasdk::channel::SendPromise::defer(strand);
    p->then([] {}, [self](const aasdk::error::Error &e) { self->onChannelError(e); });
    return p;
}

ctl::ChannelOpenResponse openOk() {
    ctl::ChannelOpenResponse r;
    r.set_status(MessageStatus::STATUS_SUCCESS);
    return r;
}

struct Service {
    using Pointer = std::shared_ptr<Service>;
    virtual ~Service() = default;
    virtual void start() = 0;
    virtual void stop() {}
    virtual void fill(ctl::ServiceDiscoveryResponse &response) = 0;
};

// ------------------------------------------------------------------ video

class VideoService : public Service,
                     public aasdk::channel::mediasink::video::IVideoMediaSinkServiceEventHandler,
                     public std::enable_shared_from_this<VideoService> {
public:
    VideoService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger, const DisplayInfo &display)
        : strand_(io), channel_(std::make_shared<aasdk::channel::mediasink::video::channel::VideoChannel>(strand_, messenger)) {
        // shortcut: 800x480 or 1280x720 with no margins; a non-16:9-ish panel is letterboxed by the shell.
        if (display.width > 800 || display.height > 480) {
            width_ = 1280;
            height_ = 720;
            resolution_ = media::sink::message::VIDEO_1280x720;
        }
        dpi_ = std::clamp(display.dpi, 100, 320);
    }

    int width() const { return width_; }
    int height() const { return height_; }

    void start() override {
        strand_.dispatch([this, self = shared_from_this()] { channel_->receive(self); });
    }

    void fill(ctl::ServiceDiscoveryResponse &response) override {
        auto *service = response.add_channels();
        service->set_id(static_cast<uint32_t>(channel_->getId()));
        auto *sink = service->mutable_media_sink_service();
        sink->set_available_type(media::shared::message::MEDIA_CODEC_VIDEO_H264_BP);
        sink->set_available_while_in_call(true);
        auto *config = sink->add_video_configs();
        config->set_codec_resolution(resolution_);
        config->set_frame_rate(media::sink::message::VIDEO_FPS_60);
        config->set_height_margin(0);
        config->set_width_margin(0);
        config->set_density(uint32_t(dpi_));
    }

    void onChannelOpenRequest(const ctl::ChannelOpenRequest &) override {
        channel_->sendChannelOpenResponse(openOk(), promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onMediaChannelSetupRequest(const media::shared::message::Setup &) override {
        shell().videoConfig(width_, height_);
        media::shared::message::Config response;
        response.set_status(media::shared::message::Config::STATUS_READY);
        response.set_max_unacked(1);
        response.add_configuration_indices(0);
        auto p = aasdk::channel::SendPromise::defer(strand_);
        p->then([self = shared_from_this()] { self->sendFocus(); },
                [self = shared_from_this()](const aasdk::error::Error &e) { self->onChannelError(e); });
        channel_->sendChannelSetupResponse(response, std::move(p));
        channel_->receive(shared_from_this());
    }

    void onMediaChannelStartIndication(const media::shared::message::Start &indication) override {
        session_ = indication.session_id();
        channel_->receive(shared_from_this());
    }

    void onMediaChannelStopIndication(const media::shared::message::Stop &) override {
        channel_->receive(shared_from_this());
    }

    void onMediaWithTimestampIndication(aasdk::messenger::Timestamp::ValueType timestamp,
                                        const aasdk::common::DataConstBuffer &buffer) override {
        shell().video(timestamp, buffer.cdata, buffer.size);
        ack();
        channel_->receive(shared_from_this());
    }

    // Codec configuration (SPS/PPS) arrives without a timestamp; keep it for decoder restarts.
    void onMediaIndication(const aasdk::common::DataConstBuffer &buffer) override {
        codecConfig_.assign(buffer.cdata, buffer.cdata + buffer.size);
        shell().video(0, buffer.cdata, buffer.size);
        ack();
        channel_->receive(shared_from_this());
    }

    void onVideoFocusRequest(const media::video::message::VideoFocusRequestNotification &) override {
        sendFocus();
        channel_->receive(shared_from_this());
    }

    void onChannelError(const aasdk::error::Error &e) override {
        if (!isAbort(e)) logLine(std::string("[aa] video channel: ") + e.what());
    }

    // Off screen we hand video focus back ("native"), so the phone stops encoding; back on
    // screen it projects again and starts with a key frame.
    void setVisible(bool visible) {
        strand_.dispatch([this, self = shared_from_this(), visible] {
            if (visible_ == visible) return;
            visible_ = visible;
            sendFocus();
        });
    }

    void requestKeyframe() {
        strand_.dispatch([this, self = shared_from_this()] {
            if (!codecConfig_.empty()) shell().video(0, codecConfig_.data(), codecConfig_.size());
            sendFocus();
        });
    }

private:
    void ack() {
        media::source::message::Ack indication;
        indication.set_session_id(session_);
        indication.set_ack(1);
        channel_->sendMediaAckIndication(indication, promiseFor(strand_, shared_from_this()));
    }

    void sendFocus() {
        media::video::message::VideoFocusNotification focus;
        focus.set_focus(visible_ ? media::video::message::VIDEO_FOCUS_PROJECTED : media::video::message::VIDEO_FOCUS_NATIVE);
        focus.set_unsolicited(true);
        channel_->sendVideoFocusIndication(focus, promiseFor(strand_, shared_from_this()));
    }

    Strand strand_;
    aasdk::channel::mediasink::video::IVideoMediaSinkService::Pointer channel_;
    int width_ = 800, height_ = 480, dpi_ = 140;
    media::sink::message::VideoCodecResolutionType resolution_ = media::sink::message::VIDEO_800x480;
    int32_t session_ = -1;
    bool visible_ = true;
    std::vector<uint8_t> codecConfig_;
};

// ------------------------------------------------------------------ audio

enum class AudioKind { Media, Guidance, System };

class AudioService : public Service,
                     public aasdk::channel::mediasink::audio::IAudioMediaSinkServiceEventHandler,
                     public std::enable_shared_from_this<AudioService> {
public:
    AudioService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger, AudioKind kind)
        : strand_(io), kind_(kind) {
        using namespace aasdk::channel::mediasink::audio::channel;
        switch (kind) {
        case AudioKind::Media:
            channel_ = std::make_shared<MediaAudioChannel>(strand_, messenger);
            stream_ = 0; purpose_ = "media"; rate_ = 48000; channels_ = 2;
            type_ = media::sink::message::AUDIO_STREAM_MEDIA;
            break;
        case AudioKind::Guidance:
            channel_ = std::make_shared<GuidanceAudioChannel>(strand_, messenger);
            stream_ = 1; purpose_ = "navigation"; rate_ = 16000; channels_ = 1;
            type_ = media::sink::message::AUDIO_STREAM_GUIDANCE;
            break;
        case AudioKind::System:
            channel_ = std::make_shared<SystemAudioChannel>(strand_, messenger);
            stream_ = 2; purpose_ = "alert"; rate_ = 16000; channels_ = 1;
            type_ = media::sink::message::AUDIO_STREAM_SYSTEM_AUDIO;
            break;
        }
    }

    void start() override {
        strand_.dispatch([this, self = shared_from_this()] { channel_->receive(self); });
    }

    void stop() override {
        strand_.dispatch([this, self = shared_from_this()] { end(); });
    }

    void fill(ctl::ServiceDiscoveryResponse &response) override {
        auto *service = response.add_channels();
        service->set_id(static_cast<uint32_t>(channel_->getId()));
        auto *sink = service->mutable_media_sink_service();
        sink->set_available_type(media::shared::message::MEDIA_CODEC_AUDIO_PCM);
        sink->set_audio_type(type_);
        sink->set_available_while_in_call(true);
        auto *config = sink->add_audio_configs();
        config->set_sampling_rate(uint32_t(rate_));
        config->set_number_of_bits(16);
        config->set_number_of_channels(uint32_t(channels_));
    }

    void onChannelOpenRequest(const ctl::ChannelOpenRequest &) override {
        channel_->sendChannelOpenResponse(openOk(), promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onMediaChannelSetupRequest(const media::shared::message::Setup &) override {
        media::shared::message::Config response;
        response.set_status(media::shared::message::Config::STATUS_READY);
        response.set_max_unacked(1);
        response.add_configuration_indices(0);
        channel_->sendChannelSetupResponse(response, promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onMediaChannelStartIndication(const media::shared::message::Start &indication) override {
        session_ = indication.session_id();
        if (!active_) {
            active_ = true;
            shell().audioConfig(stream_, purpose_, rate_, channels_);
            if (kind_ == AudioKind::Guidance) shell().duck(true);
        }
        channel_->receive(shared_from_this());
    }

    void onMediaChannelStopIndication(const media::shared::message::Stop &) override {
        end();
        channel_->receive(shared_from_this());
    }

    void onMediaWithTimestampIndication(aasdk::messenger::Timestamp::ValueType timestamp,
                                        const aasdk::common::DataConstBuffer &buffer) override {
        if (active_) shell().audio(stream_, timestamp, buffer.cdata, buffer.size);
        media::source::message::Ack indication;
        indication.set_session_id(session_);
        indication.set_ack(1);
        channel_->sendMediaAckIndication(indication, promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onMediaIndication(const aasdk::common::DataConstBuffer &buffer) override {
        onMediaWithTimestampIndication(0, buffer);
    }

    void onChannelError(const aasdk::error::Error &e) override {
        if (!isAbort(e)) logLine(std::string("[aa] audio channel ") + purpose_ + ": " + e.what());
    }

private:
    void end() {
        if (!active_) return;
        active_ = false;
        shell().audioStop(stream_);
        if (kind_ == AudioKind::Guidance) shell().duck(false);
    }

    Strand strand_;
    AudioKind kind_;
    aasdk::channel::mediasink::audio::IAudioMediaSinkService::Pointer channel_;
    int stream_ = 0, rate_ = 48000, channels_ = 2;
    std::string purpose_;
    media::sink::message::AudioStreamType type_ = media::sink::message::AUDIO_STREAM_MEDIA;
    int32_t session_ = -1;
    bool active_ = false;
};

// ------------------------------------------------------------------ touch and keys

class InputService : public Service,
                     public aasdk::channel::inputsource::IInputSourceServiceEventHandler,
                     public std::enable_shared_from_this<InputService> {
public:
    InputService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger, int width, int height)
        : strand_(io), channel_(std::make_shared<aasdk::channel::inputsource::InputSourceService>(strand_, messenger)),
          width_(width), height_(height) {}

    void start() override {
        strand_.dispatch([this, self = shared_from_this()] { channel_->receive(self); });
    }

    void fill(ctl::ServiceDiscoveryResponse &response) override {
        auto *service = response.add_channels();
        service->set_id(static_cast<uint32_t>(channel_->getId()));
        auto *input = service->mutable_input_source_service();
        for (int code : kKeys) input->add_keycodes_supported(code);
        auto *touch = input->add_touchscreen();
        touch->set_width(width_);
        touch->set_height(height_);
    }

    void onChannelOpenRequest(const ctl::ChannelOpenRequest &) override {
        channel_->sendChannelOpenResponse(openOk(), promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onKeyBindingRequest(const media::sink::message::KeyBindingRequest &) override {
        media::sink::message::KeyBindingResponse response;
        response.set_status(MessageStatus::STATUS_SUCCESS);
        channel_->sendKeyBindingResponse(response, promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onChannelError(const aasdk::error::Error &e) override {
        if (!isAbort(e)) logLine(std::string("[aa] input channel: ") + e.what());
    }

    // Shell TOUCH: action + the points that changed (Qt's MultiPointTouchArea reports only those).
    // Android wants every event to carry all pointers that are down, plus which one changed.
    void touch(std::vector<uint8_t> payload) {
        strand_.dispatch([this, self = shared_from_this(), payload = std::move(payload)] {
            if (payload.size() < 2) return;
            const int action = payload[0];
            const size_t count = std::min<size_t>(payload[1], (payload.size() - 2) / 5);
            const uint64_t t = nowUs();
            if (action == 3) {   // cancel: lift everything
                while (!pointers_.empty()) lift(pointers_.begin()->first, t);
                return;
            }
            for (size_t i = 0; i < count; ++i) {
                const uint8_t *p = payload.data() + 2 + i * 5;
                const int id = p[0];
                const Point pt{p[1] | (p[2] << 8), p[3] | (p[4] << 8)};
                if (action == 0) {
                    pointers_[id] = pt;
                    report(pointers_.size() == 1 ? aap_protobuf::service::inputsource::message::ACTION_DOWN
                                                 : aap_protobuf::service::inputsource::message::ACTION_POINTER_DOWN,
                           indexOf(id), t);
                } else if (action == 1) {
                    if (pointers_.count(id)) pointers_[id] = pt;
                } else if (action == 2) {
                    if (pointers_.count(id)) {
                        pointers_[id] = pt;
                        lift(id, t);
                    }
                }
            }
            if (action == 1 && !pointers_.empty()) report(aap_protobuf::service::inputsource::message::ACTION_MOVED, 0, t);
        });
    }

    void key(int code, bool down) {
        strand_.dispatch([this, self = shared_from_this(), code, down] {
            aap_protobuf::service::inputsource::message::InputReport report;
            report.set_timestamp(nowUs());
            auto *key = report.mutable_key_event()->add_keys();
            key->set_keycode(uint32_t(code));
            key->set_down(down);
            key->set_metastate(0);
            key->set_longpress(false);
            channel_->sendInputReport(report, promiseFor(strand_, shared_from_this()));
        });
    }

    static constexpr int kKeys[] = {
        media::sink::message::KEYCODE_HOME, media::sink::message::KEYCODE_BACK,
        media::sink::message::KEYCODE_SEARCH, media::sink::message::KEYCODE_MEDIA_PLAY_PAUSE,
        media::sink::message::KEYCODE_MEDIA_PLAY, media::sink::message::KEYCODE_MEDIA_PAUSE,
        media::sink::message::KEYCODE_MEDIA_NEXT, media::sink::message::KEYCODE_MEDIA_PREVIOUS,
    };

private:
    struct Point { int x, y; };

    uint32_t indexOf(int id) const {
        return uint32_t(std::distance(pointers_.begin(), pointers_.find(id)));
    }

    void lift(int id, uint64_t t) {
        report(pointers_.size() == 1 ? aap_protobuf::service::inputsource::message::ACTION_UP
                                     : aap_protobuf::service::inputsource::message::ACTION_POINTER_UP,
               indexOf(id), t);
        pointers_.erase(id);
    }

    void report(aap_protobuf::service::inputsource::message::PointerAction action, uint32_t index, uint64_t t) {
        aap_protobuf::service::inputsource::message::InputReport report;
        report.set_timestamp(t);
        auto *touch = report.mutable_touch_event();
        touch->set_action(action);
        touch->set_action_index(index);
        for (const auto &[id, pt] : pointers_) {
            auto *p = touch->add_pointer_data();
            p->set_x(uint32_t(std::clamp(pt.x, 0, width_ - 1)));
            p->set_y(uint32_t(std::clamp(pt.y, 0, height_ - 1)));
            p->set_pointer_id(uint32_t(id));
        }
        channel_->sendInputReport(report, promiseFor(strand_, shared_from_this()));
    }

    Strand strand_;
    aasdk::channel::inputsource::IInputSourceService::Pointer channel_;
    int width_, height_;
    std::map<int, Point> pointers_;
};

// ------------------------------------------------------------------ sensors (parked, day/night)

class SensorService : public Service,
                      public aasdk::channel::sensorsource::ISensorSourceServiceEventHandler,
                      public std::enable_shared_from_this<SensorService> {
public:
    SensorService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger, bool night)
        : strand_(io), channel_(std::make_shared<aasdk::channel::sensorsource::SensorSourceService>(strand_, messenger)),
          night_(night) {}

    void start() override {
        strand_.dispatch([this, self = shared_from_this()] { channel_->receive(self); });
    }

    void fill(ctl::ServiceDiscoveryResponse &response) override {
        auto *service = response.add_channels();
        service->set_id(static_cast<uint32_t>(channel_->getId()));
        auto *sensors = service->mutable_sensor_source_service();
        sensors->add_sensors()->set_sensor_type(sensor::SENSOR_DRIVING_STATUS_DATA);
        sensors->add_sensors()->set_sensor_type(sensor::SENSOR_NIGHT_MODE);
    }

    void onChannelOpenRequest(const ctl::ChannelOpenRequest &) override {
        channel_->sendChannelOpenResponse(openOk(), promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onSensorStartRequest(const sensor::SensorRequest &request) override {
        sensor::SensorStartResponseMessage response;
        response.set_status(MessageStatus::STATUS_SUCCESS);
        const auto type = request.type();
        auto p = aasdk::channel::SendPromise::defer(strand_);
        p->then([this, self = shared_from_this(), type] {
                    if (type == sensor::SENSOR_DRIVING_STATUS_DATA) sendDriving();
                    if (type == sensor::SENSOR_NIGHT_MODE) { nightStarted_ = true; sendNight(); }
                },
                [self = shared_from_this()](const aasdk::error::Error &e) { self->onChannelError(e); });
        channel_->sendSensorStartResponse(response, std::move(p));
        channel_->receive(shared_from_this());
    }

    void onChannelError(const aasdk::error::Error &e) override {
        if (!isAbort(e)) logLine(std::string("[aa] sensor channel: ") + e.what());
    }

    void setNight(bool night) {
        strand_.dispatch([this, self = shared_from_this(), night] {
            night_ = night;
            if (nightStarted_) sendNight();
        });
    }

private:
    // A desk device is never driving: keep every app and the keyboard available.
    void sendDriving() {
        sensor::SensorBatch batch;
        batch.add_driving_status_data()->set_status(sensor::DRIVE_STATUS_UNRESTRICTED);
        channel_->sendSensorEventIndication(batch, promiseFor(strand_, shared_from_this()));
    }

    void sendNight() {
        sensor::SensorBatch batch;
        batch.add_night_mode_data()->set_night_mode(night_);
        channel_->sendSensorEventIndication(batch, promiseFor(strand_, shared_from_this()));
    }

    Strand strand_;
    aasdk::channel::sensorsource::ISensorSourceService::Pointer channel_;
    bool night_;
    bool nightStarted_ = false;
};

// ------------------------------------------------------------------ Bluetooth (tells the phone our adapter)

class BluetoothService : public Service,
                         public aasdk::channel::bluetooth::IBluetoothServiceEventHandler,
                         public std::enable_shared_from_this<BluetoothService> {
public:
    BluetoothService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger, std::string address,
                     bool paired)
        : strand_(io), channel_(std::make_shared<aasdk::channel::bluetooth::BluetoothService>(strand_, messenger)),
          address_(std::move(address)), paired_(paired) {}

    void start() override {
        strand_.dispatch([this, self = shared_from_this()] { channel_->receive(self); });
    }

    void fill(ctl::ServiceDiscoveryResponse &response) override {
        auto *service = response.add_channels();
        service->set_id(static_cast<uint32_t>(channel_->getId()));
        auto *bt = service->mutable_bluetooth_service();
        bt->set_car_address(address_);
        // Pairing itself goes through BlueZ and the shell's confirmation dialog.
        bt->add_supported_pairing_methods(aap_protobuf::service::bluetooth::message::BLUETOOTH_PAIRING_NUMERIC_COMPARISON);
        bt->add_supported_pairing_methods(aap_protobuf::service::bluetooth::message::BLUETOOTH_PAIRING_PIN);
    }

    void onChannelOpenRequest(const ctl::ChannelOpenRequest &) override {
        channel_->sendChannelOpenResponse(openOk(), promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onBluetoothPairingRequest(const aap_protobuf::service::bluetooth::message::BluetoothPairingRequest &) override {
        aap_protobuf::service::bluetooth::message::BluetoothPairingResponse response;
        response.set_status(MessageStatus::STATUS_SUCCESS);
        response.set_already_paired(paired_);
        channel_->sendBluetoothPairingResponse(response, promiseFor(strand_, shared_from_this()));
        channel_->receive(shared_from_this());
    }

    void onBluetoothAuthenticationResult(const aap_protobuf::service::bluetooth::message::BluetoothAuthenticationResult &) override {
        channel_->receive(shared_from_this());
    }

    void onChannelError(const aasdk::error::Error &e) override {
        if (!isAbort(e)) logLine(std::string("[aa] bluetooth channel: ") + e.what());
    }

private:
    Strand strand_;
    aasdk::channel::bluetooth::IBluetoothService::Pointer channel_;
    std::string address_;
    bool paired_;
};

// ------------------------------------------------------------------ control channel / session

class SessionImpl : public Session,
                    public aasdk::channel::control::IControlServiceChannelEventHandler,
                    public std::enable_shared_from_this<SessionImpl> {
public:
    SessionImpl(boost::asio::io_service &io, aasdk::transport::ITransport::Pointer transport, SessionOptions options,
                std::function<void()> onQuit)
        : strand_(io), transport_(std::move(transport)), options_(std::move(options)), onQuit_(std::move(onQuit)) {
        cryptor_ = std::make_shared<aasdk::messenger::Cryptor>(std::make_shared<aasdk::transport::SSLWrapper>());
        cryptor_->init();
        messenger_ = std::make_shared<aasdk::messenger::Messenger>(
            io, std::make_shared<aasdk::messenger::MessageInStream>(io, transport_, cryptor_),
            std::make_shared<aasdk::messenger::MessageOutStream>(io, transport_, cryptor_));
        control_ = std::make_shared<aasdk::channel::control::ControlServiceChannel>(strand_, messenger_);

        video_ = std::make_shared<VideoService>(io, messenger_, options_.display);
        input_ = std::make_shared<InputService>(io, messenger_, video_->width(), video_->height());
        sensor_ = std::make_shared<SensorService>(io, messenger_, options_.nightMode);
        services_ = {video_, input_, sensor_,
                     std::make_shared<AudioService>(io, messenger_, AudioKind::Media),
                     std::make_shared<AudioService>(io, messenger_, AudioKind::Guidance),
                     std::make_shared<AudioService>(io, messenger_, AudioKind::System)};
        if (!options_.bluetoothAddress.empty()) {
            services_.push_back(std::make_shared<BluetoothService>(io, messenger_, options_.bluetoothAddress,
                                                                   options_.transport == "wireless"));
        }
    }

    void start() override {
        strand_.dispatch([this, self = shared_from_this()] {
            for (auto &s : services_) s->start();
            control_->sendVersionRequest(promiseFor(strand_, self));
            control_->receive(self);
        });
    }

    void stop() override {
        stopping_ = true;
        strand_.dispatch([this, self = shared_from_this()] {
            for (auto &s : services_) s->stop();
            try {
                messenger_->stop();
                transport_->stop();
                cryptor_->deinit();
            } catch (...) {
            }
        });
    }

    void touch(const std::vector<uint8_t> &payload) override { input_->touch(payload); }
    void setVisible(bool visible) override { video_->setVisible(visible); }
    void requestKeyframe() override { video_->requestKeyframe(); }
    void setNightMode(bool night) override { sensor_->setNight(night); }

    void key(const std::string &name, bool down) override {
        static const std::map<std::string, int> codes = {
            {"home", media::sink::message::KEYCODE_HOME},
            {"back", media::sink::message::KEYCODE_BACK},
            {"siri", media::sink::message::KEYCODE_SEARCH},   // the shell's "voice assistant" key
            {"play", media::sink::message::KEYCODE_MEDIA_PLAY},
            {"pause", media::sink::message::KEYCODE_MEDIA_PAUSE},
            {"next", media::sink::message::KEYCODE_MEDIA_NEXT},
            {"prev", media::sink::message::KEYCODE_MEDIA_PREVIOUS},
        };
        if (auto it = codes.find(name); it != codes.end()) input_->key(it->second, down);
    }

    // --- control channel

    void onVersionResponse(uint16_t major, uint16_t minor, aap_protobuf::shared::MessageStatus status) override {
        if (status == MessageStatus::STATUS_NO_COMPATIBLE_VERSION) {
            logLine("[aa] phone speaks an incompatible protocol version");
            quit();
            return;
        }
        logLine("[aa] protocol " + std::to_string(major) + "." + std::to_string(minor) + ", TLS handshake");
        try {
            cryptor_->doHandshake();
            control_->sendHandshake(cryptor_->readHandshakeBuffer(), promiseFor(strand_, shared_from_this()));
            control_->receive(shared_from_this());
        } catch (const aasdk::error::Error &e) {
            onChannelError(e);
        }
    }

    void onHandshake(const aasdk::common::DataConstBuffer &payload) override {
        try {
            cryptor_->writeHandshakeBuffer(payload);
            if (!cryptor_->doHandshake()) {
                control_->sendHandshake(cryptor_->readHandshakeBuffer(), promiseFor(strand_, shared_from_this()));
            } else {
                ctl::AuthResponse auth;
                auth.set_status(MessageStatus::STATUS_SUCCESS);
                control_->sendAuthComplete(auth, promiseFor(strand_, shared_from_this()));
            }
            control_->receive(shared_from_this());
        } catch (const aasdk::error::Error &e) {
            onChannelError(e);
        }
    }

    void onServiceDiscoveryRequest(const ctl::ServiceDiscoveryRequest &request) override {
        phone_ = request.device_name().empty() ? request.label_text() : request.device_name();
        logLine("[aa] phone: " + phone_);
        shell().state("connected", phone_, options_.transport);
        shell().requestFocus(true);

        ctl::ServiceDiscoveryResponse response;
        response.mutable_channels()->Reserve(16);
        response.set_driver_position(ctl::DRIVER_POSITION_LEFT);
        response.set_display_name("Vetra");
        response.set_probe_for_support(false);
        auto *ping = response.mutable_connection_configuration()->mutable_ping_configuration();
        ping->set_tracked_ping_count(5);
        ping->set_timeout_ms(3000);
        ping->set_interval_ms(1000);
        ping->set_high_latency_threshold_ms(200);
        auto *info = response.mutable_headunit_info();
        info->set_make("Vetra");
        info->set_model("Vetra OS");
        info->set_year("2026");
        info->set_vehicle_id("vetra-desk");
        info->set_head_unit_make("Vetra");
        info->set_head_unit_model("Raspberry Pi");
        info->set_head_unit_software_build("1");
        info->set_head_unit_software_version("1.0");
        for (auto &s : services_) s->fill(response);

        control_->sendServiceDiscoveryResponse(response, promiseFor(strand_, shared_from_this()));
        control_->receive(shared_from_this());
    }

    // Nothing else plays on this device, so the phone always gets audio focus.
    void onAudioFocusRequest(const ctl::AudioFocusRequest &request) override {
        ctl::AudioFocusNotification response;
        response.set_focus_state(request.audio_focus_type() == ctl::AUDIO_FOCUS_RELEASE ? ctl::AUDIO_FOCUS_STATE_LOSS
                                                                                         : ctl::AUDIO_FOCUS_STATE_GAIN);
        control_->sendAudioFocusResponse(response, promiseFor(strand_, shared_from_this()));
        control_->receive(shared_from_this());
    }

    void onByeByeRequest(const ctl::ByeByeRequest &) override {
        logLine("[aa] phone ended the session");
        auto p = aasdk::channel::SendPromise::defer(strand_);
        p->then([self = shared_from_this()] { self->quit(); },
                [self = shared_from_this()](const aasdk::error::Error &e) { self->onChannelError(e); });
        control_->sendShutdownResponse(ctl::ByeByeResponse(), std::move(p));
    }

    void onByeByeResponse(const ctl::ByeByeResponse &) override { quit(); }

    void onBatteryStatusNotification(const ctl::BatteryStatusNotification &) override { control_->receive(shared_from_this()); }

    void onNavigationFocusRequest(const ctl::NavFocusRequestNotification &) override {
        ctl::NavFocusNotification response;
        response.set_focus_type(ctl::NAV_FOCUS_PROJECTED);
        control_->sendNavigationFocusResponse(response, promiseFor(strand_, shared_from_this()));
        control_->receive(shared_from_this());
    }

    void onVoiceSessionRequest(const ctl::VoiceSessionNotification &) override { control_->receive(shared_from_this()); }

    void onPingRequest(const ctl::PingRequest &request) override {
        ctl::PingResponse response;
        response.set_timestamp(request.timestamp());
        control_->sendPingResponse(response, promiseFor(strand_, shared_from_this()));
        control_->receive(shared_from_this());
    }

    void onPingResponse(const ctl::PingResponse &) override { control_->receive(shared_from_this()); }

    void onChannelError(const aasdk::error::Error &e) override {
        if (isAbort(e) || stopping_) return;
        logLine(std::string("[aa] connection error: ") + e.what());
        quit();
    }

private:
    void quit() {
        if (quitting_.exchange(true)) return;
        if (onQuit_) onQuit_();
    }

    Strand strand_;
    aasdk::transport::ITransport::Pointer transport_;
    SessionOptions options_;
    std::function<void()> onQuit_;
    aasdk::messenger::ICryptor::Pointer cryptor_;
    aasdk::messenger::IMessenger::Pointer messenger_;
    aasdk::channel::control::IControlServiceChannel::Pointer control_;
    std::shared_ptr<VideoService> video_;
    std::shared_ptr<InputService> input_;
    std::shared_ptr<SensorService> sensor_;
    std::vector<Service::Pointer> services_;
    std::string phone_;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> quitting_{false};
};

} // namespace

Session::Pointer Session::create(boost::asio::io_service &io, aasdk::transport::ITransport::Pointer transport,
                                 SessionOptions options, std::function<void()> onQuit) {
    return std::make_shared<SessionImpl>(io, std::move(transport), std::move(options), std::move(onQuit));
}

} // namespace vetra
