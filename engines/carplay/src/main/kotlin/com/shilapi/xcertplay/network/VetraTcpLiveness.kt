// Linux/JVM replacement for DiPlay's network/TcpLiveness.kt (DiPlay, GPL-3.0, shihabal3amri and contributors).
// Same keep-alive values; the JVM exposes them through ExtendedSocketOptions instead of android.system.Os.
package com.shilapi.xcertplay.network

import java.net.Socket
import jdk.net.ExtendedSocketOptions

/** Detect a vanished peer, without treating a legitimately idle CarPlay screen as a failure. */
internal object TcpLiveness {
    fun configure(socket: Socket, diagnostic: (String) -> Unit) {
        socket.keepAlive = true
        try {
            socket.setOption(ExtendedSocketOptions.TCP_KEEPIDLE, 10)
            socket.setOption(ExtendedSocketOptions.TCP_KEEPINTERVAL, 3)
            socket.setOption(ExtendedSocketOptions.TCP_KEEPCOUNT, 3)
            diagnostic("TCP peer health enabled idle=10s interval=3s count=3")
        } catch (failure: Exception) {
            diagnostic("TCP peer health tuning unavailable: ${failure.javaClass.simpleName}")
        }
    }
}
