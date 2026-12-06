// BlueZ over D-Bus: adapter power/visibility, paired phones, and the pairing agent whose
// confirmation dialog is shown by QML (PairingDialog.qml).
#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class Bluetooth;

// org.bluez.Agent1, exported at /vetra/agent. Every request waits for the user in the UI.
class BluezAgent : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
public:
    explicit BluezAgent(Bluetooth *bt);
    void answer(bool accept);   // reply to the pending request

public slots:
    void Release();
    void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    void RequestAuthorization(const QDBusObjectPath &device);
    void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    QString RequestPinCode(const QDBusObjectPath &device);
    uint RequestPasskey(const QDBusObjectPath &device);
    void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    void DisplayPinCode(const QDBusObjectPath &device, const QString &pincode);
    void Cancel();

private:
    void hold(const QDBusObjectPath &device, const QString &code);
    Bluetooth *m_bt;
    QDBusMessage m_pending;
    QString m_pendingDevice;
};

class Bluetooth : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool powered READ powered WRITE setPowered NOTIFY changed)
    Q_PROPERTY(bool discoverable READ discoverable WRITE setDiscoverable NOTIFY changed)
    Q_PROPERTY(QString alias READ alias NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(int connectedCount READ connectedCount NOTIFY changed)
public:
    explicit Bluetooth(QObject *parent = nullptr);

    bool available() const { return !m_adapter.isEmpty(); }
    bool powered() const { return m_powered; }
    bool discoverable() const { return m_discoverable; }
    QString alias() const { return m_alias; }
    QVariantList devices() const { return m_devices; }
    int connectedCount() const;

    void setPowered(bool on);
    void setDiscoverable(bool on);

    Q_INVOKABLE void connectDevice(const QString &path);
    Q_INVOKABLE void disconnectDevice(const QString &path);
    Q_INVOKABLE void forgetDevice(const QString &path);
    Q_INVOKABLE void answerPairing(bool accept);

    QString deviceName(const QString &path) const;
    void trust(const QString &path);

signals:
    void changed();
    // QML shows the dialog; code is empty for "just works" requests.
    void pairingRequested(const QString &device, const QString &code);
    void pairingCancelled();

private slots:
    void scheduleRefresh();

private:
    void refresh();
    void setAdapterProperty(const QString &name, const QVariant &value);
    BluezAgent *m_agent;
    QString m_adapter;   // /org/bluez/hci0
    bool m_powered = false;
    bool m_discoverable = false;
    QString m_alias;
    QVariantList m_devices;   // [{path, name, address, paired, connected, icon}]
    QTimer m_refresh;
    QTimer m_discoverableOff;
};
