#ifndef QRIMAGE_H
#define QRIMAGE_H

#include <QObject>
#include <QString>
#include <QVariant>

class QrImage : public QObject
{
    Q_OBJECT
public:
    explicit QrImage(QObject *parent = 0);

    // Black on white, 4-module quiet zone, whole pixels per module, as large as fits in size px. Empty when text is empty
    // or doesn't fit.
    Q_INVOKABLE QVariant image(const QString &text, int size);
};

#endif
