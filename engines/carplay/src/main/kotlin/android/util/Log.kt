// Stand-in for android.util.Log so DiPlay's protocol code runs on the plain JVM (logs go to stderr/journald).
package android.util

object Log {
    private fun out(level: String, tag: String?, msg: String?, tr: Throwable? = null): Int {
        System.err.println("$level/$tag: $msg${tr?.let { " ($it)" } ?: ""}")
        return 0
    }
    @JvmStatic fun v(tag: String?, msg: String): Int = 0
    @JvmStatic fun d(tag: String?, msg: String): Int = if (DEBUG) out("D", tag, msg) else 0
    @JvmStatic fun d(tag: String?, msg: String, tr: Throwable?): Int = if (DEBUG) out("D", tag, msg, tr) else 0
    @JvmStatic fun i(tag: String?, msg: String): Int = out("I", tag, msg)
    @JvmStatic fun i(tag: String?, msg: String, tr: Throwable?): Int = out("I", tag, msg, tr)
    @JvmStatic fun w(tag: String?, msg: String): Int = out("W", tag, msg)
    @JvmStatic fun w(tag: String?, msg: String?, tr: Throwable?): Int = out("W", tag, msg, tr)
    @JvmStatic fun w(tag: String?, tr: Throwable?): Int = out("W", tag, null, tr)
    @JvmStatic fun e(tag: String?, msg: String): Int = out("E", tag, msg)
    @JvmStatic fun e(tag: String?, msg: String?, tr: Throwable?): Int = out("E", tag, msg, tr)
    @JvmStatic fun isLoggable(tag: String?, level: Int): Boolean = DEBUG
    @JvmStatic fun getStackTraceString(tr: Throwable?): String = tr?.stackTraceToString() ?: ""
    const val VERBOSE = 2
    const val DEBUG_LEVEL = 3
    private val DEBUG = System.getenv("VETRA_DEBUG") == "1"
}
