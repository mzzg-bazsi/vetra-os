// Vetra Android Auto engine - connection to the shell (protocol/PROTOCOL.md).
#pragma once

#include <boost/json.hpp>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace vetra {

class ShellLink {
public:
    using Handler = std::function<void(uint8_t type, const std::vector<uint8_t> &payload)>;

    // Connects (retrying until the shell is up), sends HELLO and starts the reader thread.
    // When the shell goes away the process exits; systemd starts it again.
    void start(const std::string &path, Handler handler);

    void send(uint8_t type, const uint8_t *data, size_t size);
    void sendJson(uint8_t type, const boost::json::object &object);

    void state(const std::string &state, const std::string &phone = {}, const std::string &transport = {},
               const std::string &message = {});
    void videoConfig(int width, int height);
    void video(uint64_t ptsUs, const uint8_t *data, size_t size);
    void audioConfig(int stream, const std::string &purpose, int rate, int channels);
    void audio(int stream, uint64_t ptsUs, const uint8_t *data, size_t size);
    void audioStop(int stream);
    void requestFocus(bool focus);
    void duck(bool ducked);
    void log(const std::string &line);

private:
    void writeAll(const std::vector<uint8_t> &bytes);
    void readLoop(Handler handler);

    int fd_ = -1;
    std::mutex writeMutex_;
};

ShellLink &shell();

// stderr (journal) and the shell's log view
void logLine(const std::string &line);

} // namespace vetra
