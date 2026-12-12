#include "chat/ChatController.h"

#include "core/EngineLink.h"
#include "chat/MessageModel.h"
#include "media/PreviewMaker.h"
#include "stickers/BigEmoji.h"

#include <bb/cascades/ArrayDataModel>
#include <QTimer>

// Bots (docs/next/bots-plan.md): this chat's `bot` and `keyboard` events, inline buttons and their answers, Start, the reply
// keyboard's requests. Every request is quiet: a failure comes to botFailed for the page to word, never to engine.failure.

void ChatController::initBots()
{
    m_inline = new bb::cascades::ArrayDataModel(this);
    m_inlineSoon.setSingleShot(true);
    m_inlineSoon.setInterval(400);
    m_thumbSoon.setSingleShot(true);
    m_thumbSoon.setInterval(100);
    connect(&m_thumbSoon, SIGNAL(timeout()), this, SLOT(applyThumbs()));
    connect(&m_inlineSoon, SIGNAL(timeout()), this, SLOT(askInline()));
}

void ChatController::connectBots()
{
    connect(m_engine, SIGNAL(botEvent(QVariantMap)), this, SLOT(onBotEvent(QVariantMap)));
    connect(m_engine, SIGNAL(keyboardEvent(QVariantMap)), this, SLOT(onKeyboardEvent(QVariantMap)));
    connect(m_engine, SIGNAL(inlineThumb(QString, QString, QString)), this,
            SLOT(onInlineThumb(QString, QString, QString)));
    connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
            SLOT(onBotReplied(QString, QString, QVariant)));
    connect(m_engine, SIGNAL(failed(QString, QString, QString)), this, SLOT(onBotFailed(QString, QString, QString)));
    connect(m_messages, SIGNAL(emptyChanged()), this, SIGNAL(botChanged()));
    connect(PreviewMaker::instance(), SIGNAL(ready(QStringList)), this, SLOT(onInlinePictures(QStringList)));
    askRecentBots();
}

// Quiet and not in m_botAsks: a failure leaves the list as it was, no toast.
void ChatController::askRecentBots()
{
    if (m_engine && m_engine->connected())
        m_recentAsk = m_engine->requestQuiet("bot.recent", QVariantMap());
}

// Its id, kept so the reply or failure comes back here; "" when not connected, said at once as botFailed(cmd, "no_engine").
QString ChatController::botRequest(const QString &cmd, const QVariantMap &args)
{
    const QString id = m_engine ? m_engine->requestQuiet(cmd, args) : QString();
    if (id.isEmpty())
        emit botFailed(cmd, "no_engine");
    else
        m_botAsks.insert(id);
    return id;
}

void ChatController::onBotEvent(const QVariantMap &info)
{
    if (info.value("chat").toString() != m_jid)
        return;
    m_botInfo = info;
    m_botInfo.remove("chat");
    m_botInfo.remove("ev");
    emit botChanged();
    emit statusChanged(); // "bot" under the name
}

bool ChatController::startShown() const
{
    if (!m_botInfo.value("bot").toBool())
        return false;
    return m_botInfo.value("blocked").toBool() || m_startArmed
           || (m_botInfo.value("empty").toBool() && m_messages && m_messages->empty());
}

// A force reply puts its message in the reply bar (not over an edit or another reply); its placeholder is the hint. {id: ""}: none
// any more.
void ChatController::onKeyboardEvent(const QVariantMap &keyboard)
{
    if (keyboard.value("chat").toString() != m_jid)
        return;
    const QString id = keyboard.value("id").toString();
    QVariantMap next;
    if (!id.isEmpty()) {
        next = keyboard;
        next.remove("chat");
        next.remove("ev");
    }
    const bool force = next.value("force").toBool();
    if (force && id != m_forceId && m_editId.isEmpty() && m_quoteId.isEmpty()) {
        QVariantMap row = m_messages ? m_messages->rowOf(id) : QVariantMap();
        if (row.isEmpty())
            row["id"] = id; // not loaded: the bar names the chat
        reply(row);
    }
    m_forceId = force ? id : QString();
    m_keyboard = next;
    emit keyboardChanged();
}

QString ChatController::botHint() const
{
    return m_keyboard.value("placeholder").toString();
}

// The reply to a force reply went (send, sendVoice, sendInline; the page's files, stickers and locations): the engine is told the
// keyboard was used. Never from a reply keyboard's Button (a force reply has no rows), so the change may be at once.
void ChatController::forcedReplySent()
{
    if (m_forceId.isEmpty() || m_quoteId != m_forceId)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    args["id"] = m_forceId;
    m_forceId.clear();
    botRequest("bot.keyboard.done", args);
    if (m_keyboard.value("force").toBool()) {
        m_keyboard.clear();
        emit keyboardChanged();
    }
}

