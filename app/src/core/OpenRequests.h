#ifndef OPENREQUESTS_H
#define OPENREQUESTS_H

#include <bb/system/InvokeManager>
#include <bb/system/InvokeRequest>
#include <QObject>
#include <QString>
#include <QStringList>

// A Hub tap starts or resumes the UI with bb.action.OPEN or VIEW; the chat's item id rides in the URI or data. A chat's item
// opens the Hub card (HubChat.qml), a ringing call's the app. The card reaches the app with CHAT (a chat's item id in the data)
// and LINK (a Telegram link). main.qml holds the signals until the chat list is up.
class OpenRequests : public QObject
{
    Q_OBJECT
public:
    // EngineLink's manager: one per app.
    OpenRequests(bb::system::InvokeManager *manager, QObject *parent = 0);

signals:
    void openChat(const QString &jid);
    // One of the two is empty.
    void shared(const QString &path, const QString &text);
    void sharedFiles(const QStringList &paths);
    // A Telegram link tapped in the Hub card.
    void link(const QString &url);
    // A row of ours on a contact's page in the phone's Contacts: the number as it is saved, and "audio" or "video" to call, else "".
    void contact(const QString &phone, const QString &call);

private slots:
    void invoked(const bb::system::InvokeRequest &request);
};

#endif
