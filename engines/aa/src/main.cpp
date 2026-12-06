// Vetra Android Auto engine: waits for phones on USB (AOAP) and Wi-Fi (TCP, started over
// Bluetooth), runs one Android Auto session at a time and relays it to the Vetra shell.
// USB/TCP plumbing follows openauto's autoapp (App.cpp, autoapp.cpp; opencardev/openauto, GPL-3.0).
#include "Session.hpp"
#include "ShellLink.hpp"
#include "Wireless.hpp"

#include <vetra_protocol.h>

#include <aasdk/TCP/TCPEndpoint.hpp>
#include <aasdk/TCP/TCPWrapper.hpp>
#include <aasdk/Transport/TCPTransport.hpp>
#include <aasdk/Transport/USBTransport.hpp>
#include <aasdk/USB/AOAPDevice.hpp>
#include <aasdk/USB/AccessoryModeQueryChainFactory.hpp>
#include <aasdk/USB/AccessoryModeQueryFactory.hpp>
#include <aasdk/USB/ConnectedAccessoriesEnumerator.hpp>
#include <aasdk/USB/USBHub.hpp>
#include <aasdk/USB/USBWrapper.hpp>

#include <boost/json.hpp>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace proto = vetra::proto;
using vetra::logLine;
using vetra::shell;

namespace {

constexpr int kTcpPort = 5288;

struct Settings {
    bool enabled = true, wired = true, wireless = true, nightMode = true;
    bool operator!=(const Settings &o) const {
        return enabled != o.enabled || wired != o.wired || wireless != o.wireless;
    }
};

class App : public std::enable_shared_from_this<App> {
public:
    App(boost::asio::io_service &io, libusb_context *usb)
        : io_(io), strand_(io), usbWrapper_(usb), queryFactory_(usbWrapper_, io),
          queryChainFactory_(usbWrapper_, io, queryFactory_),
          usbHub_(std::make_shared<aasdk::usb::USBHub>(usbWrapper_, io, queryChainFactory_)),
          enumerator_(std::make_shared<aasdk::usb::ConnectedAccessoriesEnumerator>(usbWrapper_, io, queryChainFactory_)),
          acceptor_(io) {}

    // ---- from the shell (reader thread)

    void onShell(uint8_t type, const std::vector<uint8_t> &payload) {
        switch (type) {
        case proto::Display: {
            const auto o = parse(payload);
            std::lock_guard<std::mutex> lock(mutex_);
            if (auto *v = o.if_contains("width"); v && v->is_int64()) display_.width = int(v->as_int64());
            if (auto *v = o.if_contains("height"); v && v->is_int64()) display_.height = int(v->as_int64());
            if (auto *v = o.if_contains("dpi"); v && v->is_int64()) display_.dpi = int(v->as_int64());
            break;
        }
        case proto::Settings: applySettings(parse(payload)); break;
        case proto::Touch: if (auto s = session()) s->touch(payload); break;
        case proto::Key: {
            const auto o = parse(payload);
            const auto *k = o.if_contains("key");
            const auto *d = o.if_contains("down");
            if (auto s = session(); s && k && k->is_string()) s->key(std::string(k->as_string()), d && d->is_bool() && d->as_bool());
            break;
        }
        case proto::Focus: {
            const auto o = parse(payload);
            const auto *v = o.if_contains("visible");
            if (auto s = session(); s && v && v->is_bool()) s->setVisible(v->as_bool());
            break;
        }
        case proto::Keyframe: if (auto s = session()) s->requestKeyframe(); break;
        case proto::Command: {
            const auto o = parse(payload);
            const auto *c = o.if_contains("command");
            const std::string command = c && c->is_string() ? std::string(c->as_string()) : "";
            if (command == "disconnect" || command == "forget") {
                strand_.dispatch([self = shared_from_this()] { self->endSession(); });
            } else if (command == "restart") {
                std::_Exit(0);   // systemd starts us again
            }
            break;
        }
        default: break;
        }
    }

private:
    static boost::json::object parse(const std::vector<uint8_t> &payload) {
        boost::system::error_code ec;
        auto v = boost::json::parse(std::string_view(reinterpret_cast<const char *>(payload.data()), payload.size()), ec);
        return !ec && v.is_object() ? v.as_object() : boost::json::object();
    }

