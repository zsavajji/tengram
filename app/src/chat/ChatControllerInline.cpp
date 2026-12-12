#include "chat/ChatController.h"

#include "core/EngineLink.h"
#include "chat/MessageModel.h"
#include "media/Sticker.h"

#include <bb/cascades/ArrayDataModel>
#include <QRegExp>

// Inline mode: `@bot query` in the composer asks the bot (bot.inline) 400 ms after the last change; results fill inlineResults,
// a page at a time, and a tap sends one (bot.inline.send). Each result carries `q`, the inline query id of its page (bot.inline.send
// and inline.thumb name it), and `pic`, the picture to show: a JPEG or PNG thumbnail as it is, a WebP one as the PNG PreviewMaker
// makes of it on a worker ("" until then). The thumbnails' events are gathered and applied in one pass a 100 ms (m_inlineAt says where
// a result is); nothing here reads a file.

static const char *const kPicturePrefix = "inline:";

bb::cascades::DataModel *ChatController::inlineResults() const
{
    return m_inline;
}

// A username is 3 to 32 letters, digits and underscores, from a letter (Telegram's own @gif and @vid are short); the query is
// what follows its space.
void ChatController::inlineText(const QString &text)
{
    static QRegExp query("^@([A-Za-z][A-Za-z0-9_]{2,31}) (.*)$");
    if (query.indexIn(text) < 0 || m_notInline.contains(query.cap(1).toLower())) {
        endInline();
        return;
    }
    const QString bot = query.cap(1);
    const QString words = query.cap(2);
    if (bot == m_inlineBot && words == m_inlineQuery)
        return;
    if (bot.toLower() != m_inlineBot.toLower()) {
        endInline();
        m_inlineBot = bot;
    }
    m_inlineQuery = words;
    // A reply still on its way is for an older text: dropped (onBotReplied takes only m_inlineAsk's).
    m_inlineAsk.clear();
    m_inlinePage = false;
    m_inlineSoon.start();
}

void ChatController::askInline()
{
    if (m_inlineBot.isEmpty() || !m_engine)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    args["bot"] = m_inlineBot;
    args["query"] = m_inlineQuery;
    const QVariantMap geo = m_inlineGeo.value(m_inlineBot.toLower());
    if (!geo.isEmpty()) {
        args["lat"] = geo.value("lat");
        args["lon"] = geo.value("lon");
    }
    m_inlinePage = false;
    m_inlineAsk = m_engine->requestQuiet("bot.inline", args);
}

void ChatController::inlineMore()
{
    if (m_inlineNext.isEmpty() || !m_inlineAsk.isEmpty() || m_inlineSoon.isActive() || !m_engine)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    args["bot"] = m_inlineBot;
    args["query"] = m_inlineQuery;
    args["offset"] = m_inlineNext;
    const QVariantMap geo = m_inlineGeo.value(m_inlineBot.toLower());
    if (!geo.isEmpty()) {
        args["lat"] = geo.value("lat");
        args["lon"] = geo.value("lon");
    }
    m_inlineAsk = m_engine->requestQuiet("bot.inline", args);
    m_inlinePage = !m_inlineAsk.isEmpty();
}

// What the tile shows: "" while a WebP's PNG is made (onInlinePictures fills it then).
QVariantMap ChatController::pictured(QVariantMap result, const QString &key) const
{
    const QString thumb = result.value("thumb").toString();
    QString pic;
    if (thumb.endsWith(".webp", Qt::CaseInsensitive))
        Sticker::pictureSoon(QString::fromLatin1(kPicturePrefix) + key, thumb); // onInlinePictures fills it
    else if (!thumb.isEmpty())
        pic = thumb;
    result["pic"] = pic.isEmpty() ? QString() : "file://" + pic;
    return result;
}

void ChatController::takeInline(const QString &, const QVariantMap &reply)
{
    const bool page = m_inlinePage;
    m_inlineAsk.clear();
    m_inlinePage = false;
    const QString query = reply.value("query").toString();
    m_inlineNext = reply.value("next").toString();
    if (!page) {
        endPreview();
        m_inlineAt.clear();
        m_thumbs.clear();
    }
    QVariantList results;
    foreach (const QVariant &v, reply.value("results").toList()) {
        QVariantMap r = v.toMap();
        r["q"] = query;
        const QString key = query + ':' + r.value("id").toString();
        m_inlineAt.insert(key, m_inline->size() * (page ? 1 : 0) + results.size());
        results << pictured(r, key);
    }
    if (!page) {
        m_inline->clear();
        m_inlineInfo["placeholder"] = reply.value("placeholder");
        m_inlineInfo["button"] = reply.value("button").toMap();
    }
    m_inline->append(results);
    setInlineInfo();
    const QString bot = m_inlineBot.toLower();
    if (reply.value("location").toBool() && !m_locationAsked.contains(bot)) {
        m_locationAsked.insert(bot);
        emit inlineLocationWanted(m_inlineBot);
    }
}

