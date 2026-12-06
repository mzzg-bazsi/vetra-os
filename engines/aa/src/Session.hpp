// Vetra Android Auto engine - one phone session (USB or wireless) on top of aasdk.
#pragma once

#include <aasdk/Transport/ITransport.hpp>
#include <boost/asio.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vetra {

struct DisplayInfo {
    int width = 800;
    int height = 480;
    int dpi = 140;
};

struct SessionOptions {
    DisplayInfo display;
    bool nightMode = true;
    std::string transport;          // "usb" | "wireless"
    std::string bluetoothAddress;   // our adapter, so the phone links Bluetooth too ("" = none)
};

class Session {
public:
    using Pointer = std::shared_ptr<Session>;

    // onQuit runs once, on an io thread, when the phone leaves or the link breaks.
    static Pointer create(boost::asio::io_service &io, aasdk::transport::ITransport::Pointer transport,
                          SessionOptions options, std::function<void()> onQuit);
    virtual ~Session() = default;

    virtual void start() = 0;
    virtual void stop() = 0;

    // From the shell (any thread).
    virtual void touch(const std::vector<uint8_t> &payload) = 0;
    virtual void key(const std::string &key, bool down) = 0;
    virtual void setVisible(bool visible) = 0;
    virtual void requestKeyframe() = 0;
    virtual void setNightMode(bool night) = 0;
};

} // namespace vetra
