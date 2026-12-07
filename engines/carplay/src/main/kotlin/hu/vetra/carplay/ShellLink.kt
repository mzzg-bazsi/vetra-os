package hu.vetra.carplay

import java.io.IOException
import java.net.StandardProtocolFamily
import java.net.UnixDomainSocketAddress
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.channels.SocketChannel
import java.util.Base64

/**
 * Connection to the Vetra shell (protocol/PROTOCOL.md). Writes are thread-safe; incoming frames
 * are delivered on the reader thread started by [start].
 */
class ShellLink(private val path: String) {
    interface Handler {
        fun onDisplay(json: Map<String, Any?>)
        fun onTouch(action: Int, points: List<Triple<Int, Int, Int>>)
        fun onKey(key: String, down: Boolean)
        fun onFocus(visible: Boolean)
        fun onKeyframe()
        fun onSettings(json: Map<String, Any?>)
        fun onCommand(command: String)
    }

    private val writeLock = Any()
    @Volatile private var channel: SocketChannel? = null

    /** Connects (retrying until the shell is up), sends HELLO and starts reading. Blocks until connected. */
    fun start(handler: Handler) {
        while (true) {
            try {
                val ch = SocketChannel.open(StandardProtocolFamily.UNIX)
                ch.connect(UnixDomainSocketAddress.of(path))
                channel = ch
                break
            } catch (e: IOException) {
                Thread.sleep(500)
            }
        }
        sendJson(HELLO, mapOf("engine" to "carplay", "version" to 1))
        Thread({ readLoop(handler) }, "shell-reader").apply { isDaemon = true; start() }
    }

    private fun readLoop(handler: Handler) {
        val ch = channel ?: return
        val header = ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
        try {
            while (true) {
                header.clear()
                readFully(ch, header)
                header.flip()
                val len = header.int
                val type = header.get().toInt() and 0xff
                if (len < 1 || len > MAX_FRAME) throw IOException("bad frame length $len")
                val body = ByteBuffer.allocate(len - 1).order(ByteOrder.LITTLE_ENDIAN)
                readFully(ch, body)
                body.flip()
                dispatch(type, body, handler)
            }
        } catch (e: Exception) {
            Log.w("shell link lost: ${e.message}; exiting so systemd restarts us cleanly")
            // The shell restarted: start over with a fresh process rather than half-reset state.
            Runtime.getRuntime().halt(3)
        }
    }

    private fun dispatch(type: Int, body: ByteBuffer, h: Handler) {
        when (type) {
            DISPLAY -> h.onDisplay(json(body))
            TOUCH -> {
                val action = body.get().toInt() and 0xff
                val count = body.get().toInt() and 0xff
                val points = List(count) {
                    Triple(body.get().toInt() and 0xff, body.short.toInt() and 0xffff, body.short.toInt() and 0xffff)
                }
                h.onTouch(action, points)
            }
            KEY -> json(body).let { h.onKey(it["key"] as? String ?: "", it["down"] == true) }
            FOCUS -> h.onFocus(json(body)["visible"] == true)
            KEYFRAME -> h.onKeyframe()
            SETTINGS -> h.onSettings(json(body))
            COMMAND -> h.onCommand(json(body)["command"] as? String ?: "")
            else -> throw IOException("unknown frame type $type")
        }
    }

    private fun json(body: ByteBuffer): Map<String, Any?> {
        val bytes = ByteArray(body.remaining()).also { body.get(it) }
        return Json.parseObject(String(bytes, Charsets.UTF_8))
    }

    fun state(state: String, phone: String = "", transport: String = "wireless", message: String = "") =
        sendJson(STATE, mapOf("state" to state, "phone" to phone, "transport" to transport, "message" to message))

    fun videoConfig(width: Int, height: Int) = sendJson(VIDEO_CONFIG, mapOf("width" to width, "height" to height, "codec" to "h264"))

    fun video(annexB: ByteArray, ptsMicros: Long) {
        val head = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(ptsMicros).array()
        send(VIDEO, head, annexB)
    }

    fun audioConfig(stream: Int, purpose: String, codec: String, rate: Int, channels: Int, codecData: ByteArray? = null) =
        sendJson(AUDIO_CONFIG, buildMap {
            put("stream", stream); put("purpose", purpose); put("codec", codec)
            put("rate", rate); put("channels", channels); put("bits", 16)
            if (codecData != null) put("codecData", Base64.getEncoder().encodeToString(codecData))
        })

    fun audio(stream: Int, data: ByteArray, offset: Int, length: Int, ptsMicros: Long = 0) {
        val head = ByteBuffer.allocate(9).order(ByteOrder.LITTLE_ENDIAN).put(stream.toByte()).putLong(ptsMicros).array()
        send(AUDIO, head, data, offset, length)
    }

    fun audioStop(stream: Int) = send(AUDIO_STOP, byteArrayOf(stream.toByte()))
    fun requestFocus(focus: Boolean) = sendJson(REQUEST_FOCUS, mapOf("focus" to focus))
    fun duck(ducked: Boolean) = sendJson(DUCK, mapOf("ducked" to ducked))
    fun log(line: String) = send(LOG, line.toByteArray(Charsets.UTF_8))

    private fun sendJson(type: Int, map: Map<String, Any?>) = send(type, Json.write(map).toByteArray(Charsets.UTF_8))

    private fun send(type: Int, a: ByteArray, b: ByteArray? = null, bOffset: Int = 0, bLength: Int = b?.size ?: 0) {
        val ch = channel ?: return
        val total = 1 + a.size + bLength
        if (total > MAX_FRAME) return
        val header = ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN).putInt(total).put(type.toByte())
        header.flip()
        val buffers = if (b != null) arrayOf(header, ByteBuffer.wrap(a), ByteBuffer.wrap(b, bOffset, bLength))
                      else arrayOf(header, ByteBuffer.wrap(a))
        synchronized(writeLock) {
            // A SocketChannel closes itself when written from an interrupted thread, and DiPlay
            // interrupts its threads when a connection ends: write with the flag cleared, then restore it.
            val interrupted = Thread.interrupted()
            try {
                while (buffers.any { it.hasRemaining() }) ch.write(buffers)
            } catch (e: IOException) {
                // Not Log.w: that writes to the shell again and recursed until the stack overflowed.
                System.err.println("shell write failed: $e")
            } finally {
                if (interrupted) Thread.currentThread().interrupt()
            }
        }
    }

    private fun readFully(ch: SocketChannel, buf: ByteBuffer) {
        while (buf.hasRemaining()) if (ch.read(buf) < 0) throw IOException("shell closed the connection")
    }

    companion object {
        const val MAX_FRAME = 8 * 1024 * 1024
        const val HELLO = 0x01; const val STATE = 0x02; const val VIDEO_CONFIG = 0x03; const val VIDEO = 0x04
        const val AUDIO_CONFIG = 0x05; const val AUDIO = 0x06; const val AUDIO_STOP = 0x07
        const val REQUEST_FOCUS = 0x08; const val DUCK = 0x09; const val LOG = 0x0A
        const val DISPLAY = 0x81; const val TOUCH = 0x82; const val KEY = 0x83; const val FOCUS = 0x84
        const val KEYFRAME = 0x85; const val SETTINGS = 0x86; const val COMMAND = 0x87
    }
}
