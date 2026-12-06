# Vetra phone-engine protocol

The shell (menu) listens on the Unix stream socket `/run/vetra/shell.sock`.
Each phone engine (CarPlay, Android Auto) connects to it when it starts, and keeps
the connection for its whole life. The shell owns the screen, the decoders, audio
output and touch input; an engine only speaks the phone protocol and relays media.

## Framing

Every message is one frame, little-endian:

| bytes | field                                    |
|-------|------------------------------------------|
| 4     | `length` of `type` + `payload` (u32)     |
| 1     | `type` (u8)                              |
| n     | `payload`                                |

`length` is at most 8 MiB. A peer that receives a larger frame or an unknown type
closes the connection (unknown types are a version mismatch, not something to skip).

JSON payloads are UTF-8 objects.

## Engine → shell

| type | name          | payload |
|------|---------------|---------|
| 0x01 | HELLO         | JSON `{"engine":"carplay"\|"androidauto","version":1}` — must be first |
| 0x02 | STATE         | JSON `{"state":"idle"\|"waiting"\|"connecting"\|"connected"\|"error", "phone":"name", "transport":"wireless"\|"usb", "message":"…"}` |
| 0x03 | VIDEO_CONFIG  | JSON `{"width":800,"height":480,"codec":"h264"}` — sent before the first VIDEO of a stream |
| 0x04 | VIDEO         | u64 pts (µs, monotonic, may be 0) + H.264 Annex-B access unit |
| 0x05 | AUDIO_CONFIG  | JSON `{"stream":0-255,"purpose":"media"\|"navigation"\|"voice"\|"call"\|"alert","codec":"pcm"\|"aac"\|"aac-eld"\|"alac"\|"opus","rate":48000,"channels":2,"bits":16,"codecData":"base64"}` |
| 0x06 | AUDIO         | u8 stream + u64 pts (µs) + encoded or s16le PCM data |
| 0x07 | AUDIO_STOP    | u8 stream |
| 0x08 | REQUEST_FOCUS | JSON `{"focus":true\|false}` — phone wants to be shown (e.g. it just connected) or hidden ("go home" button in CarPlay) |
| 0x09 | DUCK          | JSON `{"ducked":true\|false}` — lower media under navigation/voice |
| 0x0A | LOG           | UTF-8 text line, shown in Settings → System → Logs |

## Shell → engine

| type | name          | payload |
|------|---------------|---------|
| 0x81 | DISPLAY       | JSON `{"width":800,"height":480,"dpi":133,"fps":60,"theme":"dark","rightHand":false,"dock":"auto"}` — sent right after HELLO and on change |
| 0x82 | TOUCH         | u8 action (0 down, 1 move, 2 up, 3 cancel) + u8 count + count × (u8 id, u16 x, u16 y) in video pixels |
| 0x83 | KEY           | JSON `{"key":"home"\|"back"\|"siri"\|"play"\|"pause"\|"next"\|"prev","down":true\|false}` |
| 0x84 | FOCUS         | JSON `{"visible":true\|false}` — video is (not) on screen; engine may pause video or ask for a key frame |
| 0x85 | KEYFRAME      | empty — decoder lost sync, please send an IDR |
| 0x86 | SETTINGS      | JSON object of engine settings (see `shell/src/Settings.cpp`) |
| 0x87 | COMMAND       | JSON `{"command":"disconnect"\|"forget"\|"restart"}` |

## Rules

- The shell may restart the decoder at any time and then sends KEYFRAME.
- The engine sends VIDEO_CONFIG again whenever the resolution changes.
- Audio data for a stream is only valid after its AUDIO_CONFIG; AUDIO_STOP ends it.
- When the connection drops, the shell treats every stream as stopped and the
  engine's state as `idle`; systemd restarts a crashed engine.