// A one-time keyboard was used. Its end waits for the next turn of the event loop: the press that used it may still be in its
// Button's onClicked, and the panel's rows (that Button too) are made again on keyboardChanged.
void ChatController::keyboardDone()
{
    const QString id = m_keyboard.value("id").toString();
    if (id.isEmpty() || !m_keyboard.value("once").toBool() || !m_doneId.isEmpty())
        return;
    m_doneId = id;
    QTimer::singleShot(0, this, SLOT(finishKeyboard()));
}

void ChatController::finishKeyboard()
{
    const QString id = m_doneId;
    m_doneId.clear();
    if (id.isEmpty())
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    args["id"] = id;
    botRequest("bot.keyboard.done", args);
    if (m_keyboard.value("id").toString() == id) {
        m_keyboard.clear();
        emit keyboardChanged();
    }
}

void ChatController::keyboardUsed()
{
    keyboardDone();
}

void ChatController::useKeyboardOn(const QString &request)
{
    const QString kb = m_keyboard.value("id").toString();
    if (!request.isEmpty() && !kb.isEmpty() && m_keyboard.value("once").toBool())
        m_keyUses.insert(request, kb);
}

QString ChatController::keyboardBot()
{
    if (m_botInfo.value("bot").toBool() || m_chatBot)
        return m_name;
    const QString bot = m_messages ? m_messages->rowOf(m_keyboard.value("id").toString()).value("bot").toString() : QString();
    return bot.isEmpty() ? QString() : '@' + bot;
}

QVariantMap ChatController::keyArgs(int row, int col, const QString &text) const
{
    QVariantMap args;
    args["chat"] = m_jid;
    args["row"] = row;
    args["col"] = col;
    args["text"] = text;
    return args;
}

// A newer press takes the spinner; the older one's answer still shows when it comes.
void ChatController::pressButton(const QString &id, int row, int col, const QString &text, const QString &password)
{
    QVariantMap args = keyArgs(row, col, text);
    args["id"] = id;
    const QVariantMap press = args; // what a {login} answer confirms: without the password
    if (!password.isEmpty())
        args["password"] = password;
    const QString request = botRequest("bot.press", args);
    if (request.isEmpty())
        return;
    m_pressAsks.insert(request, press);
    m_pressRequest = request;
    m_pressing = id + ':' + QString::number(row) + ':' + QString::number(col);
    emit pressingChanged();
}

void ChatController::login(const QVariantMap &press, bool write)
{
    if (press.value("id").toString().isEmpty())
        return;
    QVariantMap args = press;
    args["chat"] = m_jid;
    args["write"] = write;
    const QString request = botRequest("bot.login", args);
    if (request.isEmpty())
        return;
    m_pressRequest = request;
    m_pressing = args.value("id").toString() + ':' + args.value("row").toString() + ':' + args.value("col").toString();
    emit pressingChanged();
}

void ChatController::armStart(const QString &param, bool now)
{
    m_startParam = param;
    m_startArmed = true;
    if (now)
        startBot();
    else
        emit botChanged();
}

void ChatController::startBot()
{
    if (!m_unblockId.isEmpty())
        return;
    if (!m_botInfo.value("blocked").toBool()) {
        sendStart();
        return;
    }
    QVariantMap args;
    args["chat"] = m_jid;
    args["block"] = false;
    m_unblockId = botRequest("contact.block", args);
}

// Start goes at once: the composer comes back while the engine sends it.
void ChatController::sendStart()
{
    QVariantMap args;
    args["chat"] = m_jid;
    if (!m_startParam.isEmpty())
        args["param"] = m_startParam;
    if (m_messages)
        m_messages->toLiveEnd();
    if (botRequest("bot.start", args).isEmpty())
        return;
    m_startArmed = false;
    m_startParam.clear();
    m_botInfo["empty"] = false;
    emit botChanged();
}

bool ChatController::sendPlain(const QString &text, const QString &quote)
{
    if (!m_engine || !m_engine->connected() || text.trimmed().isEmpty())
        return false;
    if (m_messages)
        m_messages->toLiveEnd();
    QVariantMap args;
    args["chat"] = m_jid;
    args["text"] = text;
    if (!quote.isEmpty())
        args["quote"] = quote;
    addTopic(args);
    const QString local = m_messages ? m_messages->addLocal(text, quote, bigEmoji(text) == 1) : QString();
    if (!local.isEmpty())
        args["local"] = local;
    if (m_engine->request("msg.send", args).isEmpty() && !local.isEmpty())
        m_messages->dropLocal(local);
    return true;
}

void ChatController::sharePhone(int row, int col, const QString &text)
{
    QVariantMap args = keyArgs(row, col, text);
    args["id"] = m_keyboard.value("id");
    if (m_messages)
        m_messages->toLiveEnd();
    useKeyboardOn(botRequest("bot.phone", args));
}

