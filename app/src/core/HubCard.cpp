#include "core/HubCard.h"

#include <bb/system/InvokeManager>
#include <bb/system/InvokeReplyError>
#include <bb/system/InvokeTargetReply>
#include <QDebug>

#include "core/EngineLink.h"

using namespace bb::system;

HubCard::HubCard(EngineLink *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
    connect(engine->invoker(), SIGNAL(invoked(const bb::system::InvokeRequest &)), this,
            SLOT(invoked(const bb::system::InvokeRequest &)));
    connect(engine->invoker(), SIGNAL(cardPooled(const bb::system::CardDoneMessage &)), this,
            SLOT(cardPooled(const bb::system::CardDoneMessage &)));
}

// The chat itself is announced by OpenRequests.
void HubCard::invoked(const InvokeRequest &)
{
    m_engine->setHubCardShown(true);
}

void HubCard::cardPooled(const CardDoneMessage &)
{
    m_engine->setHubCardShown(false);
    emit pooled();
}

void HubCard::done()
{
    CardDoneMessage message;
    message.setReason("Done");
    m_engine->invoker()->sendCardDone(message);
}

// The chat's Hub item id (engine/hub.cpp, hub_item_id), which OpenRequests reads.
void HubCard::openApp(const QString &jid)
{
    QString id = jid;
    if (id.startsWith(QLatin1Char('-')))
        id[0] = QLatin1Char('n');
    toApp("com.zsavajji.tengram.CHAT", ("chat_" + id).toUtf8());
}

void HubCard::openLink(const QString &url)
{
    toApp("com.zsavajji.tengram.LINK", url.toUtf8());
}

void HubCard::toApp(const QString &action, const QByteArray &data)
{
    InvokeRequest request;
    request.setTarget("com.zsavajji.tengram");
    request.setAction(action);
    request.setMimeType("application/vnd.zsavajji.tengram.chat");
    request.setData(data);
    InvokeTargetReply *reply = m_engine->invoker()->invoke(request);
    if (!reply) {
        qWarning() << "hubcard: no reply from the system to" << action;
        return;
    }
    reply->setParent(this);
    connect(reply, SIGNAL(finished()), this, SLOT(appOpened()));
}

void HubCard::appOpened()
{
    InvokeTargetReply *reply = qobject_cast<InvokeTargetReply *>(sender());
    if (!reply)
        return;
    if (reply->error() == InvokeReplyError::None)
        done();
    else
        qWarning() << "hubcard: opening the app failed, error" << reply->error();
    reply->deleteLater();
}
