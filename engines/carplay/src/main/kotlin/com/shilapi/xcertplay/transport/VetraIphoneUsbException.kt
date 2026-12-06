// Copied from DiPlay transport/IphoneUsbHost.kt (DiPlay, GPL-3.0, shihabal3amri and contributors):
// the iAP2 clients use these exception types; the rest of that file is Android USB host code we do not need.
package com.shilapi.xcertplay.transport

import java.io.IOException

sealed class IphoneUsbException(message: String, cause: Throwable? = null) : IOException(message, cause) {
    class PermissionDenied(message: String, cause: Throwable? = null) : IphoneUsbException(message, cause)
    class DeviceUnavailable(message: String, cause: Throwable? = null) : IphoneUsbException(message, cause)
    class TimedOut(message: String, cause: Throwable? = null) : IphoneUsbException(message, cause)
    class Protocol(message: String) : IphoneUsbException(message)
}
