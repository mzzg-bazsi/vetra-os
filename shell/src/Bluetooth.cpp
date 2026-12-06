#include "Bluetooth.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcBt, "vetra.bluetooth")

using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, InterfaceMap>;
Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ManagedObjects)

namespace {
constexpr auto kBluez = "org.bluez";
constexpr auto kAgentPath = "/vetra/agent";
QDBusConnection bus() { return QDBusConnection::systemBus(); }

QDBusMessage call(const QString &path, const QString &iface, const QString &method, const QVariantList &args = {}) {
    QDBusMessage m = QDBusMessage::createMethodCall(kBluez, path, iface, method);
    m.setArguments(args);
    return m;
}

void fire(const QDBusMessage &m, const char *what) {
    auto *w = new QDBusPendingCallWatcher(bus().asyncCall(m, 30000));
    QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [w, what] {
        if (w->isError()) qCWarning(lcBt) << what << w->error().message();
        w->deleteLater();
    });
}
} // namespace

// ------------------------------------------------------------------ agent

BluezAgent::BluezAgent(Bluetooth *bt) : QObject(bt), m_bt(bt) {}

void BluezAgent::hold(const QDBusObjectPath &device, const QString &code) {
    if (m_pending.type() != QDBusMessage::InvalidMessage) {   // only one dialog at a time
        bus().send(m_pending.createErrorReply("org.bluez.Error.Canceled", "superseded"));
    }
    setDelayedReply(true);
    m_pending = message();
    m_pendingDevice = device.path();
    emit m_bt->pairingRequested(m_bt->deviceName(device.path()), code);
}

void BluezAgent::answer(bool accept) {
    if (m_pending.type() == QDBusMessage::InvalidMessage) return;
    if (accept) {
        bus().send(m_pending.createReply());
        m_bt->trust(m_pendingDevice);   // reconnect later without asking again
    } else {
        bus().send(m_pending.createErrorReply("org.bluez.Error.Rejected", "rejected by user"));
    }
    m_pending = QDBusMessage();
}

void BluezAgent::Release() {}
void BluezAgent::RequestConfirmation(const QDBusObjectPath &d, uint passkey) {
    hold(d, QStringLiteral("%1").arg(passkey, 6, 10, QChar('0')));
}
void BluezAgent::RequestAuthorization(const QDBusObjectPath &d) { hold(d, QString()); }
void BluezAgent::AuthorizeService(const QDBusObjectPath &, const QString &) {
    // Services of an already paired (and therefore user-approved) phone: allow.
}
QString BluezAgent::RequestPinCode(const QDBusObjectPath &) {
    sendErrorReply("org.bluez.Error.Rejected", "PIN pairing not supported");
    return {};
}
uint BluezAgent::RequestPasskey(const QDBusObjectPath &) {
    sendErrorReply("org.bluez.Error.Rejected", "passkey entry not supported");
    return 0;
}
void BluezAgent::DisplayPasskey(const QDBusObjectPath &, uint, ushort) {}
void BluezAgent::DisplayPinCode(const QDBusObjectPath &, const QString &) {}
void BluezAgent::Cancel() {
    m_pending = QDBusMessage();
    emit m_bt->pairingCancelled();
}

// ------------------------------------------------------------------ adapter + devices

