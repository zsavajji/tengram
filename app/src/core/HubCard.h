#ifndef HUBCARD_H
#define HUBCARD_H

#include <bb/system/CardDoneMessage>
#include <bb/system/InvokeRequest>
#include <QByteArray>
#include <QObject>
#include <QString>

class EngineLink;

// A chat opened from the Hub, as a card inside it: a second process of the UI (startupMode InvokeCard), which the system keeps
// (pooled) when the card closes and invokes again for the next tap. QML takes it as `hubCard`, in the card only (HubChat.qml).
class HubCard : public QObject
{
    Q_OBJECT
public:
    // EngineLink's manager, this process's one.
    HubCard(EngineLink *engine, QObject *parent = 0);

    // Closes the card; the Hub is under it.
    Q_INVOKABLE void done();
    // Opens the app on the chat, then closes the card.
    Q_INVOKABLE void openApp(const QString &jid);
    // Opens a Telegram link in the app, which asks it as its own (Invites::openLink), then closes the card.
    Q_INVOKABLE void openLink(const QString &url);

signals:
    // The card is off screen and kept for the next chat: the pane drops its pages.
    void pooled();

private slots:
    void invoked(const bb::system::InvokeRequest &request);
    void cardPooled(const bb::system::CardDoneMessage &message);
    void appOpened();

private:
    // A bound invoke of the app's target, with one of its private actions (bar-descriptor.xml).
    void toApp(const QString &action, const QByteArray &data);

    EngineLink *m_engine;
};

#endif
