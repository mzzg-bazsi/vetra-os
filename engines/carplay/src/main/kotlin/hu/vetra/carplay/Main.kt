package hu.vetra.carplay

import java.io.File

/**
 * vetra-carplay: wireless CarPlay engine. Connects to the shell, checks the MFi identity,
 * then runs [CarPlayHost] forever (systemd restarts it if it ever exits).
 */
fun main() {
    val shell = ShellLink(System.getenv("VETRA_SOCKET") ?: "/run/vetra/shell.sock")
    val mfiDir = File(System.getenv("VETRA_MFI_DIR") ?: "/var/lib/vetra/mfi")
    val stateDir = File(System.getenv("STATE_DIRECTORY") ?: "/var/lib/vetra/carplay")

    var host: CarPlayHost? = null
    val idle = object : ShellLink.Handler {
        override fun onDisplay(json: Map<String, Any?>) { host?.onDisplay(json) ?: run { pendingDisplay = json } }
        override fun onTouch(action: Int, points: List<Triple<Int, Int, Int>>) { host?.onTouch(action, points) }
        override fun onKey(key: String, down: Boolean) { host?.onKey(key, down) }
        override fun onFocus(visible: Boolean) { host?.onFocus(visible) }
        override fun onKeyframe() { host?.onKeyframe() }
        override fun onSettings(json: Map<String, Any?>) { host?.onSettings(json) ?: run { pendingSettings = json } }
        override fun onCommand(command: String) { host?.onCommand(command) }
    }
    shell.start(idle)
    Log.shell = shell
    Log.i("CarPlay engine starting")

    if (!FileMfiAuthenticator.present(mfiDir)) {
        shell.state("error", message = "Hiányoznak az MFi-fájlok")
        Log.w("MFi files missing in $mfiDir (identity.pk8, certificate.p7b)")
        while (true) Thread.sleep(60_000)   // nothing to do until the files are installed and we restart
    }
    val mfi = try {
        FileMfiAuthenticator(mfiDir)
    } catch (e: Exception) {
        shell.state("error", message = "Hibás MFi-fájlok: ${e.message}")
        while (true) Thread.sleep(60_000)
        @Suppress("UNREACHABLE_CODE") return
    }
    mfi.selfCheck()?.let {
        shell.state("error", message = "MFi: $it")
        Log.w("MFi self-check failed: $it")
        while (true) Thread.sleep(60_000)
    }
    Log.i("MFi identity loaded (protocol ${mfi.protocolMajor()}.x)")

    val h = CarPlayHost(shell, mfi, Store(stateDir))
    host = h
    pendingDisplay?.let(h::onDisplay)
    pendingSettings?.let(h::onSettings)
    h.run()
}

@Volatile private var pendingDisplay: Map<String, Any?>? = null
@Volatile private var pendingSettings: Map<String, Any?>? = null
