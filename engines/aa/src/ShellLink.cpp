// Vetra Android Auto engine - connection to the shell (protocol/PROTOCOL.md).
#include "ShellLink.hpp"

#include <vetra_protocol.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace vetra {

namespace proto = vetra::proto;

ShellLink &shell() {
    static ShellLink link;
    return link;
}

void logLine(const std::string &line) {
    std::fprintf(stderr, "%s\n", line.c_str());
    shell().log(line);
}

void ShellLink::start(const std::string &path, Handler handler) {
    for (int attempt = 0;; ++attempt) {
        fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::snprintf(addr.sun_path, sizeof addr.sun_path, "%s", path.c_str());
        if (::connect(fd_, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0) break;
        ::close(fd_);
        fd_ = -1;
        if (attempt % 20 == 0) std::fprintf(stderr, "waiting for the shell at %s\n", path.c_str());
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    sendJson(proto::Hello, {{"engine", "androidauto"}, {"version", 1}});
    std::thread([this, handler = std::move(handler)] { readLoop(handler); }).detach();
}

void ShellLink::writeAll(const std::vector<uint8_t> &bytes) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (fd_ < 0) return;
    for (size_t off = 0; off < bytes.size();) {
        const ssize_t n = ::send(fd_, bytes.data() + off, bytes.size() - off, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            std::fprintf(stderr, "shell connection lost\n");
            std::_Exit(3);
        }
        off += size_t(n);
    }
}

void ShellLink::send(uint8_t type, const uint8_t *data, size_t size) { writeAll(proto::frame(type, data, size)); }

void ShellLink::sendJson(uint8_t type, const boost::json::object &object) {
    writeAll(proto::frame(type, boost::json::serialize(object)));
}

void ShellLink::readLoop(Handler handler) {
    std::vector<uint8_t> buf;
    auto readExact = [this](uint8_t *p, size_t n) {
        while (n > 0) {
            const ssize_t r = ::recv(fd_, p, n, 0);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) return false;
            p += r;
            n -= size_t(r);
        }
        return true;
    };
    for (;;) {
        uint8_t header[5];
        if (!readExact(header, 5)) break;
        const uint32_t length = proto::getU32(header);
        if (length < 1 || length > proto::kMaxFrame || !proto::isShellToEngine(header[4])) break;
        buf.resize(length - 1);
        if (!buf.empty() && !readExact(buf.data(), buf.size())) break;
        handler(header[4], buf);
    }
    std::fprintf(stderr, "shell connection closed\n");
    std::_Exit(3);
}

void ShellLink::state(const std::string &state, const std::string &phone, const std::string &transport,
                      const std::string &message) {
    sendJson(proto::State, {{"state", state}, {"phone", phone}, {"transport", transport}, {"message", message}});
}

void ShellLink::videoConfig(int width, int height) {
    sendJson(proto::VideoConfig, {{"width", width}, {"height", height}, {"codec", "h264"}});
}

void ShellLink::video(uint64_t ptsUs, const uint8_t *data, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(13 + size);
    proto::putU32(out, uint32_t(size + 9));
    out.push_back(proto::Video);
    proto::putU64(out, ptsUs);
    out.insert(out.end(), data, data + size);
    writeAll(out);
}

void ShellLink::audioConfig(int stream, const std::string &purpose, int rate, int channels) {
    sendJson(proto::AudioConfig, {{"stream", stream}, {"purpose", purpose}, {"codec", "pcm"},
                                  {"rate", rate}, {"channels", channels}, {"bits", 16}});
}

void ShellLink::audio(int stream, uint64_t ptsUs, const uint8_t *data, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(14 + size);
    proto::putU32(out, uint32_t(size + 10));
    out.push_back(proto::Audio);
    out.push_back(uint8_t(stream));
    proto::putU64(out, ptsUs);
    out.insert(out.end(), data, data + size);
    writeAll(out);
}

void ShellLink::audioStop(int stream) {
    const uint8_t s = uint8_t(stream);
    send(proto::AudioStop, &s, 1);
}

void ShellLink::requestFocus(bool focus) { sendJson(proto::RequestFocus, {{"focus", focus}}); }
void ShellLink::duck(bool ducked) { sendJson(proto::Duck, {{"ducked", ducked}}); }

void ShellLink::log(const std::string &line) {
    if (fd_ >= 0) writeAll(proto::frame(proto::Log, line));
}

} // namespace vetra
