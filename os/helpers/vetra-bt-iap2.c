// vetra-bt-iap2: tiny BlueZ (D-Bus) client for the CarPlay engine.
//
//   vetra-bt-iap2 address        print the adapter's Bluetooth address
//   vetra-bt-iap2 list           print paired devices: MAC<TAB>connected(0/1)<TAB>name
//   vetra-bt-iap2 connect <MAC>  open the phone's iAP2 RFCOMM service, print "CONNECTED <MAC>" on
//                                stderr, then relay the link over stdin/stdout until either side closes
//
// The JVM has no Bluetooth sockets; this keeps that part in ~250 lines of C. BlueZ looks up the
// RFCOMM channel by UUID (SDP) and hands us the connected socket through Profile1.NewConnection.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>
#include <time.h>
#include <unistd.h>

#define IAP2_IPHONE_UUID "00000000-deca-fade-deca-deafdecacafe"
#define PROFILE_PATH "/hu/vetra/iap2"
#define ADAPTER "/org/bluez/hci0"

static int g_fd = -1;
static char g_error[256];

static int fail(const char *what, int r) {
    fprintf(stderr, "ERROR %s: %s\n", what, strerror(-r));
    return 1;
}

static int get_string_prop(sd_bus *bus, const char *path, const char *iface, const char *prop, char **out) {
    sd_bus_error err = SD_BUS_ERROR_NULL;
    int r = sd_bus_get_property_string(bus, "org.bluez", path, iface, prop, &err, out);
    sd_bus_error_free(&err);
    return r;
}

static int cmd_address(sd_bus *bus) {
    char *addr = NULL;
    int r = get_string_prop(bus, ADAPTER, "org.bluez.Adapter1", "Address", &addr);
    if (r < 0) return fail("adapter address", r);
    printf("%s\n", addr);
    free(addr);
    return 0;
}

// Walks GetManagedObjects and prints every paired org.bluez.Device1.
static int cmd_list(sd_bus *bus) {
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message *reply = NULL;
    int r = sd_bus_call_method(bus, "org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                               "GetManagedObjects", &err, &reply, "");
    if (r < 0) {
        sd_bus_error_free(&err);
        return fail("GetManagedObjects", r);
    }
    r = sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}");
    while (r >= 0 && sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}") > 0) {
        const char *path;
        sd_bus_message_read(reply, "o", &path);
        sd_bus_message_enter_container(reply, 'a', "{sa{sv}}");
        while (sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
            const char *iface;
            sd_bus_message_read(reply, "s", &iface);
            int is_device = strcmp(iface, "org.bluez.Device1") == 0;
            char address[18] = "", name[128] = "";
            int paired = 0, connected = 0;
            sd_bus_message_enter_container(reply, 'a', "{sv}");
            while (sd_bus_message_enter_container(reply, 'e', "sv") > 0) {
                const char *key, *contents;
                sd_bus_message_read(reply, "s", &key);
                sd_bus_message_peek_type(reply, NULL, &contents);
                sd_bus_message_enter_container(reply, 'v', contents);
                if (is_device && strcmp(contents, "s") == 0 &&
                    (strcmp(key, "Address") == 0 || strcmp(key, "Alias") == 0)) {
                    const char *v;
                    sd_bus_message_read(reply, "s", &v);
                    snprintf(key[0] == 'A' && key[1] == 'd' ? address : name,
                             key[0] == 'A' && key[1] == 'd' ? sizeof address : sizeof name, "%s", v);
                } else if (is_device && strcmp(contents, "b") == 0 &&
                           (strcmp(key, "Paired") == 0 || strcmp(key, "Connected") == 0)) {
                    int v;
                    sd_bus_message_read(reply, "b", &v);
                    if (key[0] == 'P') paired = v; else connected = v;
                } else {
                    sd_bus_message_skip(reply, contents);
                }
                sd_bus_message_exit_container(reply);   // v
                sd_bus_message_exit_container(reply);   // e
            }
            sd_bus_message_exit_container(reply);       // a{sv}
            sd_bus_message_exit_container(reply);       // e
            if (is_device && paired && address[0]) {
                for (char *c = name; *c; ++c) if (*c == '\t' || *c == '\n') *c = ' ';
                printf("%s\t%d\t%s\n", address, connected, name);
            }
        }
        sd_bus_message_exit_container(reply);           // a{sa{sv}}
        sd_bus_message_exit_container(reply);           // e
    }
    sd_bus_message_unref(reply);
    return 0;
}

// Profile1 methods ------------------------------------------------------------------

