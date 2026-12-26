#ifndef INVITES_H
#define INVITES_H

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

namespace bb {
namespace system {
class InvokeManager;
}
}

class EngineLink;

// Telegram links in the app. The engine says what a link is (link.open): a person's page, a chat to open, a group or channel
// to join (asked first, main.qml's dialog), or not ours, which goes to the browser from here. One per app, made in main().
class Invites : public QObject
{
    Q_OBJECT
public:
    Invites(EngineLink *engine, QObject *parent = 0);
    // The Hub card's: a Telegram link is not asked here but handed to the app (handedOff), which opens it as its own.
    void setHandOff(bool on) { m_handOff = on; }

    // True when it's a Telegram link (t.me, telegram.me, telegram.dog, tg:), now being asked about (person, joined or offered follows,
    // or the browser opens it); false for anything else, which the caller opens as usual.
    Q_INVOKABLE bool openLink(const QString &url);
    // Whether url is a Telegram link (the host check openLink makes).
    Q_INVOKABLE bool isTelegramLink(const QString &url) const;
    // A link from a bot's answer: a Telegram one is asked here (openLink), any other goes to the browser.
    Q_INVOKABLE void openUrl(const QString &url);
    // Join group on an invite card: asks at once, by the name the card shows.
    Q_INVOKABLE void openCard(const QString &chat, const QString &id, const QString &name);
    Q_INVOKABLE void accept();
    // Who a number of the phone's Contacts is on Telegram (contact.lookup): numberFound follows, or the request's failure.
    Q_INVOKABLE void findNumber(const QString &phone);

signals:
    // kind: "group" or "channel"; count 0 when unknown.
    void offered(const QString &kind, const QString &name, int count);
    // A chat to open: msg is the message a link names, "" for none (and after a join).
    void joined(const QString &jid, const QString &msg);
    void person(const QString &jid, const QString &name);
    // A bot's start link (t.me/bot?start=x): its chat, its name, the parameter, and now when the link starts it at once.
    void botStart(const QString &jid, const QString &name, const QString &start, bool now);
    // A shared folder's link: {link, folder, name, missing, added}.
    void folderOffered(const QVariantMap &addlist);
    void numberFound(const QString &phone, const QString &jid, const QString &name);
    // A Telegram link tapped in the Hub card (setHandOff): HubChat.qml sends it to the app.
    void handedOff(const QString &url);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onOpened();

private:
    void openBrowser(const QString &url);

    QPointer<EngineLink> m_engine;
    QString m_asking; // the link.open request awaited
    QString m_url; // its link, for the browser when the engine says it's not ours
    QString m_finding; // the contact.lookup request awaited, and its number
    QString m_phone;
    QString m_accepting; // the invite.accept or group.join request awaited
    bb::system::InvokeManager *m_invoker; // made at the first browser open
    QString m_cmd; // what accept() sends: set when offered
    QVariantMap m_args;
    bool m_handOff;
};

#endif
