package hu.vetra.carplay

import com.shilapi.xcertplay.airplay.AudioCodecKind
import com.shilapi.xcertplay.airplay.AudioFormat
import com.shilapi.xcertplay.airplay.AudioStreamId
import com.shilapi.xcertplay.airplay.MediaSink
import java.util.concurrent.ConcurrentHashMap

/**
 * DiPlay's [MediaSink] (decrypted CarPlay media) -> the shell. Nothing is decoded here: H.264
 * goes out as Annex-B access units, audio as its RTP payload; the shell decodes in hardware/GStreamer.
 */
class MediaBridge(private val shell: ShellLink, private val sizeProvider: () -> Pair<Int, Int>) : MediaSink {
    @Volatile private var parameterSets: ByteArray? = null
    @Volatile private var recovery: (() -> Unit)? = null
    private val streams = ConcurrentHashMap<AudioStreamId, Int>()
    private val formats = ConcurrentHashMap<AudioStreamId, AudioFormat>()
    private var packets = 0L
    private var payloadBytes = 0L

    override fun onVideoConfig(type: Int, codecData: ByteArray) {
        if (type != MAIN_SCREEN) return
        val sets = avccToAnnexB(codecData)
        parameterSets = sets
        val (w, h) = sizeProvider()
        shell.videoConfig(w, h)
        if (sets.isNotEmpty()) shell.video(sets, 0)
    }

    override fun onVideoFrame(type: Int, naluBytes: ByteArray) {
        if (type == MAIN_SCREEN) shell.video(naluBytes, System.nanoTime() / 1000)
    }

    override fun onVideoFrame(type: Int, naluBytes: ByteArray, senderNanos: Long, arrivalNanos: Long) =
        onVideoFrame(type, naluBytes)

    override fun setVideoRecoveryHandler(type: Int, handler: () -> Unit) {
        if (type == MAIN_SCREEN) recovery = handler
    }

    /** The shell's decoder restarted: replay SPS/PPS and ask the iPhone for an IDR frame. */
    @Volatile private var lastKeyframeRequest = 0L

    fun requestKeyframe() {
        parameterSets?.let { shell.video(it, 0) }
        // The iPhone answers each request with a new IDR + config; never ask more than twice a second.
        val now = System.nanoTime()
        if (now - lastKeyframeRequest < 500_000_000L) return
        lastKeyframeRequest = now
        recovery?.invoke()
    }

    override fun onAudioStarted(id: AudioStreamId, format: AudioFormat, firstSample: Int) {
        val index = streams.computeIfAbsent(id) { nextIndex() }
        formats[id] = format
        Log.i("CarPlay audio start: ${id.audioType} codec=${format.codec} ${format.sampleRate} Hz x${format.channels} -> stream $index")
        val purpose = when (id.audioType.lowercase()) {
            "media" -> "media"
            "telephony" -> "call"
            "speechrecognition" -> "voice"
            "alert" -> "alert"
            else -> "navigation"   // "default": turn-by-turn prompts and app sounds
        }
        when (format.codec) {
            AudioCodecKind.LPCM -> shell.audioConfig(index, purpose, "pcm", format.sampleRate, format.channels)
            AudioCodecKind.AAC_LC -> shell.audioConfig(index, purpose, "aac", format.sampleRate, format.channels,
                aacAudioSpecificConfig(format.sampleRate, format.channels))
            AudioCodecKind.OPUS -> shell.audioConfig(index, purpose, "opus", 48000, format.channels)
            else -> Log.w("unsupported CarPlay audio codec ${format.codec}")
        }
    }

    override fun onAudioRtp(id: AudioStreamId, format: AudioFormat, rtp: ByteArray, sample: Int) {
        val index = streams[id] ?: return
        if (rtp.size <= RTP_HEADER) return
        // Diagnostics: ~6-byte AAC frames are the iPhone's silence; real music is hundreds of bytes.
        packets++; payloadBytes += rtp.size - RTP_HEADER
        if (packets % 500 == 0L) {
            Log.i("CarPlay audio ${id.audioType}: ${packets} packets, avg payload ${payloadBytes / 500} bytes")
            payloadBytes = 0
        }
        if (format.codec == AudioCodecKind.LPCM) {
            // AirPlay LPCM is big-endian; the shell expects s16le.
            val pcm = rtp.copyOfRange(RTP_HEADER, rtp.size - (rtp.size - RTP_HEADER) % 2)
            for (i in pcm.indices step 2) {
                val t = pcm[i]; pcm[i] = pcm[i + 1]; pcm[i + 1] = t
            }
            shell.audio(index, pcm, 0, pcm.size)
        } else {
            shell.audio(index, rtp, RTP_HEADER, rtp.size - RTP_HEADER)
        }
    }

    override fun onAudioStopped(id: AudioStreamId) {
        Log.i("CarPlay audio stop: ${id.audioType}")
        streams.remove(id)?.let { shell.audioStop(it) }
        formats.remove(id)
    }

    override fun onAudioDuck(ducked: Boolean) = shell.duck(ducked)

    fun reset() {
        streams.values.forEach { shell.audioStop(it) }
        streams.clear()
        formats.clear()
        parameterSets = null
        recovery = null
    }

    private fun nextIndex(): Int {
        for (i in 0 until 255) if (i !in streams.values) return i
        return 0
    }

    companion object {
        const val MAIN_SCREEN = 110
        private const val RTP_HEADER = 12

        /** avcC record -> SPS and PPS as Annex-B (00 00 00 01 + NAL). */
        fun avccToAnnexB(avcc: ByteArray): ByteArray {
            if (avcc.size < 7 || avcc[0].toInt() != 1) return avcc   // already Annex-B or unknown
            val out = java.io.ByteArrayOutputStream()
            var i = 5
            fun copySets(count: Int) {
                repeat(count) {
                    if (i + 2 > avcc.size) return
                    val len = ((avcc[i].toInt() and 0xff) shl 8) or (avcc[i + 1].toInt() and 0xff)
                    i += 2
                    if (i + len > avcc.size) return
                    out.write(byteArrayOf(0, 0, 0, 1))
                    out.write(avcc, i, len)
                    i += len
                }
            }
            copySets(avcc[i++].toInt() and 0x1f)
            if (i < avcc.size) copySets(avcc[i++].toInt() and 0xff)
            return out.toByteArray()
        }

        /** MPEG-4 AudioSpecificConfig for AAC-LC (object type 2). */
        fun aacAudioSpecificConfig(rate: Int, channels: Int): ByteArray {
            val rates = intArrayOf(96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000)
            val freq = rates.indexOf(rate).takeIf { it >= 0 } ?: 3
            val bits = (2 shl 11) or (freq shl 7) or (channels shl 3)
            return byteArrayOf((bits shr 8).toByte(), bits.toByte())
        }
    }
}