static int on_new_connection(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)userdata; (void)ret_error;
    const char *device;
    int fd;
    int r = sd_bus_message_read(m, "oh", &device, &fd);
    if (r < 0) return r;
    g_fd = fcntl(fd, F_DUPFD_CLOEXEC, 3);   // the message owns fd; keep our own copy
    return sd_bus_reply_method_return(m, "");
}

static int on_release(sd_bus_message *m, void *u, sd_bus_error *e) { (void)u; (void)e; return sd_bus_reply_method_return(m, ""); }
static int on_request_disconnection(sd_bus_message *m, void *u, sd_bus_error *e) {
    (void)u; (void)e;
    if (g_fd >= 0) shutdown(g_fd, SHUT_RDWR);
    return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable profile_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Release", "", "", on_release, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("NewConnection", "oha{sv}", "", on_new_connection, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestDisconnection", "o", "", on_request_disconnection, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

static int on_connect_reply(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)userdata; (void)ret_error;
    const sd_bus_error *e = sd_bus_message_get_error(m);
    if (e) snprintf(g_error, sizeof g_error, "%s: %s", e->name, e->message ? e->message : "");
    return 1;
}

static void relay(int link) {
    char buf[16384];
    struct pollfd fds[2] = {{.fd = STDIN_FILENO, .events = POLLIN}, {.fd = link, .events = POLLIN}};
    for (;;) {
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR) continue;
            return;
        }
        for (int i = 0; i < 2; ++i) {
            if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            ssize_t n = read(fds[i].fd, buf, sizeof buf);
            if (n <= 0) return;
            int out = i == 0 ? link : STDOUT_FILENO;
            for (ssize_t off = 0; off < n;) {
                ssize_t w = write(out, buf + off, (size_t)(n - off));
                if (w < 0) {
                    if (errno == EINTR) continue;
                    return;
                }
                off += w;
            }
        }
    }
}

static int cmd_connect(sd_bus *bus, const char *mac) {
    char path[64];
    if (strlen(mac) != 17) { fprintf(stderr, "ERROR bad address\n"); return 2; }
    snprintf(path, sizeof path, ADAPTER "/dev_%s", mac);
    for (char *c = path; *c; ++c) if (*c == ':') *c = '_';

    sd_bus_slot *slot = NULL;
    int r = sd_bus_add_object_vtable(bus, &slot, PROFILE_PATH, "org.bluez.Profile1", profile_vtable, NULL);
    if (r < 0) return fail("export profile", r);

    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message *msg = NULL;
    sd_bus_message_new_method_call(bus, &msg, "org.bluez", "/org/bluez", "org.bluez.ProfileManager1", "RegisterProfile");
    sd_bus_message_append(msg, "os", PROFILE_PATH, IAP2_IPHONE_UUID);
    sd_bus_message_open_container(msg, 'a', "{sv}");
    sd_bus_message_append(msg, "{sv}", "Role", "s", "client");
    sd_bus_message_append(msg, "{sv}", "Name", "s", "Vetra iAP2");
    sd_bus_message_close_container(msg);
    r = sd_bus_call(bus, msg, 0, &err, NULL);
    sd_bus_message_unref(msg);
    if (r < 0) {
        fprintf(stderr, "ERROR RegisterProfile: %s\n", err.message ? err.message : strerror(-r));
        sd_bus_error_free(&err);
        return 1;
    }

    r = sd_bus_call_method_async(bus, NULL, "org.bluez", path, "org.bluez.Device1", "ConnectProfile",
                                 on_connect_reply, NULL, "s", IAP2_IPHONE_UUID);
    if (r < 0) return fail("ConnectProfile", r);

    const time_t deadline = time(NULL) + 25;
    while (g_fd < 0 && !g_error[0] && time(NULL) < deadline) {
        r = sd_bus_process(bus, NULL);
        if (r < 0) return fail("bus", r);
        if (r == 0) sd_bus_wait(bus, 1000000);
    }
    if (g_fd < 0) {
        fprintf(stderr, "ERROR %s\n", g_error[0] ? g_error : "timeout");
        return 1;
    }
    fprintf(stderr, "CONNECTED %s\n", mac);
    relay(g_fd);
    close(g_fd);
    return 0;
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    if (argc < 2) {
        fprintf(stderr, "usage: %s address | list | connect <MAC>\n", argv[0]);
        return 2;
    }
    sd_bus *bus = NULL;
    int r = sd_bus_open_system(&bus);
    if (r < 0) return fail("system bus", r);
    if (strcmp(argv[1], "address") == 0) r = cmd_address(bus);
    else if (strcmp(argv[1], "list") == 0) r = cmd_list(bus);
    else if (strcmp(argv[1], "connect") == 0 && argc == 3) r = cmd_connect(bus, argv[2]);
    else r = 2;
    sd_bus_flush_close_unref(bus);
    return r;
}
