package hu.vetra.carplay

import java.io.File
import java.nio.file.Files
import java.security.KeyPairGenerator
import java.security.Signature
import java.security.spec.ECGenParameterSpec
import java.util.Base64
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

class EngineTest {
    @Test
    fun ecSignatureIsRaw64BytesAndVerifies() {
        val kp = KeyPairGenerator.getInstance("EC").apply { initialize(ECGenParameterSpec("secp256r1")) }.generateKeyPair()
        val dir = Files.createTempDirectory("mfi").toFile()
        // PEM key, and a placeholder certificate (the self-check skips what it cannot parse).
        File(dir, "identity.pk8").writeText("-----BEGIN PRIVATE KEY-----\n" +
            Base64.getMimeEncoder().encodeToString(kp.private.encoded) + "\n-----END PRIVATE KEY-----\n")
        File(dir, "certificate.p7b").writeBytes(byteArrayOf(0x30, 0x00))
        val mfi = FileMfiAuthenticator(dir)
        assertEquals(3, mfi.protocolMajor())
        val digest = ByteArray(32) { it.toByte() }
        val raw = mfi.signChallenge(digest)
        assertEquals(64, raw.size)
        val ok = Signature.getInstance("NONEwithECDSA").run {
            initVerify(kp.public); update(digest); verify(FileMfiAuthenticator.rawToDer(raw))
        }
        assertTrue(ok)
    }

    @Test
    fun avccBecomesAnnexB() {
        val sps = byteArrayOf(0x67, 0x42, 0x00, 0x1f)
        val pps = byteArrayOf(0x68, 0xce.toByte(), 0x3c)
        val avcc = byteArrayOf(1, 0x42, 0, 0x1f, 0xff.toByte(), 0xe1.toByte(), 0, 4) + sps + byteArrayOf(1, 0, 3) + pps
        assertContentEquals(byteArrayOf(0, 0, 0, 1) + sps + byteArrayOf(0, 0, 0, 1) + pps, MediaBridge.avccToAnnexB(avcc))
    }

    @Test
    fun aacConfigFor48kStereo() {
        assertContentEquals(byteArrayOf(0x11, 0x90.toByte()), MediaBridge.aacAudioSpecificConfig(48000, 2))
    }

    @Test
    fun jsonRoundTrip() {
        val m = Json.parseObject("""{"a":1,"b":"x\"y","c":[true,null,2.5],"d":{"e":false}}""")
        assertEquals(1, m["a"]); assertEquals("x\"y", m["b"])
        assertNotNull(m["d"])
        assertEquals(m, Json.parseObject(Json.write(m)))
    }
}
