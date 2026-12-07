#ifndef STORAGE_H
#define STORAGE_H

#include <bb/system/LocaleHandler>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

class EngineLink;

// Settings > Data and storage requests: storage.get, network.get, storage.clear, network.reset. Made by DataSettingsPage in
// its attachedObjects, so no engine connection outlives the page.
class Storage : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // {files, count, db, logs} in bytes.
    Q_PROPERTY(QVariantMap storage READ storage NOTIFY storageChanged)
    // {since, mobile: {sent, received}, wifi: {...}, other: {...}}.
    Q_PROPERTY(QVariantMap network READ network NOTIFY networkChanged)
    // The size the last storage.clear freed, as text, for the toast after done("storage.clear").
    Q_PROPERTY(QString freed READ freed)
public:
    explicit Storage(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QVariantMap storage() const { return m_storage; }
    QVariantMap network() const { return m_network; }
    QString freed() const { return m_freed; }

    Q_INVOKABLE void ask();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void reset();
    // Bytes as "0 KB", "812 KB", "12.3 MB" or "3.45 GB".
    Q_INVOKABLE QString bytesText(double bytes) const;
    Q_INVOKABLE QString dateText(double secs) const;
    // Size and clearing of data/cache/ on a worker: thousands of files are slow.
    Q_INVOKABLE void measureCache(); // then cacheMeasured
    Q_INVOKABLE void clearCache(); // then cacheCleared

signals:
    void storageChanged();
    void networkChanged();
    // done: a change's reply is in; failed: the engine's failure is the reason. An ask that finds no engine is not
    // reported.
    void done(const QString &cmd);
    void failed(const QString &cmd);
    void cacheMeasured(const QString &size);
    void cacheCleared(const QString &freed);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();
    void onMeasured();
    void onCleared();

private:
    QString send(const QString &cmd);

    QPointer<EngineLink> m_engine;
    QVariantMap m_storage;
    QVariantMap m_network;
    QString m_freed;
    bool m_want;
    QString m_storageId;
    QString m_networkId;
    QHash<QString, QString> m_sent;
    bb::system::LocaleHandler m_region;
};

#endif
