// Stand-in for android.os.Build: DiPlay picks code paths by API level; we behave like a current Android.
package android.os

object Build {
    object VERSION {
        @JvmField val SDK_INT: Int = 35
        @JvmField val RELEASE: String = "15"
    }
    object VERSION_CODES {
        const val N = 24; const val O = 26; const val P = 28; const val Q = 29; const val R = 30
        const val S = 31; const val TIRAMISU = 33; const val UPSIDE_DOWN_CAKE = 34
    }
    @JvmField val MANUFACTURER: String = "Vetra"
    @JvmField val MODEL: String = "Vetra"
    @JvmField val BRAND: String = "Vetra"
    @JvmField val DEVICE: String = "vetra"
    @JvmField val PRODUCT: String = "vetra"
    @JvmField val HARDWARE: String = "rpi4"
}

object Process {
    const val THREAD_PRIORITY_AUDIO = -16
    const val THREAD_PRIORITY_URGENT_AUDIO = -19
    const val THREAD_PRIORITY_DISPLAY = -4
    const val THREAD_PRIORITY_URGENT_DISPLAY = -8
    @JvmStatic fun setThreadPriority(priority: Int) {}   // the systemd unit sets the engine's scheduling
    @JvmStatic fun myPid(): Int = ProcessHandle.current().pid().toInt()
}