    // The first SETTINGS starts everything. Turning a transport on/off later restarts the
    // engine (systemd), which is simpler and safer than tearing down libusb/BlueZ state live.
    void applySettings(const boost::json::object &o) {
        Settings s;
        auto flag = [&](const char *key, bool fallback) {
            const auto *v = o.if_contains(key);
            return v && v->is_bool() ? v->as_bool() : fallback;
        };
        s.enabled = flag("enabled", true);
        s.wired = flag("wired", true);
        s.wireless = flag("wireless", true);
        s.nightMode = flag("nightMode", true);

        std::lock_guard<std::mutex> lock(mutex_);
        if (configured_) {
            if (s != settings_) {
                logLine("[aa] settings changed, restarting the engine");
                std::_Exit(0);
            }
            settings_.nightMode = s.nightMode;
            if (session_) session_->setNightMode(s.nightMode);
            return;
        }
        configured_ = true;
        settings_ = s;
        strand_.dispatch([self = shared_from_this()] { self->begin(); });
    }

    void begin() {
        const Settings s = settings();
        if (!s.enabled || (!s.wired && !s.wireless)) {
            shell().state("idle", "", "", "Kikapcsolva");
            return;
        }
        if (s.wireless) {
            boost::system::error_code ec;
            acceptor_.open(boost::asio::ip::tcp::v4(), ec);
            acceptor_.set_option(boost::asio::ip::tcp::acceptor::reuse_address(true), ec);
            acceptor_.bind({boost::asio::ip::tcp::v4(), kTcpPort}, ec);
            acceptor_.listen(boost::asio::socket_base::max_listen_connections, ec);
            if (ec) logLine("[aa] cannot listen on TCP " + std::to_string(kTcpPort) + ": " + ec.message());
            else accept();
            btAddress_ = wireless_.adapterAddress();
            wireless_.start(kTcpPort);
        } else {
            btAddress_ = wireless_.adapterAddress();
        }
        if (s.wired) {
            waitForUsb();
            // Phones already plugged in at boot: switch them to accessory mode, the hub then sees them.
            auto found = aasdk::usb::IConnectedAccessoriesEnumerator::Promise::defer(strand_);
            found->then([](bool) {}, [](const aasdk::error::Error &) {});
            enumerator_->enumerate(std::move(found));
        }
        reportWaiting();
    }

    void reportWaiting() {
        const Settings s = settings();
        shell().state("waiting", "", "",
                      s.wired && s.wireless ? "Csatlakoztasd USB-n vagy Bluetooth-on"
                      : s.wired             ? "Csatlakoztasd USB-kábellel"
                                            : "Kapcsold be a Bluetooth-t a telefonon");
    }

    void waitForUsb() {
        auto promise = aasdk::usb::IUSBHub::Promise::defer(strand_);
        promise->then([self = shared_from_this()](aasdk::usb::DeviceHandle handle) { self->onUsbDevice(handle); },
                      [self = shared_from_this()](const aasdk::error::Error &e) {
                          if (e.getCode() != aasdk::error::ErrorCode::OPERATION_ABORTED)
                              logLine(std::string("[aa] USB: ") + e.what());
                      });
        usbHub_->start(std::move(promise));
    }

    void onUsbDevice(aasdk::usb::DeviceHandle handle) {
        if (session()) return;   // one phone at a time; the next one waits until this ends
        try {
            enumerator_->cancel();
            auto device = aasdk::usb::AOAPDevice::create(usbWrapper_, io_, handle);
            logLine("[aa] phone on USB");
            startSession(std::make_shared<aasdk::transport::USBTransport>(io_, std::move(device)), "usb");
        } catch (const aasdk::error::Error &e) {
            logLine(std::string("[aa] USB phone could not be opened: ") + e.what());
            waitForUsb();
        }
    }

