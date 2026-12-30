#pragma once

#include <QObject>
#include <QStringList>

#include <memory>

class QFileSystemWatcher;

// Avisa cuando otro programa cambia un archivo o una carpeta. Vive en otro hilo:
// apuntarse a vigilar algo de una unidad de red desconectada también deja parado a quien lo pide.
class Vigia : public QObject
{
    Q_OBJECT
public:
    explicit Vigia(QObject *padre = nullptr);
    ~Vigia() override;

    void poner(const QString &archivo);
    void quitar(const QString &archivo);
    void carpetas(const QStringList &ahora); // estas y ninguna más
    void soltarCarpeta(const QString &carpeta); // y lo de dentro. Espera a que esté hecho: Windows no deja mover lo que se vigila

signals:
    void archivo(const QString &cual);
    void carpeta(const QString &cual);

private:
    QObject *m_alla; // en el otro hilo
    std::shared_ptr<QFileSystemWatcher *> m_vigia;
};
