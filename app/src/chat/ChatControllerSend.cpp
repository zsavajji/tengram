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

// Recording needs the screen on: the idle lock minimises the app, which drops it. Checked: the page may outlive the window at exit.
static void keepAwake(bool on)
{
    bb::cascades::Application *app = bb::cascades::Application::instance();
    if (app && app->mainWindow())
        app->mainWindow()->setScreenIdleMode(on ? bb::cascades::ScreenIdleMode::KeepAwake
                                                : bb::cascades::ScreenIdleMode::Normal);
}

bool ChatController::send(const QString &text, const QVariantList &mentions, bool instant)
{
    if (!m_engine || !m_engine->connected())
        return false;
    // From a window far back our own message would be dropped (beyond the loaded rows): go to the newest first. An edit adds no row.
    if (m_messages && m_editId.isEmpty())
        m_messages->toLiveEnd();
    setComposing(false);
    QVariantMap args;
    args["chat"] = m_jid;
    args["text"] = text;
    if (!m_quoteId.isEmpty())
        args["quote"] = m_quoteId;
    if (m_editId.isEmpty())
        addTopic(args);
    else
        args["id"] = m_editId;
    if (!mentions.isEmpty())
        args["mentions"] = mentions;
    // The row is in the list before the request goes, so the page slides it in; after toLiveEnd (addLocal won't add into a window).
    // m_quoteId is read before cancelReply clears it. One emoji goes in as the sticker TDLib makes of it, never as text.
    QString local;
    if (instant && m_messages && m_editId.isEmpty())
        local = m_messages->addLocal(text, m_quoteId, bigEmoji(text) == 1);
    if (!local.isEmpty())
        args["local"] = local; // the engine writes it on our row: the local row is renamed to it exactly (MessageModel::takeLocal)
    const QString request = m_engine->request(m_editId.isEmpty() ? "msg.send" : "msg.edit", args);
    if (request.isEmpty() && !local.isEmpty())
        m_messages->dropLocal(local); // nothing was sent: no row will come for it
    if (!request.isEmpty())
        forcedReplySent();
    cancelReply();
    return true;
}

QString ChatController::startVoice()
{
    if (!m_engine || !m_engine->connected())
        return QString();
    QDir home(QDir::homePath());
    home.mkpath("voice");
    cancelVoice();
    m_voicePath = home.absoluteFilePath(
        QString("voice/rec-%1.wav").arg(QDateTime::currentMSecsSinceEpoch()));
    QVariantMap args;
    args["chat"] = m_jid;
    args["path"] = m_voicePath;
    addTopic(args);
    m_engine->request("voice.start", args);
    keepAwake(true);
    return m_voicePath;
}

void ChatController::sendVoice()
{
    if (m_voicePath.isEmpty() || !m_engine)
        return;
    if (m_messages)
        m_messages->toLiveEnd();
    QVariantMap args;
    args["chat"] = m_jid;
    args["path"] = m_voicePath;
    if (!m_quoteId.isEmpty())
        args["quote"] = m_quoteId;
    addTopic(args);
    m_engine->request("voice.send", args);
    m_voicePath.clear();
    keepAwake(false);
    forcedReplySent();
    cancelReply();
}

void ChatController::cancelVoice()
{
    if (m_voicePath.isEmpty())
        return;
    if (m_engine) {
        QVariantMap args;
        args["path"] = m_voicePath;
        m_engine->request("voice.cancel", args);
    }
    m_voicePath.clear();
    keepAwake(false);
}

QString ChatController::replyName() const
{
    return m_replyName;
}

QString ChatController::replyText() const
{
    return m_replyText;
}

void ChatController::reply(const QVariantMap &msg)
{
    m_quoteId = msg["id"].toString();
    if (msg["out"].toBool())
        m_replyName = tr("You");
    else if (!msg["sender"].toString().isEmpty())
        m_replyName = msg["sender"].toString();
    else
        m_replyName = m_name;
    m_replyText = msg["text"].toString();
    if (m_replyText.isEmpty()) // a photo or file with no caption has its summary (MediaData)
        m_replyText = msg.value("summary", msg["label"]).toString();
    // A voice note is no MediaData media: it has the words a card's quote of one has (Pins::summary).
    if (m_replyText.isEmpty() && msg["voice"].toBool())
        m_replyText = QCoreApplication::translate("Pins", "Voice message");
    emit replyChanged();
}

QString ChatController::edit(const QVariantMap &msg)
{
    m_quoteId.clear();
    m_editId = msg["id"].toString();
    m_replyName = tr("You");
    m_replyText = msg["text"].toString();
    emit replyChanged();
    return Markup::source(msg["text"].toString(), msg["ent"].toList());
}

void ChatController::cancelReply()
{
    if (m_quoteId.isEmpty() && m_editId.isEmpty())
        return;
    m_quoteId.clear();
    m_editId.clear();
    m_replyName.clear();
    m_replyText.clear();
    emit replyChanged();
}

void ChatController::saveDraft(const QString &text)
{
    if (!m_engine || !m_messages || editing())
        return;
    const QString t = text.trimmed().isEmpty() ? QString() : text;
    const QString quote = t.isEmpty() ? QString() : m_quoteId;
    if (t == m_draftText && quote == m_draftQuote)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["text"] = t;
    if (!quote.isEmpty())
        args["quote"] = quote;
    if (m_engine->requestQuiet("draft.set", args).isEmpty())
        return;
    m_draftText = t;
    m_draftQuote = quote;
}

void ChatController::deleteForMe(const QString &id)
{
    if (!m_messages)
        return;
    m_pending << id;
    m_messages->hide(QStringList(id));
    if (id == m_quoteId)
        cancelReply();
}

void ChatController::undoDelete()
{
    if (m_pending.isEmpty() || !m_messages)
        return;
    m_messages->unhide(m_pending);
    m_pending.clear();
}

// A committed id stays hidden for the page's life, so the card doesn't flash back before the engine's msgs event removes it.
// ponytail: with the engine down the request fails and the card stays hidden until the page is reopened (engine.failure shows it).
void ChatController::commitDelete()
{
    if (m_pending.isEmpty())
        return;
    if (m_engine) {
        QVariantList ids;
        foreach (const QString &id, m_pending)
            ids << id;
        QVariantMap args;
        args["chat"] = m_jid;
        args["ids"] = ids;
        args["everyone"] = false;
        m_engine->request("msg.delete", args);
    }
    m_pending.clear();
}

bool ChatController::deleteForEveryone(const QString &id)
{
    if (!m_engine || !m_engine->connected())
        return false;
    QVariantMap args;
    args["chat"] = m_jid;
    args["ids"] = QVariantList() << id;
    args["everyone"] = true;
    m_engine->request("msg.delete", args);
    return true;
}
