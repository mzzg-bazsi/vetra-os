package hu.vetra.carplay

import com.shilapi.xcertplay.airplay.AirPlayConfig
import com.shilapi.xcertplay.airplay.AirPlayIdentity
import com.shilapi.xcertplay.airplay.AirPlayInfoPlist
import com.shilapi.xcertplay.transport.BlockingDuplexByteStream
import com.shilapi.xcertplay.transport.Iap2WirelessSecurity
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.Inet4Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.NetworkInterface
import java.net.Socket
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.TimeUnit

private const val HELPER = "/usr/lib/vetra/vetra-helper"
private const val BT_HELPER = "/usr/lib/vetra/vetra-bt-iap2"

private fun runText(vararg cmd: String, timeoutSeconds: Long = 10): String? = try {
    val p = ProcessBuilder(*cmd).redirectErrorStream(false).start()
    val out = p.inputStream.readBytes().toString(Charsets.UTF_8)
    if (p.waitFor(timeoutSeconds, TimeUnit.SECONDS) && p.exitValue() == 0) out else null
} catch (e: IOException) {
    null
}

// ------------------------------------------------------------------ Wi-Fi

/** The network the iPhone must join to reach us: the home Wi-Fi, or our own access point. */
data class WifiNetwork(
    val ssid: String,
    val passphrase: String,
    val security: Iap2WirelessSecurity,
    val channel: Int,
    val bssid: ByteArray?,
    val iface: String,
    val address: InetAddress,
    val mac: String,
)

object Wifi {
    /** Asks the root helper (NetworkManager secrets are root-only) and the kernel for the active Wi-Fi. */
    fun current(): WifiNetwork? {
        val json = runText("sudo", "-n", HELPER, "wifi-info")?.let { Json.parseObject(it) } ?: return null
        val iface = json["iface"] as? String ?: return null
        val ssid = json["ssid"] as? String ?: return null
        val nif = NetworkInterface.getByName(iface) ?: return null
        val address = nif.inetAddresses.toList().firstOrNull { it is Inet4Address } ?: return null
        val mac = nif.hardwareAddress?.joinToString(":") { "%02X".format(it) } ?: return null
        val security = when ((json["security"] as? String ?: "").lowercase()) {
            "", "none", "open" -> Iap2WirelessSecurity.NONE
            "wep" -> Iap2WirelessSecurity.WEP
            "sae" -> Iap2WirelessSecurity.WPA3_ONLY
            "sae-transition", "wpa-psk-sae" -> Iap2WirelessSecurity.WPA3_TRANSITION
            else -> Iap2WirelessSecurity.WPA_WPA2
        }
        val bssid = (json["bssid"] as? String)?.split(":")?.takeIf { it.size == 6 }
            ?.map { it.toInt(16).toByte() }?.toByteArray()
        return WifiNetwork(ssid, json["psk"] as? String ?: "", security, (json["channel"] as? Number)?.toInt() ?: 0,
            bssid, iface, address, mac)
    }
}

// ------------------------------------------------------------------ Bonjour (Avahi)

/**
 * Publishes `_airplay._tcp` through the system's Avahi daemon and finds iPhones' `_carplay-ctrl._tcp`.
 * TXT records and the connect probe are DiPlay's (network/CarPlayBonjour.kt, CarPlayBonjourProtocol,
 * GPL-3.0, shihabal3amri and contributors); DiPlay publishes them with JmDNS/Android NSD instead.
 */
class Bonjour {
    private var publisher: Process? = null

    @Synchronized
    fun publish(config: AirPlayConfig, identity: AirPlayIdentity) {
        stop()
        val txt = linkedMapOf(
            "deviceid" to config.deviceId,
            "features" to featuresTxt(AirPlayInfoPlist.features(config)),
            "flags" to "0x4",
            "model" to config.model,
            "srcvers" to config.sourceVersion,
            "protovers" to "1.1",
            "pi" to identity.pairingId,
            "pk" to identity.publicKeyHex,
        ).map { (k, v) -> "$k=$v" }
        publisher = ProcessBuilder(listOf("avahi-publish-service", config.deviceName, "_airplay._tcp", config.port.toString()) + txt)
            .redirectErrorStream(true).redirectOutput(ProcessBuilder.Redirect.DISCARD).start()
    }

    @Synchronized
    fun stop() {
        publisher?.destroy()
        publisher = null
    }

    /** iPhones that already know us and advertise their CarPlay control service on this network. */
    fun findIphones(): List<Pair<String, Int>> {
        val out = runText("avahi-browse", "-rpt", "_carplay-ctrl._tcp", timeoutSeconds = 6) ?: return emptyList()
        // =;iface;IPv4;name;type;domain;host;address;port;txt
        return out.lines().filter { it.startsWith("=") }.mapNotNull { line ->
            val f = line.split(';')
            if (f.size < 9 || f[2] != "IPv4") null else f[7] to (f[8].toIntOrNull() ?: return@mapNotNull null)
        }.distinct()
    }

