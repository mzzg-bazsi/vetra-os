package hu.vetra.carplay

import com.shilapi.xcertplay.airplay.AirPlayConfig
import com.shilapi.xcertplay.airplay.AirPlayContact
import com.shilapi.xcertplay.airplay.AirPlayDeviceInfo
import com.shilapi.xcertplay.airplay.AirPlayDisplayConfig
import com.shilapi.xcertplay.airplay.AirPlayIcon
import com.shilapi.xcertplay.airplay.AirPlayIdentity
import com.shilapi.xcertplay.airplay.AirPlaySession
import com.shilapi.xcertplay.airplay.AirPlaySessionListener
import com.shilapi.xcertplay.airplay.CarPlayMediaEngine
import com.shilapi.xcertplay.airplay.PairingStore
import com.shilapi.xcertplay.iap2.session.Iap2Session
import com.shilapi.xcertplay.mfi.Iap2MfiAuthenticationClient
import com.shilapi.xcertplay.mfi.MfiAuthenticator
import com.shilapi.xcertplay.network.AirPlayPortSelector
import com.shilapi.xcertplay.transport.BlockingDuplexByteStream
import com.shilapi.xcertplay.transport.Iap2IdentificationConfig
import com.shilapi.xcertplay.transport.Iap2WirelessCarPlayEndpoint
import com.shilapi.xcertplay.transport.Iap2WirelessControlClient
import com.shilapi.xcertplay.transport.Iap2WirelessIdentification
import com.shilapi.xcertplay.transport.Iap2WirelessLinkRole
import com.shilapi.xcertplay.transport.forWirelessLink
import java.io.File
import java.net.InetAddress
import java.net.ServerSocket
import java.util.concurrent.Executors

/**
 * Wireless CarPlay over the existing Wi-Fi, following DiPlay's controller (orchestration/CarPlayController.kt,
 * runWireless/startWirelessTunnelControl) with Linux pieces in place of Android's:
 *
 *  1. AirPlay listener on the Wi-Fi address, `_airplay._tcp` published through Avahi.
 *  2. Bluetooth RFCOMM to the paired iPhone's iAP2 service; DiPlay's iAP2 stack authenticates with
 *     the MFi identity and sends the Wi-Fi credentials and our AirPlay endpoint.
 *  3. The iPhone joins (it is already on the same Wi-Fi) and opens AirPlay; iAP2 then continues
 *     inside the AirPlay tunnel, and media flows through [MediaBridge] to the shell.
 */
