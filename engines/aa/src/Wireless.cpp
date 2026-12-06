// Vetra Android Auto engine - wireless start-up over Bluetooth.
//
// The RFCOMM exchange (WifiVersionRequest/WifiStartRequest -> WifiInfoRequest -> WifiInfoResponse,
// framed as u16 length + u16 message id, big-endian) follows openauto's btservice
// (AndroidBluetoothServer.cpp, github.com/opencardev/openauto, GPL-3.0). The service UUID and
// message definitions come from aasdk's aap_protobuf/aaw (opencardev/aasdk, GPL-3.0).
#include "Wireless.hpp"

#include "ShellLink.hpp"

#include <aap_protobuf/aaw/MessageId.pb.h>
#include <aap_protobuf/aaw/WifiConnectionStatus.pb.h>
#include <aap_protobuf/aaw/WifiInfoResponse.pb.h>
#include <aap_protobuf/aaw/WifiStartRequest.pb.h>
#include <aap_protobuf/aaw/WifiStartResponse.pb.h>
#include <aap_protobuf/aaw/WifiVersionRequest.pb.h>

#include <arpa/inet.h>
#include <boost/json.hpp>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <systemd/sd-bus.h>
#include <unistd.h>
#include <vector>

namespace vetra {
namespace {

constexpr const char *kAawUuid = "4de17a00-52cb-11e6-bdf4-0800200c9a66";
constexpr const char *kProfilePath = "/hu/vetra/aaw";
constexpr const char *kAdapter = "/org/bluez/hci0";

std::string ipv4Of(const std::string &iface) {
    std::string ip;
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0) return ip;
    for (ifaddrs *a = list; a; a = a->ifa_next) {
        if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && iface == a->ifa_name) {
            char buf[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(a->ifa_addr)->sin_addr, buf, sizeof buf);
            ip = buf;
            break;
        }
    }
    freeifaddrs(list);
    return ip;
}