// grid: every result a picture with no words (photo, GIF or sticker), drawn as tiles; a video has a title and goes in rows.
void ChatController::setInlineInfo()
{
    bool grid = m_inline->size() > 0;
    for (int i = 0; i < m_inline->size() && grid; ++i) {
        const QString kind = m_inline->value(i).toMap().value("kind").toString();
        grid = kind == "photo" || kind == "gif" || kind == "sticker";
    }
    m_inlineInfo["bot"] = m_inlineBot;
    m_inlineInfo["query"] = m_inlineQuery;
    m_inlineInfo["grid"] = grid;
    m_inlineInfo["count"] = m_inline->size();
    emit inlineChanged();
}

void ChatController::endInline()
{
    endPreview();
    m_inlineAt.clear();
    m_thumbs.clear();
    m_thumbSoon.stop();
    m_inlineSoon.stop();
    m_inlineAsk.clear();
    m_inlinePage = false;
    m_inlineNext.clear();
    m_inlineQuery.clear();
    if (m_inlineBot.isEmpty() && m_inline->size() == 0)
        return;
    m_inlineBot.clear();
    m_inline->clear();
    m_inlineInfo.clear();
    setInlineInfo();
}

void ChatController::inlineLocation(bool allowed)
{
    if (!allowed || m_inlineBot.isEmpty())
        return;
    QVariantMap ask;
    ask["bot"] = m_inlineBot.toLower();
    const QString request = botRequest("location.get", QVariantMap());
    if (!request.isEmpty())
        m_locationAsks.insert(request, ask);
}

bool ChatController::sendInline(int index)
{
    if (!m_engine || !m_engine->connected() || index < 0 || index >= m_inline->size())
        return false;
    const QVariantMap item = m_inline->value(index).toMap();
    if (m_messages)
        m_messages->toLiveEnd();
    QVariantMap args;
    args["chat"] = m_jid;
    args["query"] = item.value("q");
    args["result"] = item.value("id");
    if (!m_quoteId.isEmpty())
        args["quote"] = m_quoteId;
    addTopic(args);
    if (botRequest("bot.inline.send", args).isEmpty())
        return false;
    forcedReplySent();
    cancelReply();
    endInline();
    return true;
}

// Gathered: fifty thumbnails coming one by one are one pass over the model, not fifty.
void ChatController::onInlineThumb(const QString &query, const QString &id, const QString &path)
{
    m_thumbs.insert(query + ':' + id, path);
    if (!m_thumbSoon.isActive())
        m_thumbSoon.start();
}

void ChatController::applyThumbs()
{
    const QHash<QString, QString> thumbs = m_thumbs;
    m_thumbs.clear();
    for (QHash<QString, QString>::const_iterator it = thumbs.constBegin(); it != thumbs.constEnd(); ++it) {
        const int i = m_inlineAt.value(it.key(), -1);
        if (i < 0 || i >= m_inline->size())
            continue;
        QVariantMap r = m_inline->value(i).toMap();
        r["thumb"] = it.value();
        m_inline->replace(i, pictured(r, it.key()));
    }
}

// PreviewMaker made some WebP thumbnails' PNGs: those results show them.
void ChatController::onInlinePictures(const QStringList &ids)
{
    foreach (const QString &id, ids) {
        if (!id.startsWith(QLatin1String(kPicturePrefix)))
            continue;
        const QString key = id.mid(int(qstrlen(kPicturePrefix)));
        const int i = m_inlineAt.value(key, -1);
        if (i < 0 || i >= m_inline->size())
            continue;
        QVariantMap r = m_inline->value(i).toMap();
        const QString thumb = r.value("thumb").toString();
        if (thumb.endsWith(".webp", Qt::CaseInsensitive) && !Sticker::pictureFailed(thumb)) {
            r["pic"] = "file://" + Sticker::pictureFile(thumb);
            m_inline->replace(i, r);
        }
    }
}

// A GIF result's file is fetched (stickers.file) and played above the grid; a tap on it again sends it.
void ChatController::previewInline(int index)
{
    if (!m_engine || index < 0 || index >= m_inline->size())
        return;
    const QVariantMap r = m_inline->value(index).toMap();
    const QString file = r.value("file").toString();
    if (r.value("kind").toString() != "gif" || file.isEmpty())
        return;
    QVariantMap args;
    args["file"] = file;
    const QString ask = m_engine->requestQuiet("stickers.file", args);
    if (ask.isEmpty())
        return;
    m_previewAsk = ask;
    const double w = r.value("w").toDouble(), h = r.value("h").toDouble();
    m_inlinePreview.clear();
    m_inlinePreview["key"] = r.value("q").toString() + ':' + r.value("id").toString();
    m_inlinePreview["index"] = index;
    m_inlinePreview["path"] = QString();
    m_inlinePreview["ratio"] = w > 0 && h > 0 ? h / w : 0.75;
    emit inlinePreviewChanged();
}

void ChatController::endPreview()
{
    m_previewAsk.clear();
    if (m_inlinePreview.isEmpty())
        return;
    m_inlinePreview.clear();
    emit inlinePreviewChanged();
}

// The answer to previewInline's request; one for an earlier preview was dropped when its id was replaced.
bool ChatController::takePreviewAnswer(const QString &id, const QVariant &result)
{
    if (id.isEmpty() || id != m_previewAsk)
        return false;
    m_previewAsk.clear();
    const QString path = result.toMap().value("path").toString();
    if (path.isEmpty())
        m_inlinePreview["failed"] = true;
    else
        m_inlinePreview["path"] = path;
    emit inlinePreviewChanged();
    return true;
}
