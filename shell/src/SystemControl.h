// Hardware and OS controls used by the settings screens: audio, display, Wi-Fi, power, info.
// Slow work (nmcli, wpctl, helper scripts) runs in QProcess so the UI thread never blocks.
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

class Settings;

class AudioControl : public QObject {
    Q_OBJECT
    // [{name, label, active}]: PipeWire output devices (the EQ filter excluded).
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY outputsChanged)
public:
    AudioControl(Settings *settings, QObject *parent = nullptr);
    QVariantList outputs() const { return m_outputs; }
    Q_INVOKABLE void applyAll();     // output, volume, mute and EQ from Settings
    Q_INVOKABLE void refreshOutputs();
    Q_INVOKABLE void setOutput(const QString &nodeName);
signals:
    void outputsChanged();
private:
    void applyVolume();
    void applyEq();
    void applyOutput();
    Settings *m_settings;
    QTimer m_eqDebounce;
    QVariantList m_outputs;
};

class DisplayControl : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasBacklight READ hasBacklight CONSTANT)
    Q_PROPERTY(bool asleep READ asleep NOTIFY asleepChanged)
public:
    DisplayControl(Settings *settings, QObject *parent = nullptr);
    bool hasBacklight() const { return !m_backlight.isEmpty(); }
    bool asleep() const { return m_asleep; }

    // Called for every touch; returns true when the touch only woke the screen (swallow it).
    bool userActivity();
    // Phone video keeps the screen on.
    Q_INVOKABLE void setKeepAwake(bool keep);

signals:
    void asleepChanged();

private:
    void applyBrightness();
    void setAsleep(bool asleep);
    void restartIdleTimer();
    Settings *m_settings;
    QString m_backlight;   // /sys/class/backlight/<dev>
    int m_max = 255;
    bool m_asleep = false;
    bool m_keepAwake = false;
    QTimer m_idle;
};

class WifiControl : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    Q_PROPERTY(QString current READ current NOTIFY networksChanged)
    Q_PROPERTY(int signal READ signal NOTIFY networksChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
public:
    explicit WifiControl(QObject *parent = nullptr);
    QVariantList networks() const { return m_networks; }
    QString current() const { return m_current; }
    int signal() const { return m_signal; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void scan();
    Q_INVOKABLE void connectTo(const QString &ssid, const QString &password);
    Q_INVOKABLE void forget(const QString &ssid);

signals:
    void networksChanged();
    void busyChanged();
    void result(bool ok, const QString &message);

private:
    void refresh(bool rescan);
    void setBusy(bool b);
    QVariantList m_networks;   // [{ssid, signal, secure, active, known}]
    QString m_current;
    int m_signal = 0;
    bool m_busy = false;
    QTimer m_poll;
};

class SystemControl : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
    Q_PROPERTY(bool mfiInstalled READ mfiInstalled NOTIFY infoChanged)
    Q_PROPERTY(QVariantList splashCandidates READ splashCandidates NOTIFY splashCandidatesChanged)
public:
    explicit SystemControl(QObject *parent = nullptr);
    QString version() const;
    QVariantMap info() const { return m_info; }
    bool mfiInstalled() const;
    QVariantList splashCandidates() const { return m_splash; }

    Q_INVOKABLE void refreshInfo();
    Q_INVOKABLE void reboot();
    Q_INVOKABLE void powerOff();
    Q_INVOKABLE void restartEngines();
    Q_INVOKABLE void exportLogs();
    Q_INVOKABLE void findSplashImages();                 // USB sticks and the boot partition
    Q_INVOKABLE void applySplash(const QString &path, int width, int height);
    Q_INVOKABLE void resetSplash();
    Q_INVOKABLE void setHotspot(bool on);

signals:
    void infoChanged();
    void splashCandidatesChanged();
    void helperFinished(const QString &action, bool ok, const QString &message);

private:
    void helper(const QString &action, const QStringList &args);
    QVariantMap m_info;
    QVariantList m_splash;
};
