// Vetra Android Auto engine - wireless start-up over Bluetooth.
#pragma once

#include <atomic>
#include <optional>
#include <string>
#include <thread>

namespace vetra {

struct WifiInfo {
    std::string iface, ssid, psk, security, bssid, ip;
    int channel = 0;
};

// The Wi-Fi the phone has to join to reach us (home network, or Vetra's own hotspot when that
// is switched on), from the root helper since NetworkManager keeps the passphrase root-only.
std::optional<WifiInfo> currentWifi();

/**
 * Advertises the Android Auto wireless RFCOMM service through BlueZ. When a paired phone
 * connects to it, tells the phone which Wi-Fi to join and where our TCP server listens;
 * the phone then opens the projection connection to that port.
 */
class WirelessLauncher {
public:
    void start(int tcpPort);
    // Ask paired phones to reconnect Bluetooth (which makes them try wireless Android Auto).
    void kick() { kick_ = true; }
    std::string adapterAddress() const;

private:
    void run();

    int tcpPort_ = 5288;
    std::atomic<bool> kick_{true};
    std::thread thread_;
};

} // namespace vetra
