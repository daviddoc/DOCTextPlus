#pragma once

#include <QObject>
#include <QSettings>
#include <QVariant>

// Lo que la interfaz recuerda de una vez para otra: tamaños de los paneles, órdenes recientes… En QML, «prefs».
class Preferencias : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariant valor(const QString &clave, const QVariant &defecto) const
    {
        QVariant v = ajustes().value(QStringLiteral("interfaz/") + clave, defecto);
        v.convert(defecto.metaType()); // en Linux, los ajustes se leen como texto
        return v;
    }
    Q_INVOKABLE QString versionQt() const { return QString::fromLatin1(qVersion()); }
    Q_INVOKABLE void poner(const QString &clave, const QVariant &valor) { ajustes().setValue(QStringLiteral("interfaz/") + clave, valor); }

private:
    static QSettings ajustes() { return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")); }
};
