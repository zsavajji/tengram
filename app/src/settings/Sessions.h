#ifndef SESSIONS_H
#define SESSIONS_H

#include <bb/system/LocaleHandler>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// The devices page's and the QR scan page's requests, made by QML in each page's attachedObjects.
class Sessions : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // Rows {id, current, unconfirmed, title, device, place}; this device first.
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY listChanged)
    Q_PROPERTY(int others READ others NOTIFY listChanged)
public:
    explicit Sessions(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QVariantList list() const { return m_list; }
    bool loaded() const { return m_loaded; }
    int others() const { return m_others; }

    Q_INVOKABLE void ask();
    // Terminating asks again when done.
    Q_INVOKABLE void terminate(const QString &id);
    Q_INVOKABLE void terminateOthers();
    // Signs in the device that shows the QR code (a tg://login?token= link); confirmed() when done.
    Q_INVOKABLE void confirmQr(const QString &link);

signals:
    void listChanged();
    void failed(const QString &cmd);
    void confirmed();

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();

private:
    void send(const QString &cmd, const QVariantMap &args);
    QVariantMap row(const QVariantMap &session) const;
    QString whenText(qint64 stamp) const;

    QPointer<EngineLink> m_engine;
    QVariantList m_list;
    bool m_loaded;
    int m_others;
    bool m_wanted;
    QHash<QString, QString> m_sent;
    bb::system::LocaleHandler m_region;
};

#endif
