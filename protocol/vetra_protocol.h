// Vetra phone-engine protocol: frame types and helpers shared by the shell and the
// C++ engines. The wire format is documented in PROTOCOL.md next to this file.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace vetra::proto {

constexpr const char *kSocketPath = "/run/vetra/shell.sock";
constexpr uint32_t kMaxFrame = 8u * 1024u * 1024u;

enum Type : uint8_t {
    // engine -> shell
    Hello = 0x01,
    State = 0x02,
    VideoConfig = 0x03,
    Video = 0x04,
    AudioConfig = 0x05,
    Audio = 0x06,
    AudioStop = 0x07,
    RequestFocus = 0x08,
    Duck = 0x09,
    Log = 0x0A,
    // shell -> engine
    Display = 0x81,
    Touch = 0x82,
    Key = 0x83,
    Focus = 0x84,
    Keyframe = 0x85,
    Settings = 0x86,
    Command = 0x87,
};

enum TouchAction : uint8_t { TouchDown = 0, TouchMove = 1, TouchUp = 2, TouchCancel = 3 };

inline bool isEngineToShell(uint8_t t) { return t >= Hello && t <= Log; }
inline bool isShellToEngine(uint8_t t) { return t >= Display && t <= Command; }

inline void putU16(std::vector<uint8_t> &out, uint16_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
}
inline void putU32(std::vector<uint8_t> &out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}
inline void putU64(std::vector<uint8_t> &out, uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(uint8_t(v >> (8 * i)));
}
inline uint16_t getU16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t getU32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t getU64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

// Frame header followed by payload, ready to write to the socket.
inline std::vector<uint8_t> frame(uint8_t type, const uint8_t *payload, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(5 + size);
    putU32(out, uint32_t(size + 1));
    out.push_back(type);
    out.insert(out.end(), payload, payload + size);
    return out;
}
inline std::vector<uint8_t> frame(uint8_t type, const std::string &text) {
    return frame(type, reinterpret_cast<const uint8_t *>(text.data()), text.size());
}

} // namespace vetra::proto
