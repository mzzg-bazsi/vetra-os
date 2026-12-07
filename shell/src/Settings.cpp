#include "Settings.h"

#include <QStandardPaths>

namespace {
// Every key with its default. Unknown keys from QML are rejected, so a typo fails loudly.
const QList<QPair<QString, QVariant>> kDefaults = {
    {"audioVolume", 60},
    {"audioMuted", false},
    {"audioOutput", QString()},      // PipeWire node.name; empty = automatic
    {"eq0", 0},                     // 8-band EQ gains in dB: 63 Hz .. 8 kHz
    {"eq1", 0},
    {"eq2", 0},
    {"eq3", 0},
    {"eq4", 0},
    {"eq5", 0},
    {"eq6", 0},
    {"eq7", 0},
    {"displayBrightness", 80},
    {"displaySleepMinutes", 0},      // 0 = never
    {"autoSwitch", true},            // show the phone as soon as it connects
    {"lastPhone", QString()},        // "carplay" / "androidauto": tile order and auto-resume
    {"carplayEnabled", true},
    {"carplayTheme", "dark"},        // dark / light / auto
    {"carplayRightHand", false},
    {"aaEnabled", true},
    {"aaWired", true},
    {"aaWireless", true},
    {"aaHotspot", false},            // Pi's own access point for wireless Android Auto
    {"aaNightMode", true},
    {"customSplash", false},
};
}

Settings::Settings(QObject *parent)
    : QQmlPropertyMap(this, parent),
      m_store(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/settings.ini",
              QSettings::IniFormat) {
    for (const auto &[key, def] : kDefaults) {
        QVariant v = m_store.value(key, def);
        // QSettings returns strings from INI; restore the default's type.
        v.convert(def.metaType());
        insert(key, v);
    }
}

void Settings::set(const QString &key, const QVariant &value) {
    if (!contains(key)) {
        qWarning("Settings: unknown key %s", qPrintable(key));
        return;
    }
    QVariant v = updateValue(key, value);
    insert(key, v);
}

QVariant Settings::updateValue(const QString &key, const QVariant &input) {
    if (!contains(key)) {
        qWarning("Settings: unknown key %s", qPrintable(key));
        return value(key);
    }
    QVariant v = input;
    v.convert(value(key).metaType());
    m_store.setValue(key, v);
    // Store before announcing: listeners read the map (QQmlPropertyMap would only store it after
    // this returns, so a mute toggle from QML applied the old state).
    insert(key, v);
    emit changed(key, v);
    return v;
}

QVariantMap Settings::engineSettings(const QString &engine) const {
    if (engine == QLatin1String("carplay")) {
        return {{"enabled", value("carplayEnabled")},
                {"theme", value("carplayTheme")},
                {"rightHand", value("carplayRightHand")}};
    }
    return {{"enabled", value("aaEnabled")},
            {"wired", value("aaWired")},
            {"wireless", value("aaWireless")},
            {"hotspot", value("aaHotspot")},
            {"nightMode", value("aaNightMode")}};
}