bool readExact(int fd, uint8_t *p, size_t n) {
    while (n > 0) {
        const ssize_t r = ::read(fd, p, n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        p += r;
        n -= size_t(r);
    }
    return true;
}

bool sendMessage(int fd, uint16_t id, const google::protobuf::Message &message) {
    const std::string body = message.SerializeAsString();
    std::vector<uint8_t> out = {uint8_t(body.size() >> 8), uint8_t(body.size()), uint8_t(id >> 8), uint8_t(id)};
    out.insert(out.end(), body.begin(), body.end());
    for (size_t off = 0; off < out.size();) {
        const ssize_t w = ::write(fd, out.data() + off, out.size() - off);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return false;
        off += size_t(w);
    }
    return true;
}

// One phone's RFCOMM link: runs on its own thread, owns fd.
void handoff(int fd, int port) {
    namespace aaw = aap_protobuf::aaw;
    namespace wp = aap_protobuf::service::wifiprojection::message;
    const auto wifi = currentWifi();
    if (!wifi || wifi->ip.empty()) {
        logLine("[aa] wireless: phone connected over Bluetooth, but this device is not on Wi-Fi");
        shell().state("error", "", "wireless", "Nincs Wi-Fi kapcsolat");
        ::close(fd);
        return;
    }
    logLine("[aa] wireless: sending " + wifi->ssid + " / " + wifi->ip + ":" + std::to_string(port) + " to the phone");
    shell().state("connecting", "", "wireless", "Kapcsolódás Wi-Fi-n");

    aaw::WifiStartRequest start;
    start.set_ip_address(wifi->ip);
    start.set_port(uint32_t(port));
    bool ok = sendMessage(fd, aaw::WIFI_VERSION_REQUEST, aaw::WifiVersionRequest()) &&
              sendMessage(fd, aaw::WIFI_START_REQUEST, start);

    while (ok) {
        uint8_t header[4];
        if (!readExact(fd, header, 4)) break;
        const uint16_t length = uint16_t(header[0] << 8 | header[1]);
        const uint16_t id = uint16_t(header[2] << 8 | header[3]);
        std::string body(length, '\0');
        if (length && !readExact(fd, reinterpret_cast<uint8_t *>(body.data()), length)) break;

        switch (id) {
        case aaw::WIFI_INFO_REQUEST: {
            aaw::WifiInfoResponse info;
            info.set_ssid(wifi->ssid);
            info.set_password(wifi->psk);
            info.set_bssid(wifi->bssid);
            info.set_security_mode(wifi->security == "none" ? wp::OPEN : wp::WPA2_PERSONAL);
            info.set_access_point_type(wp::STATIC);
            ok = sendMessage(fd, aaw::WIFI_INFO_RESPONSE, info);
            break;
        }
        case aaw::WIFI_START_RESPONSE: {
            aaw::WifiStartResponse response;
            response.ParseFromString(body);
            logLine("[aa] wireless: phone start response " + std::to_string(int(response.status())));
            break;
        }
        case aaw::WIFI_CONNECTION_STATUS: {
            aaw::WifiConnectionStatus status;
            status.ParseFromString(body);
            logLine("[aa] wireless: phone Wi-Fi status " + std::to_string(int(status.status())) +
                    (status.error_message().empty() ? "" : " (" + status.error_message() + ")"));
            if (status.status() != aaw::STATUS_SUCCESS) {
                shell().state("error", "", "wireless", "A telefon nem tudott csatlakozni a Wi-Fi-hez");
            }
            break;
        }
        default:
            break;   // WIFI_VERSION_RESPONSE and anything newer: nothing to do
        }
    }
    ::close(fd);
}

// ---- Profile1 (BlueZ calls these on our object)

int onNewConnection(sd_bus_message *m, void *userdata, sd_bus_error *) {
    const char *device;
    int fd;
    int r = sd_bus_message_read(m, "oh", &device, &fd);
    if (r < 0) return r;
    const int own = fcntl(fd, F_DUPFD_CLOEXEC, 3);
    const int port = *static_cast<int *>(userdata);
    if (own >= 0) std::thread(handoff, own, port).detach();
    return sd_bus_reply_method_return(m, "");
}

int onReply(sd_bus_message *m, void *, sd_bus_error *) { return sd_bus_reply_method_return(m, ""); }

const sd_bus_vtable kProfileVtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Release", "", "", onReply, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("NewConnection", "oha{sv}", "", onNewConnection, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestDisconnection", "o", "", onReply, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

// Device1.Connect() on every paired, disconnected device (fire and forget).
void connectPairedDevices(sd_bus *bus) {
    sd_bus_message *reply = nullptr;
    sd_bus_error err = SD_BUS_ERROR_NULL;
    if (sd_bus_call_method(bus, "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", &err,
                           &reply, "") < 0) {
        sd_bus_error_free(&err);
        return;
    }
    std::vector<std::string> targets;
    sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}");
    while (sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}") > 0) {
        const char *path;
        sd_bus_message_read(reply, "o", &path);
        sd_bus_message_enter_container(reply, 'a', "{sa{sv}}");
        while (sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
            const char *iface;
            sd_bus_message_read(reply, "s", &iface);
            const bool device = std::strcmp(iface, "org.bluez.Device1") == 0;
            int paired = 0, connected = 0;
            sd_bus_message_enter_container(reply, 'a', "{sv}");
            while (sd_bus_message_enter_container(reply, 'e', "sv") > 0) {
                const char *key, *contents;
                sd_bus_message_read(reply, "s", &key);
                sd_bus_message_peek_type(reply, nullptr, &contents);
                sd_bus_message_enter_container(reply, 'v', contents);
                if (device && std::strcmp(contents, "b") == 0 &&
                    (std::strcmp(key, "Paired") == 0 || std::strcmp(key, "Connected") == 0)) {
                    int v;
                    sd_bus_message_read(reply, "b", &v);
                    (key[0] == 'P' ? paired : connected) = v;
                } else {
                    sd_bus_message_skip(reply, contents);
                }
                sd_bus_message_exit_container(reply);
                sd_bus_message_exit_container(reply);
            }
            sd_bus_message_exit_container(reply);
            sd_bus_message_exit_container(reply);
            if (device && paired && !connected) targets.emplace_back(path);
        }
        sd_bus_message_exit_container(reply);
        sd_bus_message_exit_container(reply);
    }
    sd_bus_message_unref(reply);
    for (const auto &path : targets) {
        sd_bus_call_method_async(bus, nullptr, "org.bluez", path.c_str(), "org.bluez.Device1", "Connect", nullptr,
                                 nullptr, "");
    }
}

} // namespace