    /** Asks a known iPhone to open CarPlay to us (GET /ctrl-int/1/connect), as DiPlay's probe does. */
    fun probe(host: String, port: Int, config: AirPlayConfig): String? = try {
        Socket().use { s ->
            s.connect(InetSocketAddress(host, port), 3000)
            s.soTimeout = 5000
            val request = "GET /ctrl-int/1/connect HTTP/1.1\r\n" +
                "Host: $host:$port\r\n" +
                "User-Agent: AirPlay/${config.sourceVersion}\r\n" +
                "AirPlay-Receiver-Device-ID: ${config.deviceId.replace(":", "")}\r\n" +
                "Connection: close\r\n\r\n"
            s.getOutputStream().write(request.toByteArray(Charsets.US_ASCII))
            s.getInputStream().bufferedReader().readLine()
        }
    } catch (e: IOException) {
        null
    }

    private fun featuresTxt(features: Long): String {
        val low = "0x${(features and 0xffffffffL).toString(16)}"
        val high = features ushr 32
        return if (high == 0L) low else "$low,0x${high.toString(16)}"
    }
}

// ------------------------------------------------------------------ Bluetooth

data class PairedPhone(val mac: String, val name: String, val connected: Boolean)

/**
 * Bluetooth via the small C helper (os/helpers/vetra-bt-iap2.c), which talks to BlueZ over D-Bus:
 * `list` prints paired devices, `connect <MAC>` opens the iPhone's iAP2 RFCOMM service and then
 * relays it over its stdin/stdout, which this class exposes as DiPlay's [BlockingDuplexByteStream].
 */
object Bluetooth {
    fun adapterAddress(): String? = runText(BT_HELPER, "address")?.trim()?.takeIf { it.length == 17 }

    fun pairedPhones(): List<PairedPhone> = runText(BT_HELPER, "list")?.lines()?.mapNotNull { line ->
        val f = line.split('\t')
        if (f.size < 3) null else PairedPhone(f[0], f[2], f[1] == "1")
    } ?: emptyList()

    fun connectIap2(mac: String): HelperStream {
        require(Regex("[0-9A-Fa-f:]{17}").matches(mac)) { "bad Bluetooth address" }
        val p = ProcessBuilder(BT_HELPER, "connect", mac).redirectError(ProcessBuilder.Redirect.PIPE).start()
        // The helper writes "CONNECTED" to stderr once the RFCOMM link is up, or exits with an error.
        val status = p.errorStream.bufferedReader()
        val first = status.readLine()
        if (first == null || !first.startsWith("CONNECTED")) {
            p.destroy()
            throw IOException("iAP2 Bluetooth connect failed: ${first ?: "helper exited ${p.waitFor()}"}")
        }
        Thread({ status.forEachLine { Log.d("bt: $it") } }, "bt-helper-log").apply { isDaemon = true; start() }
        return HelperStream(p)
    }
}

/** A child process's stdout/stdin as a [BlockingDuplexByteStream]. */
class HelperStream(private val process: Process) : BlockingDuplexByteStream {
    private val output: OutputStream = process.outputStream
    private val chunks = ArrayBlockingQueue<ByteArray>(256)

    init {
        Thread({
            val input: InputStream = process.inputStream
            val buf = ByteArray(4096)
            try {
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    chunks.put(buf.copyOf(n))
                }
            } catch (_: Exception) {
            }
            chunks.offer(ByteArray(0))   // EOF marker
        }, "bt-reader").apply { isDaemon = true; start() }
    }

    @Volatile private var eof = false

    override fun send(data: ByteArray) {
        output.write(data)
        output.flush()
    }

    private var pending: ByteArray? = null

    @Synchronized
    override fun recv(maxBytes: Int, timeoutMillis: Long): ByteArray? {
        if (eof) return ByteArray(0)
        val chunk = pending ?: chunks.poll(timeoutMillis, TimeUnit.MILLISECONDS) ?: return null
        pending = null
        if (chunk.isEmpty()) {
            eof = true
            return chunk
        }
        if (chunk.size <= maxBytes) return chunk
        pending = chunk.copyOfRange(maxBytes, chunk.size)
        return chunk.copyOf(maxBytes)
    }

    override fun close() {
        process.destroy()
    }

    val alive: Boolean get() = process.isAlive
}

// ------------------------------------------------------------------ persistence

/** Accessory identity and paired iPhones, kept in the engine's state directory. */
class Store(private val dir: File) {
    init { dir.mkdirs() }

    fun identity(): AirPlayIdentity {
        val f = File(dir, "identity")
        if (f.isFile) {
            val l = f.readLines()
            if (l.size >= 3) return AirPlayIdentity(l[0].hex(), l[1].hex(), l[2])
        }
        return AirPlayIdentity.generate().also {
            f.writeText("${it.privateKey.toHex()}\n${it.publicKey.toHex()}\n${it.pairingId}\n")
            f.setReadable(false, false); f.setReadable(true, true)
        }
    }

    fun pairings(): Map<String, ByteArray> = File(dir, "pairings").listFiles().orEmpty()
        .associate { it.name.unescape() to it.readText().trim().hex() }

    fun savePairing(id: String, key: ByteArray) {
        File(dir, "pairings").apply { mkdirs() }.resolve(id.escape()).writeText(key.toHex())
    }

    fun forgetPairings() {
        File(dir, "pairings").deleteRecursively()
    }

    private fun String.escape() = java.net.URLEncoder.encode(this, Charsets.UTF_8)
    private fun String.unescape() = java.net.URLDecoder.decode(this, Charsets.UTF_8)
}

fun ByteArray.toHex() = joinToString("") { "%02x".format(it) }
fun String.hex(): ByteArray = chunked(2).map { it.toInt(16).toByte() }.toByteArray()