    void accept() {
        auto socket = std::make_shared<boost::asio::ip::tcp::socket>(io_);
        acceptor_.async_accept(*socket, strand_.wrap([self = shared_from_this(), socket](const boost::system::error_code &ec) {
            if (ec) return;
            boost::system::error_code ignored;
            socket->set_option(boost::asio::ip::tcp::no_delay(true), ignored);
            logLine("[aa] phone on Wi-Fi from " + socket->remote_endpoint(ignored).address().to_string());
            if (self->session()) self->endSession(false);   // a phone that reconnects replaces its stale session
            auto endpoint = std::make_shared<aasdk::tcp::TCPEndpoint>(self->tcpWrapper_, socket);
            self->startSession(std::make_shared<aasdk::transport::TCPTransport>(self->io_, std::move(endpoint)), "wireless");
            self->accept();
        }));
    }

    void startSession(aasdk::transport::ITransport::Pointer transport, const std::string &kind) {
        vetra::SessionOptions options;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            options.display = display_;
            options.nightMode = settings_.nightMode;
        }
        options.transport = kind;
        options.bluetoothAddress = btAddress_;
        shell().state("connecting", "", kind);
        auto weak = std::weak_ptr<App>(shared_from_this());
        auto session = vetra::Session::create(io_, std::move(transport), options, [weak] {
            if (auto self = weak.lock()) self->strand_.dispatch([self] { self->endSession(); });
        });
        {
            std::lock_guard<std::mutex> lock(mutex_);
            session_ = session;
        }
        session->start();
    }

    void endSession(bool resume = true) {
        vetra::Session::Pointer old;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            old.swap(session_);
        }
        if (!old) return;
        old->stop();
        logLine("[aa] session ended");
        if (!resume) return;
        reportWaiting();
        const Settings s = settings();
        if (s.wired) waitForUsb();
        if (s.wireless) wireless_.kick();
    }

    vetra::Session::Pointer session() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_;
    }

    Settings settings() {
        std::lock_guard<std::mutex> lock(mutex_);
        return settings_;
    }

    boost::asio::io_service &io_;
    boost::asio::io_service::strand strand_;
    aasdk::usb::USBWrapper usbWrapper_;
    aasdk::usb::AccessoryModeQueryFactory queryFactory_;
    aasdk::usb::AccessoryModeQueryChainFactory queryChainFactory_;
    aasdk::usb::IUSBHub::Pointer usbHub_;
    aasdk::usb::IConnectedAccessoriesEnumerator::Pointer enumerator_;
    aasdk::tcp::TCPWrapper tcpWrapper_;
    boost::asio::ip::tcp::acceptor acceptor_;
    vetra::WirelessLauncher wireless_;
    std::string btAddress_;

    std::mutex mutex_;
    bool configured_ = false;
    Settings settings_;
    vetra::DisplayInfo display_;
    vetra::Session::Pointer session_;
};

} // namespace

int main() {
    libusb_context *usb = nullptr;
    if (libusb_init(&usb) != 0) {
        std::fprintf(stderr, "libusb_init failed\n");
        return 1;
    }
    boost::asio::io_service io;
    boost::asio::io_service::work work(io);
    std::vector<std::thread> threads;
    for (int i = 0; i < 2; ++i) {
        threads.emplace_back([&io, usb] {
            timeval timeout{1, 0};
            while (!io.stopped()) libusb_handle_events_timeout_completed(usb, &timeout, nullptr);
        });
    }
    for (int i = 0; i < 4; ++i) threads.emplace_back([&io] { io.run(); });

    auto app = std::make_shared<App>(io, usb);
    const char *socketPath = std::getenv("VETRA_SOCKET");
    shell().start(socketPath && *socketPath ? socketPath : proto::kSocketPath,
                  [app](uint8_t type, const std::vector<uint8_t> &payload) { app->onShell(type, payload); });

    for (auto &t : threads) t.join();
    libusb_exit(usb);
    return 0;
}