std::optional<WifiInfo> currentWifi() {
    FILE *p = ::popen("sudo -n /usr/lib/vetra/vetra-helper wifi-info 2>/dev/null", "r");
    if (!p) return std::nullopt;
    std::string out;
    char buf[512];
    while (size_t n = std::fread(buf, 1, sizeof buf, p)) out.append(buf, n);
    if (::pclose(p) != 0) return std::nullopt;
    boost::system::error_code ec;
    const auto value = boost::json::parse(out, ec);
    if (ec || !value.is_object()) return std::nullopt;
    const auto &o = value.as_object();
    auto str = [&](const char *k) {
        const auto *v = o.if_contains(k);
        return v && v->is_string() ? std::string(v->as_string()) : std::string();
    };
    WifiInfo info;
    info.iface = str("iface");
    info.ssid = str("ssid");
    info.psk = str("psk");
    info.security = str("security");
    info.bssid = str("bssid");
    if (const auto *c = o.if_contains("channel"); c && c->is_int64()) info.channel = int(c->as_int64());
    if (info.iface.empty() || info.ssid.empty()) return std::nullopt;
    info.ip = ipv4Of(info.iface);
    return info;
}

std::string WirelessLauncher::adapterAddress() const {
    sd_bus *bus = nullptr;
    if (sd_bus_open_system(&bus) < 0) return {};
    char *addr = nullptr;
    sd_bus_error err = SD_BUS_ERROR_NULL;
    std::string result;
    if (sd_bus_get_property_string(bus, "org.bluez", kAdapter, "org.bluez.Adapter1", "Address", &err, &addr) >= 0) {
        result = addr;
        free(addr);
    }
    sd_bus_error_free(&err);
    sd_bus_flush_close_unref(bus);
    return result;
}

void WirelessLauncher::start(int tcpPort) {
    tcpPort_ = tcpPort;
    thread_ = std::thread([this] { run(); });
    thread_.detach();
}

void WirelessLauncher::run() {
    sd_bus *bus = nullptr;
    if (sd_bus_open_system(&bus) < 0) {
        logLine("[aa] wireless: no system bus");
        return;
    }
    sd_bus_slot *slot = nullptr;
    sd_bus_add_object_vtable(bus, &slot, kProfilePath, "org.bluez.Profile1", kProfileVtable, &tcpPort_);

    // BlueZ may start after us (or restart): keep trying to register.
    bool registered = false;
    for (;;) {
        if (!registered) {
            sd_bus_message *msg = nullptr;
            sd_bus_error err = SD_BUS_ERROR_NULL;
            sd_bus_message_new_method_call(bus, &msg, "org.bluez", "/org/bluez", "org.bluez.ProfileManager1",
                                           "RegisterProfile");
            sd_bus_message_append(msg, "os", kProfilePath, kAawUuid);
            sd_bus_message_open_container(msg, 'a', "{sv}");
            sd_bus_message_append(msg, "{sv}", "Role", "s", "server");
            sd_bus_message_append(msg, "{sv}", "Name", "s", "Android Auto Wireless");
            sd_bus_message_append(msg, "{sv}", "Channel", "q", uint16_t(8));
            sd_bus_message_close_container(msg);
            const int r = sd_bus_call(bus, msg, 0, &err, nullptr);
            sd_bus_message_unref(msg);
            registered = r >= 0 || sd_bus_error_has_name(&err, "org.bluez.Error.AlreadyExists");
            if (registered) logLine("[aa] wireless: Bluetooth service registered");
            sd_bus_error_free(&err);
        }
        if (registered && kick_.exchange(false)) connectPairedDevices(bus);

        int r;
        while ((r = sd_bus_process(bus, nullptr)) > 0) {
        }
        if (r < 0) {
            logLine("[aa] wireless: D-Bus connection lost");
            break;
        }
        sd_bus_wait(bus, registered ? 1000000 : 5000000);
    }
    sd_bus_slot_unref(slot);
    sd_bus_flush_close_unref(bus);
}

} // namespace vetra
