#include "chat/ChatController.h"
#include "stickers/BigEmoji.h"

#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "chat/Markup.h"
#include "core/colors.h"
#include "chat/MessageModel.h"
#include "media/Waveform.h"

#include <bb/cascades/Application>
#include <bb/cascades/Window>
#include <bb/system/Clipboard>
#include <bb/utility/i18n/Formatting>
#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QSqlQuery>

using namespace bb::utility::i18n;

void ChatController::composing(const QString &text)
{
    if (text.isEmpty()) {
        setComposing(false);
        return;
    }
    if (!m_composing && text == m_draftText)
        return; // the draft put in the composer at the open: not typing
    if (!m_composing || !m_composeRepeat.isActive())
        setComposing(true);
    m_composePause.start();
}

void ChatController::composePaused()
{
    setComposing(false);
}

void ChatController::setComposing(bool on)
{
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["on"] = on;
    if (on) {
        if (m_engine && m_engine->connected())
            m_engine->request("chat.typing", args);
        m_composing = true;
        m_composeRepeat.start();
        return;
    }
    if (!m_composing)
        return;
    m_composing = false;
    m_composeRepeat.stop();
    m_composePause.stop();
    if (m_engine && m_engine->connected())
        m_engine->request("chat.typing", args);
}

// Not before the model's metadata: its openLimit says how far chat.open verifies (onMeta sends it then).
void ChatController::sendOpen()
{
    if (!m_messages || !m_messages->metaKnown())
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["limit"] = m_messages ? m_messages->openLimit() : 50; // the unread ones are verified too
    const QString id = m_engine->request("chat.open", args);
    if (m_messages)
        m_messages->expectOpen(id);
}

// The model left window mode and has no floor: chat.open sets it. Not connected: onConnected sends it.
void ChatController::onWantOpen()
{
    if (m_engine && m_engine->connected())
        sendOpen();
}

// An engine restart loses the presence subscription, and at a cold start the first chat.open failed with no_engine.
void ChatController::onConnected()
{
    m_viewedMentions.clear();
    if (m_engine && m_engine->connected()) {
        sendOpen();
        askGroupInfo();
        markRead();
        if (m_recentBots.isEmpty())
            askRecentBots(); // the page opened offline
    }
}

void ChatController::setTyping(const QString &text)
{
    if (text == m_typing)
        return;
    m_typing = text;
    emit statusChanged();
}

// ponytail: in a group only the last one typing shows; keep a set of names if it matters.
void ChatController::onTyping(const QString &chat, const QString &who, bool on, bool voice, int topic)
{
    // A topic's page shows only its own typing; a comment thread's none (the engine's typing event names forum topics only).
    if (chat != m_jid || topic != m_topic || !m_thread.isEmpty())
        return;
    if (!on) {
        m_idle.stop();
        setTyping(QString());
        return;
    }
    m_idle.start();
    if (m_group)
        setTyping(voice ? tr("%1 is recording audio…").arg(who) : tr("%1 is typing…").arg(who));
    else
        setTyping(voice ? tr("recording audio…") : tr("typing…"));
}

void ChatController::typingIdle()
{
    setTyping(QString());
}

void ChatController::onPresence(const QString &chat, bool online, qint64 lastSeen)
{
    if (chat != m_jid || m_group)
        return;
    QString text;
    if (online) {
        text = tr("online");
    } else if (lastSeen > 0) {
        const QLocale locale = m_region.locale();
        const QDateTime when = QDateTime::fromTime_t(lastSeen);
        const QString time = locale.toString(when.time(), timeFormat(locale, DateFormat::Short));
        const int age = when.date().daysTo(QDate::currentDate());
        if (age == 0)
            text = tr("last seen today at %1").arg(time);
        else if (age == 1)
            text = tr("last seen yesterday at %1").arg(time);
        else
            text = tr("last seen %1 at %2").arg(locale.toString(when.date(), QLocale::ShortFormat), time);
    }
    if (text != m_presence) {
        m_presence = text;
        emit statusChanged();
    }
}