Bluetooth::Bluetooth(QObject *parent) : QObject(parent), m_agent(new BluezAgent(this)) {
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ManagedObjects>();

    m_refresh.setSingleShot(true);
    m_refresh.setInterval(150);
    connect(&m_refresh, &QTimer::timeout, this, &Bluetooth::refresh);
    m_discoverableOff.setSingleShot(true);
    m_discoverableOff.setInterval(3 * 60 * 1000);
    connect(&m_discoverableOff, &QTimer::timeout, this, [this] { setDiscoverable(false); });

    if (!bus().registerObject(kAgentPath, m_agent, QDBusConnection::ExportAllSlots))
        qCWarning(lcBt) << "cannot export agent";
    fire(call("/org/bluez", "org.bluez.AgentManager1", "RegisterAgent",
              {QVariant::fromValue(QDBusObjectPath(kAgentPath)), "DisplayYesNo"}), "RegisterAgent");
    fire(call("/org/bluez", "org.bluez.AgentManager1", "RequestDefaultAgent",
              {QVariant::fromValue(QDBusObjectPath(kAgentPath))}), "RequestDefaultAgent");

    bus().connect(kBluez, QString(), "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(scheduleRefresh()));
    bus().connect(kBluez, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(scheduleRefresh()));
    bus().connect(kBluez, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", this, SLOT(scheduleRefresh()));
    refresh();
}

void Bluetooth::scheduleRefresh() { m_refresh.start(); }

void Bluetooth::refresh() {
    auto *w = new QDBusPendingCallWatcher(
        bus().asyncCall(call("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        QDBusPendingReply<ManagedObjects> reply = *w;
        if (reply.isError()) {
            qCWarning(lcBt) << "BlueZ unavailable:" << reply.error().message();
            return;
        }
        m_adapter.clear();
        m_devices.clear();
        const ManagedObjects objects = reply.value();
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            if (it->contains("org.bluez.Adapter1") && m_adapter.isEmpty()) {
                const QVariantMap a = it->value("org.bluez.Adapter1");
                m_adapter = it.key().path();
                m_powered = a.value("Powered").toBool();
                m_discoverable = a.value("Discoverable").toBool();
                m_alias = a.value("Alias").toString();
            }
            if (it->contains("org.bluez.Device1")) {
                const QVariantMap d = it->value("org.bluez.Device1");
                if (!d.value("Paired").toBool() && !d.value("Connected").toBool()) continue;   // scan noise
                m_devices << QVariantMap{{"path", it.key().path()},
                                         {"name", d.value("Alias", d.value("Address")).toString()},
                                         {"address", d.value("Address").toString()},
                                         {"paired", d.value("Paired").toBool()},
                                         {"connected", d.value("Connected").toBool()},
                                         {"icon", d.value("Icon").toString()}};
            }
        }
        emit changed();
    });
}

int Bluetooth::connectedCount() const {
    int n = 0;
    for (const QVariant &d : m_devices) n += d.toMap().value("connected").toBool();
    return n;
}

void Bluetooth::setAdapterProperty(const QString &name, const QVariant &value) {
    if (m_adapter.isEmpty()) return;
    fire(call(m_adapter, "org.freedesktop.DBus.Properties", "Set",
              {"org.bluez.Adapter1", name, QVariant::fromValue(QDBusVariant(value))}), "adapter Set");
}

void Bluetooth::setPowered(bool on) { setAdapterProperty("Powered", on); }

void Bluetooth::setDiscoverable(bool on) {
    if (on) {
        setAdapterProperty("DiscoverableTimeout", 0u);   // our own timer turns it off
        setAdapterProperty("Pairable", true);
        m_discoverableOff.start();
    } else {
        m_discoverableOff.stop();
    }
    setAdapterProperty("Discoverable", on);
}

void Bluetooth::connectDevice(const QString &path) { fire(call(path, "org.bluez.Device1", "Connect"), "Connect"); }
void Bluetooth::disconnectDevice(const QString &path) { fire(call(path, "org.bluez.Device1", "Disconnect"), "Disconnect"); }
void Bluetooth::forgetDevice(const QString &path) {
    if (m_adapter.isEmpty()) return;
    fire(call(m_adapter, "org.bluez.Adapter1", "RemoveDevice", {QVariant::fromValue(QDBusObjectPath(path))}), "RemoveDevice");
}
void Bluetooth::answerPairing(bool accept) { m_agent->answer(accept); }

QString Bluetooth::deviceName(const QString &path) const {
    for (const QVariant &v : m_devices) {
        const QVariantMap d = v.toMap();
        if (d.value("path") == path) return d.value("name").toString();
    }
    QDBusInterface dev(kBluez, path, "org.bluez.Device1", bus());
    const QString alias = dev.property("Alias").toString();
    return alias.isEmpty() ? QStringLiteral("Ismeretlen eszköz") : alias;
}

void Bluetooth::trust(const QString &path) {
    fire(call(path, "org.freedesktop.DBus.Properties", "Set",
              {"org.bluez.Device1", "Trusted", QVariant::fromValue(QDBusVariant(true))}), "Trusted");
}
