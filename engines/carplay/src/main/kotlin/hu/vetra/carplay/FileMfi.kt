package hu.vetra.carplay

import com.shilapi.xcertplay.mfi.MfiAuthenticator
import java.io.ByteArrayInputStream
import java.io.File
import java.math.BigInteger
import java.security.KeyFactory
import java.security.PrivateKey
import java.security.PublicKey
import java.security.SecureRandom
import java.security.Signature
import java.security.cert.CertificateFactory
import java.security.interfaces.ECPrivateKey
import java.security.spec.PKCS8EncodedKeySpec
import java.util.Base64

/**
 * MFi identity from two files instead of an authentication coprocessor:
 * `certificate.p7b` (the coprocessor's certificate, PKCS#7 DER or PEM) and `identity.pk8`
 * (its private key, PKCS#8 DER or PEM). Behaves like the chip DiPlay talks to over I2C:
 * an EC key acts as a 3.x coprocessor (raw 64-byte ECDSA P-256 signature over the 32-byte
 * digest it is given), an RSA key as a 2.0 coprocessor (PKCS#1 v1.5 over a SHA-1 digest).
 */
class FileMfiAuthenticator(dir: File) : MfiAuthenticator {
    private val certificate: ByteArray = decodePem(File(dir, "certificate.p7b").readBytes(), "PKCS7")
    private val key: PrivateKey = loadKey(decodePem(File(dir, "identity.pk8").readBytes(), "PRIVATE KEY"))
    private val ec = key is ECPrivateKey

    override fun protocolMajor(): Int = if (ec) 3 else 2

    override fun readCertificate(maximumOutputLength: Int): ByteArray {
        require(certificate.size <= maximumOutputLength) { "certificate is ${certificate.size} bytes" }
        return certificate.copyOf()
    }

    override fun signChallenge(challenge: ByteArray): ByteArray = if (ec) {
        val der = Signature.getInstance("NONEwithECDSA").run {
            initSign(key)
            update(challenge)
            sign()
        }
        derToRaw(der, 32)
    } else {
        Signature.getInstance("NONEwithRSA").run {
            initSign(key)
            update(SHA1_DIGEST_INFO + challenge)
            sign()
        }
    }

    /**
     * Signs a random digest and verifies it with the certificate's public key, so a key that does
     * not belong to the certificate is reported at start-up instead of as a silent pairing failure.
     * Returns null when fine, else a reason.
     */
    fun selfCheck(): String? {
        val publicKey = certificatePublicKey() ?: return null   // unusual certificate encoding: cannot check
        val digest = ByteArray(if (ec) 32 else 20).also { SecureRandom().nextBytes(it) }
        val signature = signChallenge(digest)
        val ok = if (ec) {
            Signature.getInstance("NONEwithECDSA").run {
                initVerify(publicKey)
                update(digest)
                verify(rawToDer(signature))
            }
        } else {
            Signature.getInstance("NONEwithRSA").run {
                initVerify(publicKey)
                update(SHA1_DIGEST_INFO + digest)
                verify(signature)
            }
        }
        return if (ok) null else "identity.pk8 does not match certificate.p7b"
    }

    private fun certificatePublicKey(): PublicKey? = try {
        CertificateFactory.getInstance("X.509")
            .generateCertificates(ByteArrayInputStream(certificate))
            .firstOrNull()?.publicKey
    } catch (e: Exception) {
        Log.w("MFi certificate could not be parsed for the self-check (${e.message})")
        null
    }

    companion object {
        // DER prefix of a SHA-1 DigestInfo (RFC 8017 §9.2), for MFi 2.0 RSA signatures.
        private val SHA1_DIGEST_INFO = byteArrayOf(
            0x30, 0x21, 0x30, 0x09, 0x06, 0x05, 0x2b, 0x0e, 0x03, 0x02, 0x1a, 0x05, 0x00, 0x04, 0x14,
        )

        fun present(dir: File) = File(dir, "certificate.p7b").isFile && File(dir, "identity.pk8").isFile

        private fun loadKey(der: ByteArray): PrivateKey {
            for (alg in listOf("EC", "RSA")) {
                try {
                    return KeyFactory.getInstance(alg).generatePrivate(PKCS8EncodedKeySpec(der))
                } catch (_: Exception) {
                }
            }
            throw IllegalArgumentException("identity.pk8 is not a PKCS#8 EC or RSA private key")
        }

        /** Accepts DER as is, or PEM with the given label (any label actually). */
        internal fun decodePem(bytes: ByteArray, label: String): ByteArray {
            val text = runCatching { String(bytes, Charsets.US_ASCII) }.getOrNull() ?: return bytes
            if (!text.contains("-----BEGIN")) return bytes
            val body = text.lines().filterNot { it.startsWith("-----") }.joinToString("")
            return Base64.getMimeDecoder().decode(body)
        }

        /** ASN.1 DER ECDSA signature -> fixed-size r||s. */
        internal fun derToRaw(der: ByteArray, size: Int): ByteArray {
            var i = 2
            if (der[1].toInt() and 0x80 != 0) i += der[1].toInt() and 0x7f
            fun int(): ByteArray {
                require(der[i].toInt() == 0x02) { "bad ECDSA signature" }
                val len = der[i + 1].toInt() and 0xff
                val v = der.copyOfRange(i + 2, i + 2 + len)
                i += 2 + len
                val unsigned = BigInteger(1, v).toByteArray().let { if (it.size > size) it.copyOfRange(it.size - size, it.size) else it }
                return ByteArray(size - unsigned.size) + unsigned
            }
            return int() + int()
        }

        internal fun rawToDer(raw: ByteArray): ByteArray {
            fun enc(b: ByteArray): ByteArray {
                val v = BigInteger(1, b).toByteArray()
                return byteArrayOf(0x02, v.size.toByte()) + v
            }
            val half = raw.size / 2
            val body = enc(raw.copyOfRange(0, half)) + enc(raw.copyOfRange(half, raw.size))
            return byteArrayOf(0x30, body.size.toByte()) + body
        }
    }
}