void ChatController::shareWithBot(int row, int col, const QString &text, const QVariantMap &extra)
{
    QVariantMap args = keyArgs(row, col, text);
    args["id"] = m_keyboard.value("id");
    args.unite(extra);
    useKeyboardOn(botRequest("bot.share", args));
}

void ChatController::sendLocation(const QString &quote)
{
    QVariantMap ask;
    ask["send"] = true;
    ask["quote"] = quote;
    ask["kb"] = m_keyboard.value("once").toBool() ? m_keyboard.value("id") : QVariant(QString());
    const QString request = botRequest("location.get", QVariantMap());
    if (!request.isEmpty())
        m_locationAsks.insert(request, ask);
}

void ChatController::shareOptions(int row, int col, const QString &text)
{
    QVariantMap args = keyArgs(row, col, text);
    args["id"] = m_keyboard.value("id");
    botRequest("bot.share.options", args);
}

void ChatController::onBotReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    if (takePreviewAnswer(id, result))
        return;
    if (cmd == "bot.recent" && id == m_recentAsk) {
        m_recentAsk.clear();
        m_recentBots = result.toList();
        emit recentBotsChanged();
        return;
    }
    if (cmd == "bot.inline" && id == m_inlineAsk) {
        takeInline(id, result.toMap());
        return;
    }
    // A request that used the one-time keyboard went through (bot.phone, bot.share, location.send, poll.create).
    const QString used = m_keyUses.take(id);
    if (!used.isEmpty() && used == m_keyboard.value("id").toString())
        keyboardDone();
    if (!m_botAsks.remove(id))
        return;
    const QVariantMap press = m_pressAsks.take(id);
    if (id == m_pressRequest) {
        m_pressRequest.clear();
        m_pressing.clear();
        emit pressingChanged();
    }
    if (id == m_unblockId) {
        m_unblockId.clear();
        m_botInfo["blocked"] = false;
        sendStart();
    } else if (m_locationAsks.contains(id)) {
        const QVariantMap ask = m_locationAsks.take(id);
        const QVariantMap at = result.toMap();
        if (!ask.value("send").toBool()) { // an inline bot's
            const QString bot = ask.value("bot").toString();
            QVariantMap geo;
            geo["lat"] = at.value("lat");
            geo["lon"] = at.value("lon");
            m_inlineGeo.insert(bot, geo);
            if (m_inlineBot.toLower() == bot)
                askInline();
            return;
        }
        QVariantMap args;
        args["chat"] = m_jid;
        args["lat"] = at.value("lat");
        args["lon"] = at.value("lon");
        args["accuracy"] = qBound(0, qRound(at.value("accuracy").toDouble()), 1500);
        if (!ask.value("quote").toString().isEmpty())
            args["quote"] = ask.value("quote");
        addTopic(args);
        if (m_messages)
            m_messages->toLiveEnd();
        const QString sent = botRequest("location.send", args);
        if (!sent.isEmpty() && !ask.value("kb").toString().isEmpty())
            m_keyUses.insert(sent, ask.value("kb").toString());
    } else if (cmd == "bot.share.options") {
        emit shareOptionsReady(result.toMap());
    } else if (cmd == "bot.inline.send") {
        askRecentBots(); // the bot just used is the newest
    } else if (cmd == "bot.press") {
        QVariantMap answer = result.toMap();
        answer["press"] = press; // a {login} answer is confirmed for this press (login())
        emit botAnswered(answer);
    } else if (cmd == "bot.login") {
        QVariantMap answer = result.toMap();
        answer["now"] = true; // the user agreed to the login already: no second question
        emit botAnswered(answer);
    }
}

void ChatController::onBotFailed(const QString &id, const QString &cmd, const QString &code)
{
    if (!id.isEmpty() && id == m_previewAsk) {
        m_previewAsk.clear();
        m_inlinePreview["failed"] = true; // no box, but the tile stays marked: the next tap sends it
        emit inlinePreviewChanged();
        return;
    }
    if (cmd == "bot.inline" && id == m_inlineAsk) {
        m_inlineAsk.clear();
        m_inlinePage = false;
        if (code == "not_inline") {
            m_notInline.insert(m_inlineBot.toLower());
            endInline();
        }
        return;
    }
    m_keyUses.remove(id); // the keyboard stays
    if (!m_botAsks.remove(id))
        return;
    m_pressAsks.remove(id);
    m_locationAsks.remove(id);
    if (id == m_pressRequest) {
        m_pressRequest.clear();
        m_pressing.clear();
        emit pressingChanged();
    }
    if (id == m_unblockId)
        m_unblockId.clear();
    emit botFailed(cmd, code);
}