class CarPlayHost(
    private val shell: ShellLink,
    private val mfi: MfiAuthenticator,
    private val store: Store,
) : ShellLink.Handler {
    @Volatile private var display = Display(800, 480, 133)
    @Volatile private var displayReceived = false
    @Volatile private var enabled = true
    @Volatile private var darkTheme = true
    @Volatile private var rightHand = false
    @Volatile private var session: AirPlaySession? = null
    @Volatile private var phoneName = ""
    @Volatile private var iap2: BlockingDuplexByteStream? = null
    private val wake = Object()

    private val identity: AirPlayIdentity = store.identity()
    private val pairings = PairingStore { id, key -> store.savePairing(id, key) }.also { p ->
        store.pairings().forEach { (id, key) -> p.save(id, key) }
    }
    private val media = MediaBridge(shell) { display.streamWidth to display.streamHeight }
    private val engine = CarPlayMediaEngine(media)
    private val bonjour = Bonjour()
    private val tunnelExecutor = Executors.newSingleThreadExecutor { r -> Thread(r, "iap2-tunnel").apply { isDaemon = true } }
    private var server: ServerSocket? = null
    private val touches = HashMap<Int, AirPlayContact>()

    data class Display(val width: Int, val height: Int, val dpi: Int) {
        // 800x480 7" panels (Pi v1 and the common clones) are 154x86 mm: the pixels are not square,
        // so the dpi estimate would make CarPlay draw everything ~8 % too wide.
        private val panel800 = width == 800 && height == 480
        val mmW = if (panel800) 154 else (width * 25.4 / dpi).toInt()
        val mmH = if (panel800) 86 else (height * 25.4 / dpi).toInt()
        // Ask the iPhone for at least 720 lines in the panel's physical aspect; the shell scales the
        // picture onto the panel, which is sharper than CarPlay's own low-res layout and undoes the
        // non-square pixels.
        val streamHeight = maxOf(height, 720) and 1.inv()
        val streamWidth = if (height >= 720) width and 1.inv()
            else (streamHeight * mmW / mmH / 16) * 16   // 800x480 -> 1280x720
    }

    // ------------------------------------------------------------------ main loop

    fun run() {
        synchronized(wake) { while (!displayReceived) wake.wait(5000) }
        while (true) {
            try {
                cycle()
            } catch (e: Exception) {
                Log.w("CarPlay: ${e.message ?: e.javaClass.simpleName}", e)
                shell.state("error", message = e.message ?: "Hiba")
            }
            sleep(4000)
        }
    }

    private fun cycle() {
        if (!enabled) {
            shell.state("idle", message = "Kikapcsolva")
            bonjour.stop()
            sleep(Long.MAX_VALUE)
            return
        }
        // A session already running (reconnected over Wi-Fi without Bluetooth): just watch it.
        session?.let { s ->
            if (!s.isClosed) { sleep(3000); return }
        }

        val wifi = Wifi.current()
        if (wifi == null) {
            shell.state("waiting", message = "Nincs WiFi-kapcsolat")
            return
        }
        val btMac = Bluetooth.adapterAddress() ?: run {
            shell.state("error", message = "Nincs Bluetooth")
            return
        }
        val config = airPlayConfig(deviceId = wifi.mac, btMac = btMac)
        val port = ensureServer(config)
        val advertised = config.copy(port = port)
        bonjour.publish(advertised, identity)

        // Known iPhones can be asked to connect over Wi-Fi directly, Bluetooth is the first-time path.
        for ((host, ctrlPort) in bonjour.findIphones()) {
            Log.d("probing iPhone control service $host:$ctrlPort -> ${bonjour.probe(host, ctrlPort, advertised)}")
        }
        if (session?.isClosed == false) return

        val phones = Bluetooth.pairedPhones()
        val phone = phones.filter { it.connected && it.name.contains("iPhone", true) }.firstOrNull()
            ?: phones.firstOrNull { it.name.contains("iPhone", true) }
            ?: phones.firstOrNull { it.connected }
        if (phone == null) {
            shell.state("waiting", message = "Párosíts egy iPhone-t a Beállítások → Telefonok oldalon")
            return
        }

        shell.state("connecting", phone = phone.name)
        Log.i("iAP2 over Bluetooth to ${phone.name}")
        val stream = Bluetooth.connectIap2(phone.mac)
        iap2 = stream
        try {
            val channel = Iap2Session.openWireless(stream, onTrace = { Log.d(it) })
            val wirelessId = Iap2WirelessIdentification(btMac, wifi.ssid)
            val endpoint = Iap2WirelessCarPlayEndpoint(
                ssid = wifi.ssid,
                passphrase = wifi.passphrase,
                channel = wifi.channel,
                security = wifi.security,
                ipAddresses = listOf(wifi.address.hostAddress),
                airPlayPort = port,
                deviceIdentifier = wifi.mac,
                publicKey = identity.publicKeyHex,
                sourceVersion = SOURCE_VERSION,
                accessPointBssid = wifi.bssid,
            )
            val ident = identification(btMac)
            engine.setIapTunnelHandler { tunnel -> startTunnel(tunnel, ident.forWirelessLink(Iap2WirelessLinkRole.RUNTIME_TUNNEL, wirelessId), endpoint) }
            val result = Iap2WirelessControlClient(channel, Iap2MfiAuthenticationClient(mfi)).run(
                identification = ident.forWirelessLink(Iap2WirelessLinkRole.BLUETOOTH_BOOTSTRAP, wirelessId),
                endpoint = endpoint,
                keepAliveAfterDeadline = { session?.isClosed == false },
                onProgress = { Log.d("iap2: $it") },
            )
            Log.d("Bluetooth iAP2 ended: ${result.terminal} stage=${result.stage}")
        } finally {
            stream.close()
            iap2 = null
        }
        // Bluetooth is only the bootstrap; while AirPlay runs, keep watching it.
        while (session?.isClosed == false) sleep(2000)
    }

    private fun startTunnel(tunnel: BlockingDuplexByteStream, ident: Iap2IdentificationConfig, endpoint: Iap2WirelessCarPlayEndpoint): Boolean {
        val channel = try {
            Iap2Session.openTunnel(tunnel, onTrace = { Log.d(it) })
        } catch (e: Exception) {
            Log.w("iAP2 tunnel open failed", e)
            return false
        }
        tunnelExecutor.execute {
            try {
                Iap2WirelessControlClient(channel, Iap2MfiAuthenticationClient(mfi)).run(
                    identification = ident,
                    endpoint = endpoint,
                    timeoutMillis = Iap2WirelessControlClient.NO_TIMEOUT_MILLIS,
                    onReady = {
                        Log.d("iAP2 tunnel ready; Bluetooth bootstrap no longer needed")
                        iap2?.close()
                    },
                    onProgress = { Log.d("iap2 tunnel: $it") },
                )
            } catch (e: Exception) {
                Log.w("iAP2 tunnel ended", e)
            }
        }
        return true
    }

    // ------------------------------------------------------------------ AirPlay server

    private fun ensureServer(config: AirPlayConfig): Int {
        server?.let { if (!it.isClosed) return it.localPort }
        val s = AirPlayPortSelector.bind(InetAddress.getByName("0.0.0.0"), config.port) { busy, bound ->
            Log.w("AirPlay port $busy busy, using $bound")
        }
        server = s
        Thread({ acceptLoop(s, config.copy(port = s.localPort)) }, "airplay-accept").apply { isDaemon = true; start() }
        Log.i("AirPlay listening on port ${s.localPort}")
        return s.localPort
    }

    private fun acceptLoop(server: ServerSocket, baseConfig: AirPlayConfig) {
        while (!server.isClosed) {
            val socket = try { server.accept() } catch (e: Exception) { break }
            socket.tcpNoDelay = true
            socket.keepAlive = true
            // Each connection gets the current display/theme settings.
            val config = airPlayConfig(baseConfig.deviceId, baseConfig.btMac).copy(port = baseConfig.port)
            session?.takeIf { !it.isClosed }?.close()
            val s = AirPlaySession(socket, config, identity, pairings, mfi, listener, engine)
            session = s
            s.start()
        }
    }

    private val listener = object : AirPlaySessionListener {
        override fun onSessionActive(session: AirPlaySession) {
            shell.state("connected", phone = phoneName.ifEmpty { "iPhone" })
            session.setNightMode(darkTheme)
            shell.requestFocus(true)
        }

        override fun onSessionEnded(session: AirPlaySession) {
            if (this@CarPlayHost.session === session) {
                media.reset()
                shell.state("waiting", message = "A kapcsolat megszakadt")
                synchronized(wake) { wake.notifyAll() }
            }
        }

        override fun onDeviceInfo(session: AirPlaySession, info: AirPlayDeviceInfo) {
            phoneName = info.name
            shell.state("connected", phone = info.name)
        }

        // CarPlay's own "car" button: show the Vetra menu.
        override fun onHostUiRequested(session: AirPlaySession) = shell.requestFocus(false)

        override fun onTransportError(message: String) = Log.w("AirPlay: $message")
        override fun onDebugLog(message: String) = Log.d(message)
    }

    // ------------------------------------------------------------------ configuration

    private fun airPlayConfig(deviceId: String, btMac: String): AirPlayConfig {
        val d = display
        return AirPlayConfig(
            deviceName = DEVICE_NAME,
            deviceId = deviceId,
            btMac = btMac,
            sourceVersion = SOURCE_VERSION,
            main = AirPlayDisplayConfig(widthPixels = d.streamWidth, heightPixels = d.streamHeight,
                // CarPlay uses the physical size for its UI scale and pixel aspect.
                widthPhysicalMm = d.mmW, heightPhysicalMm = d.mmH,
                // The Pi decodes in software: 30 fps for streams above the panel's size.
                fps = if (d.streamHeight > d.height) 30 else 60,
                // Square corners: the picture fills the rectangular panel instead of CarPlay's
                // rounded mask (DiPlay's option; ChairPlay uses it the same way).
                mainDisplayCornerMasks = true),
            rightHandDrive = rightHand,
            // Offer a (Opus) microphone even though the Pi has none: without an input format the
            // wireless iPhone opens no audio stream and plays on its own speaker. Finding from
            // ChairPlay by NumberOneBot (carplay/CarPlayConfig.kt); the media engine keeps its
            // microphone off, so nothing is recorded.
            microphone = true,
            microphoneOpus = true,
            // DiPlay's buffered music stream (iOS 17+): apps that support it send music ahead over
            // TCP and DiPlay feeds it to us in real time, so Wi-Fi gaps no longer stutter.
            mainBufferedAudio = true,
            manufacturer = "Vetra",
            model = "VetraOS",
            oemLabel = DEVICE_NAME,
            icons = OEM_ICONS,
        )
    }

    private fun identification(btMac: String) = Iap2IdentificationConfig(
        name = DEVICE_NAME,
        modelIdentifier = "VetraOS",
        manufacturer = "Vetra",
        serialNumber = "VETRA-" + btMac.replace(":", ""),
        firmwareVersion = System.getenv("VETRA_VERSION") ?: "1.0",
        hardwareVersion = "1.0",
        carPlayUsbInterfaceNumber = 0,
        language = "hu",
        externalAccessoryProtocol = "hu.vetra.carplay",
    )

    // ------------------------------------------------------------------ shell input

    override fun onDisplay(json: Map<String, Any?>) {
        val w = (json["width"] as? Number)?.toInt() ?: return
        val h = (json["height"] as? Number)?.toInt() ?: return
        display = Display(w, h, (json["dpi"] as? Number)?.toInt() ?: 133)
        darkTheme = json["theme"] != "light"
        rightHand = json["rightHand"] == true
        displayReceived = true
        synchronized(wake) { wake.notifyAll() }
    }

    override fun onSettings(json: Map<String, Any?>) {
        val wasEnabled = enabled
        enabled = json["enabled"] != false
        darkTheme = json["theme"] != "light"
        rightHand = json["rightHand"] == true
        session?.setNightMode(darkTheme)
        if (!enabled && wasEnabled) session?.close()
        if (enabled != wasEnabled) synchronized(wake) { wake.notifyAll() }
    }

    override fun onTouch(action: Int, points: List<Triple<Int, Int, Int>>) {
        val s = session ?: return
        synchronized(touches) {
            // The shell sends video pixels; DiPlay wants 0..1 and scales by the declared display size.
            val w = display.streamWidth.coerceAtLeast(1).toDouble()
            val h = display.streamHeight.coerceAtLeast(1).toDouble()
            for ((id, x, y) in points) {
                val slot = id % TOUCH_SLOTS
                touches[slot] = AirPlayContact(slot, (x / w).coerceIn(0.0, 1.0), (y / h).coerceIn(0.0, 1.0),
                    down = action == 0 || action == 1)
            }
            s.sendTouch(touches.values.toList())
            if (action >= 2) points.forEach { touches.remove(it.first % TOUCH_SLOTS) }
        }
    }

    override fun onKey(key: String, down: Boolean) {
        if (key == "siri" && down) session?.invokeSiri()
    }

    override fun onFocus(visible: Boolean) {
        if (visible) media.requestKeyframe()
    }

    override fun onKeyframe() = media.requestKeyframe()

    override fun onCommand(command: String) {
        when (command) {
            "disconnect" -> session?.close()
            "forget" -> {
                session?.close()
                store.forgetPairings()
                pairings.clear()
                Log.i("CarPlay pairings forgotten")
            }
        }
    }

    private fun sleep(ms: Long) = synchronized(wake) { wake.wait(ms.coerceAtMost(Long.MAX_VALUE / 2)) }

    companion object {
        const val DEVICE_NAME = "Vetra"
        // The AirPlay receiver version DiPlay announces (common/.../CarPlayHostActivity.kt).
        const val SOURCE_VERSION = "950.7.1"
        private val TOUCH_SLOTS = com.shilapi.xcertplay.airplay.AirPlayHid.TOUCH_CONTACTS
        // The icon of CarPlay's "back to the car" button (Vetra logo, rendered from shell/assets/logo.svg).
        private val OEM_ICONS = listOf(120, 180, 256).mapNotNull { size ->
            CarPlayHost::class.java.getResourceAsStream("/icons/oem-$size.png")?.use { AirPlayIcon(size, size, it.readBytes()) }
        }
    }
}
