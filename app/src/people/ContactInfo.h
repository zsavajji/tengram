#ifndef CONTACTINFO_H
#define CONTACTINFO_H

#include <bb/system/InvokeManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

class EngineLink;

// Made by QML in the page's attachedObjects so no engine connection outlives the page.
class ContactInfo : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // The channel page asks channel.info through the same object.
    Q_PROPERTY(QString command READ command WRITE setCommand)
    // {phone, about, groups}, each group with initials and color added.
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
public:
    explicit ContactInfo(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QString command() const { return m_command; }
    void setCommand(const QString &command) { m_command = command; }
    QVariantMap info() const;

    // The jid of a chat list row.
    Q_INVOKABLE void ask(const QString &jid);
    // info.blocked follows once done.
    Q_INVOKABLE void block(bool on);
    // Writes the chat as a text file into Downloads; exported() says where.
    Q_INVOKABLE void exportChat();
    Q_INVOKABLE void saveNumber(const QString &phone);
    // secret.start; secretStarted() gives its jid. byChat: the jid is a chat with the person (a secret chat's page), not a
    // user id.
    Q_INVOKABLE void startSecret(bool byChat);

signals:
    void infoChanged();
    void exported(const QString &path);
    // In chats.db, pending until the other side comes online.
    void secretStarted(const QString &jid);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onConnected();

private:
    QPointer<EngineLink> m_engine;
    QVariantMap m_info;
    QString m_command;
    QString m_jid;
    QString m_id;
    QString m_blockId;
    QString m_exportId;
    QString m_secretId;
    bb::system::InvokeManager m_invoker;
};

#endif
