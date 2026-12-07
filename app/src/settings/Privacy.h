#ifndef PRIVACY_H
#define PRIVACY_H

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <bb/system/LocaleHandler>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// Settings > Privacy and security requests. Made by QML in each page's attachedObjects so no engine connection outlives the
// page; a page uses the part it needs (info, blocked, websites).
class Privacy : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // The last privacy.get result: {rules, exceptions, password, autoDelete, blocked, ttlDays, topChats, imported}; a field
    // whose call failed is absent. A password.* reply replaces its password. Writable so the password page can start from
    // the settings page's.
    Q_PROPERTY(QVariantMap info READ info WRITE setInfo NOTIFY infoChanged)
    // Rows {jid, kind, name, initials, color, photo}; a model so a late photo replaces its row alone.
    Q_PROPERTY(bb::cascades::DataModel *blocked READ blocked CONSTANT)
    // Can exceed the model's rows; true once the first page has come.
    Q_PROPERTY(int blockedTotal READ blockedTotal NOTIFY blockedChanged)
    Q_PROPERTY(bool blockedLoaded READ blockedLoaded NOTIFY blockedChanged)
    // Rows {id, domain, bot, device, place}.
    Q_PROPERTY(QVariantList websites READ websites NOTIFY websitesChanged)
    Q_PROPERTY(bool websitesLoaded READ websitesLoaded NOTIFY websitesChanged)
public:
    explicit Privacy(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QVariantMap info() const { return m_info; }
    void setInfo(const QVariantMap &info);
    bb::cascades::DataModel *blocked() const { return m_blocked; }
    int blockedTotal() const { return m_blockedTotal; }
    bool blockedLoaded() const { return m_blockedLoaded; }
    QVariantList websites() const { return m_websites; }
    bool websitesLoaded() const { return m_websitesLoaded; }

    // Nothing without an engine. A change asks again when done, a failed one too, so the page goes back to what Telegram
    // has.
    Q_INVOKABLE void ask();
    Q_INVOKABLE void askBlocked();
    Q_INVOKABLE void askWebsites();
    // key is a key of info.rules; value everybody, contacts or nobody.
    Q_INVOKABLE void setRule(const QString &key, const QString &value);
    Q_INVOKABLE void setAutoDelete(int secs);
    Q_INVOKABLE void setTtl(int days);
    Q_INVOKABLE void setTopChats(bool on);
    Q_INVOKABLE void clearPayments();
    Q_INVOKABLE void clearImported();
    // The reply is the new info.password. old is "" when none is set.
    Q_INVOKABLE void setPassword(const QString &old, const QString &password, const QString &hint, const QString &email);
    Q_INVOKABLE void setEmail(const QString &password, const QString &email);
    Q_INVOKABLE void sendCode(const QString &code);
    Q_INVOKABLE void resendCode();
    Q_INVOKABLE void passwordOff(const QString &old);
    Q_INVOKABLE void unblock(const QString &jid, const QString &kind);
    // Not disconnect(): that is QObject's.
    Q_INVOKABLE void disconnectSite(const QString &id);
    Q_INVOKABLE void disconnectAll();

signals:
    void infoChanged();
    void blockedChanged();
    void websitesChanged();
    // done: a change's reply is in (an ask is not a change); failed: the engine's failure is the reason. An ask that finds
    // no engine is not reported: it is asked again on connecting.
    void done(const QString &cmd);
    void failed(const QString &cmd);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();
    void onPhoto(const QString &jid, const QString &path);

private:
    QString send(const QString &cmd, const QVariantMap &args = QVariantMap());
    void askBlockedFrom(int offset);
    QVariantMap blockedRow(const QVariantMap &person) const;
    QVariantMap websiteRow(const QVariantMap &site) const;

    QPointer<EngineLink> m_engine;
    QVariantMap m_info;
    bb::cascades::ArrayDataModel *m_blocked;
    int m_blockedTotal;
    bool m_blockedLoaded;
    int m_blockedOffset;
    QVariantList m_websites;
    bool m_websitesLoaded;
    bool m_wantInfo;
    bool m_wantBlocked;
    bool m_wantWebsites;
    QString m_infoId;
    QString m_blockedId;
    QString m_websitesId;
    QHash<QString, QString> m_sent;
    bb::system::LocaleHandler m_region;
};

#endif
