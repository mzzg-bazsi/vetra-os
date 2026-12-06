// Persistent settings exposed to QML as a property map (`Settings.audioVolume` etc.).
#pragma once

#include <QQmlPropertyMap>
#include <QSettings>

class Settings : public QQmlPropertyMap {
    Q_OBJECT
public:
    explicit Settings(QObject *parent = nullptr);

    // Change a value from C++ (QML writes go through updateValue).
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    // The subset sent to phone engines (protocol SETTINGS frame).
    QVariantMap engineSettings(const QString &engine) const;

signals:
    void changed(const QString &key, const QVariant &value);

protected:
    QVariant updateValue(const QString &key, const QVariant &input) override;

private:
    QSettings m_store;
};
