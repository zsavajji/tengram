#include "chat/MessageModel.h"

#include <bb/cascades/Image>

#include "stickers/BigEmoji.h"
#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "media/MediaData.h"
#include "chat/Markup.h"
#include "chat/MessageKinds.h"
#include "chat/Pins.h"
#include "media/Sticker.h"
#include "core/colors.h"
#include "core/dates.h"
#include "media/Waveform.h"

#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QSqlDatabase>
#include <QSqlError>

using namespace bb::utility::i18n;


static const char *const kDb = "chats";

// QUOTED(col): the quoted message's column by primary key. The select's last columns: the sender's colour and picture, the
// quoted sender's colour, the translation and its language, the quoted message's kind.
#define QUOTED(col) "(SELECT " col " FROM messages q WHERE q.chat = messages.chat AND q.id = messages.quote_id)"
static const char *const kColumns = "CAST(id AS INTEGER), id, ts, out, state, sender, sender_name, kind, "
                                    "text, quote_preview, edited, deleted, "
                                    QUOTED("out") ", " QUOTED("sender") ", " QUOTED("sender_name") ", duration, waveform, media_state, played, "
                                    "thumb, width, height, size, path, extra, starred, quote_id, people.color, people.photo, "
                                    "(SELECT color FROM people WHERE people.user = " QUOTED("sender") "), "
                                    "messages.tr, messages.tr_lang, " QUOTED("kind");
#undef QUOTED

MessageModel::Msg MessageModel::read(QSqlQuery &q)
{
    Msg m;
    m.rowid = q.value(0).toLongLong();
    m.id = q.value(1).toString();
    m.ts = q.value(2).toLongLong();
    const QDateTime when = QDateTime::fromTime_t(m.ts);
    m.day = when.date().toJulianDay();
    const bool out = q.value(3).toInt() != 0;
    const int kind = q.value(7).toInt();
    m.kind = kind;
    m.who = q.value(5).isNull() ? q.value(6).toString() : q.value(5).toString();
    m.data["readOnly"] = m_channel; // a channel: no reply, reaction or delete; its polls take votes
    m.data["album"] = QVariantList(); // MessageModel::albumData fills it for an album; never undefined in QML
    const QString text = q.value(8).toString();
    const bool deleted = q.value(11).toInt() != 0;
    const QLocale &locale = m_locale;
    const QString time = locale.toString(when.time(), m_clock);
    QString label, shown = text;
    const QVariantMap extra = MessageKinds::parse(q.value(24).toString());
    // The media cap and "Clear media" delete TDLib's files without rewriting the row: a missing file is not downloaded, so the row
    // is read as on the server and the next tap asks media.get. The file is taken as there until a worker looks (fileThere).
    bool gone = false;
    int mediaState = q.value(17).toInt();
    QString path = q.value(23).toString();
    if (mediaState == 2 && !fileThere(path, m.id)) {
        mediaState = 1;
        path.clear();
        gone = true;
    }
    QString previewPath = extra.value("preview").toString();
    if (!previewPath.isEmpty() && !fileThere(previewPath, m.id)) {
        previewPath.clear();
        gone = true;
    }
    m.service = MessageKinds::fill(kind, m_chat, text, extra, out,
                                   q.value(6).toString(), time, locale, m.data, label, shown);
    if (m.service) {
        m.data["text"] = shown;
        m.data["html"] = QString(); // set on every row (below too), so QML never reads undefined
        m.data["veiled"] = false; // nor MessageCard's tap
        m.data["canTranslate"] = false; // nor does the menu's Translate read undefined
        m.data["wantTr"] = false;
        m.data["translated"] = false;
        m.data["original"] = QString();
        return m;
    }
    if (kind == 5 && !deleted && mediaState == 1 && !isLocal(m.id)) {
        const QString request = Sticker::fetch(m_engine, m_chat, m.id, m_asked);
        if (!request.isEmpty())
            m_stickerAsks.insert(request, m.id);
    }
    // A sticker whose picture won't come shows its word; one on its way, a spinner (MediaBubble).
    m.data["stickerFailed"] = kind == 5
        && (mediaState == 0 || m_stickerFailed.contains(m.id) || (mediaState == 2 && Sticker::pictureFailed(path)));
    // A photo not downloaded and a video show Telegram's tiny blurred thumbnail: ask once for a display-size one (extra.preview), not
    // for our own message still sending.
    if (((kind == 1 && mediaState != 2) || kind == 2) && !deleted
        && previewPath.isEmpty() && !(out && q.value(4).toInt() == 0)) {
        const QString request = Sticker::fetch(m_engine, m_chat, m.id, m_asked, true);
        if (gone && !request.isEmpty())
            m_refetch.insert(request, m.id);
    }
    // A location's map: a 640 x 320 PNG with the point at its centre, asked once per point (extra.preview).
    // ponytail: every move of a live location in a loaded chat fetches a map; a floor between asks per message if data use shows it.
    if (kind == 9 && !deleted) {
        if (previewPath.isEmpty() && m_engine && !isLocal(m.id) && !(out && q.value(4).toInt() == 0)) {
            const QString key = m.id + "@" + QString::number(extra.value("lat").toDouble(), 'f', 6) + ","
                                + QString::number(extra.value("lon").toDouble(), 'f', 6);
            if (!m_askedMaps.contains(key)) {
                QVariantMap args;
                args["chat"] = m_chat;
                args["id"] = m.id;
                args["preview"] = true;
                const QString request = m_engine->requestQuiet("media.get", args);
                if (!request.isEmpty()) {
                    m_askedMaps.insert(key);
                    if (gone)
                        m_refetch.insert(request, m.id);
                }
            }
        }
        // A live location's row has no map until the engine has the new point's: the card keeps the last map and pin.
        if (!previewPath.isEmpty())
            m_lastMap.insert(m.id, previewPath);
        else if (m_lastMap.contains(m.id) && QFile::exists(m_lastMap.value(m.id)))
            previewPath = m_lastMap.value(m.id);
    }
    const bool covered = m.data["spoiler"].toBool() && !deleted && !m_revealed.contains(m.id);
    m.data["spoiler"] = covered;
    const bool filled = MediaData::fill(m.data, m.id, deleted ? 0 : kind, text, q.value(19).toByteArray(),
                        q.value(20).toInt(), q.value(21).toInt(), q.value(22).toLongLong(),
                        q.value(15).toInt(), mediaState, path, previewPath, locale, covered);
    // A document's text is its name, which the bubble shows; the card's text is its caption (extra.caption), as an audio file's.
    if (filled && kind == 4)
        shown = extra.value("caption").toString();
    // An audio file's name line: "performer – title" as Telegram's apps, else the title, else its file name.
    if (filled && kind == 8) {
        const QString title = extra.value("title").toString(), performer = extra.value("performer").toString();
        m.data["fileName"] = !title.isEmpty() && !performer.isEmpty() ? performer + QString::fromUtf8(" \xE2\x80\x93 ") + title
                             : !title.isEmpty() ? title : extra.value("name").toString();
    }
    if (deleted) {
        label = QString();
        shown = tr("This message was deleted");
        m.data["live"] = false; // data() words no live label over the note, and the tick passes it by
    }
    QString sender;
    if (m_group && !out)
        sender = q.value(6).toString();

    m.data["id"] = m.id;
    m.data["out"] = out;
    m.data["state"] = q.value(4).toInt();
    m.data["edited"] = q.value(10).toInt() != 0;
    m.data["starred"] = q.value(25).toInt() != 0;
    m.data["deleted"] = deleted;
    // Translate: texts and captions, not in a secret chat. An incoming one shows its translation once the engine has written it;
    // until then it wants one (wantTr), asked for when the list draws the row.
    const QString trLang = q.value(31).toString();
    const bool canTranslate = !deleted && !m_secret && (kind == 0 || kind == 1 || kind == 2) && !text.isEmpty();
    const bool translated = canTranslate && !out && !m_translate.isEmpty() && trLang == m_translate
                            && !q.value(30).toString().isEmpty();
    m.data["wantTr"] = canTranslate && !out && !m_translate.isEmpty() && trLang != m_translate;
    m.data["canTranslate"] = canTranslate;
    m.data["translated"] = translated;
    m.data["original"] = translated ? text : QString();
    if (translated)
        shown = q.value(30).toString();
    QVariantList chips;
    QStringList mine;
    if (!deleted) {
        foreach (const QVariant &v, extra.value("reactions").toList()) {
            const QVariantMap r = v.toMap();
            QVariantMap chip;
            chip["e"] = r.value("e");
            chip["n"] = r.value("n");
            chip["me"] = r.value("me").toBool();
            chips << chip;
            if (r.value("me").toBool())
                mine << r.value("e").toString();
        }
    }
    m.data["reactions"] = chips;
    m.data["myReactions"] = mine;
    const int comments = extra.contains("comments") && !deleted ? extra.value("comments").toInt() : -1;
    m.data["comments"] = comments;
    m.data["commentsText"] = comments > 0 ? tr("%n comments", "", comments) : comments == 0 ? tr("Leave a comment") : QString();
    // Delete for everyone: ours, sent, within about 2.5 days.
    // ponytail: read with the row, so a page left open for days offers it a little late.
    const int state = q.value(4).toInt();
    m.data["revocable"] = out && !deleted && state >= 1 && state <= 3
                          && m_now - m.ts < 60 * 3600;
    // Edit: our own sent text or caption, inside 15 minutes (the server allows 20).
    m.data["editable"] = !m_secret && out && !deleted && (kind == 0 || ((kind == 1 || kind == 2) && !text.isEmpty())) && state >= 1 && state <= 3
                         && m_now - m.ts < 15 * 60;
    // Forward: what the engine can send again; a media row of ours still uploading isn't one that failed.
    const bool media = kind == 1 || kind == 2 || kind == 3 || kind == 4 || kind == 5 || kind == 8;
    m.data["forwardable"] = !m_secret && !deleted && (kind == 0 || media) && !(out && media && (state == 0 || state == 4));
    m.data["secret"] = m_secret;
    m.data["time"] = time;
    // A self-destructing message: its timer's seconds (none after one view), and when it goes once the countdown runs (unix seconds).
    const int ttl = extra.value("ttl").toInt();
    const qint64 expires = extra.value("expiresAt").toLongLong();
    m.data["ttl"] = ttl;
    m.data["expiresAt"] = expires;
    m.data["ttlText"] = ttl > 0 ? span(ttl) : QString();
    if (expires > 0 && !deleted && !m_expiry.isActive())
        m_expiry.start();
    const qint64 liveUntil = m.data.value("liveUntil").toLongLong();
    if (m.data.value("live").toBool() && (liveUntil <= 0 || m_now < liveUntil) && !m_liveTick.isActive())
        m_liveTick.start();
    m.data["stamp"] = longDay(when.date(), locale) + ", " + time;
    m.data["label"] = label;
    const bool voice = kind == 3 && !deleted;
    m.data["voice"] = voice;
    if (voice) {
        m.data["duration"] = q.value(15).toInt();
        m.data["mediaState"] = mediaState;
        m.data["played"] = q.value(18).toInt() != 0;
        m.data["wave"] = Waveform::image(q.value(16).toByteArray());
        // As numbers: bytes could reach QML as a string, cut at the first 0.
        QVariantList wave;
        foreach (char v, q.value(16).toByteArray())
            wave << int(v);
        m.data["waveData"] = wave;
    }
    m.data["text"] = shown;
    m.data["bigEmoji"] = kind == 0 && !deleted ? bigEmoji(shown) : 0;
    // Telegram's formatting (extra.ent, Markup.h) as rich text, "" for none: the text's own, not a translation's nor a deleted
    // message's note; a document's are its caption's. A spoiler is covered until tapped. ent goes along for ChatController::edit.
    const QString formatted = kind == 4 ? extra.value("caption").toString() : text;
    const QVariantList ents = !deleted && shown == formatted ? extra.value("ent").toList() : QVariantList();
    // A code block is a box of its own in the card (MessageCard::fillBlocks): parts is the text cut at its blocks, but for what
    // follows the last one (tailText, html), where the time is.
    const bool revealed = m_revealed.contains(m.id);
    QVariantList parts = Markup::parts(shown, ents, revealed);
    QString html = parts.isEmpty() ? Markup::html(shown, ents, revealed) : QString();
    QString tail;
    if (!parts.isEmpty() && !parts.last().toMap().value("code").toBool()) {
        const QVariantMap last = parts.takeLast().toMap();
        tail = last.value("text").toString();
        html = last.value("html").toString();
    }
    m.data["html"] = html;
    m.data["parts"] = parts;
    m.data["tailText"] = tail;
    m.data["veiled"] = !revealed && Markup::has(ents, "sp");
    m.data["ent"] = ents;
    m.data["albumId"] = extra.value("album").toString();
    // quote_preview is the quoted row's text; one with none (photo, sticker, voice note) says what it is, as a pin does (Pins::summary).
    QString quote = q.value(9).toString();
    if (quote.isEmpty() && !q.value(32).isNull())
        quote = Pins::summary(q.value(32).toInt(), QString());
    else if (quote.isEmpty() && extra.contains("qkind"))
        quote = Pins::summary(extra.value("qkind").toInt(), QString());
    m.data["quote"] = quote;
    m.data["quoteId"] = q.value(26).toString();
    m.data["sender"] = sender;
    // Who sent it, by id, for the runs and the tile: only an incoming group message has one; a service line (kinds 6, 13) is no one's
    // and breaks a run.
    QString senderId;
    if (m_group && !out && kind != 6 && kind != 13 && !q.value(5).isNull())
        senderId = q.value(5).toString();
    m.data["senderId"] = senderId;
    m.data["senderInitials"] = initials(sender);
    // The sender's colour and picture as the engine wrote them in `people`; one not written yet gets a hash of the id over the same
    // seven colours, and data() swaps in senders.get's.
    const int own = q.value(27).isNull() ? -1 : q.value(27).toInt();
    QString color;
    if (own >= 0 && own < kSenderCount && !senderId.isEmpty())
        color = QString::fromLatin1(kSenders[own]);
    else if (!sender.isEmpty() || !senderId.isEmpty())
        color = pickColor(senderId.isEmpty() ? sender : senderId, kSenders, kSenderCount);
    m.data["senderColor"] = color;
    // A file TDLib has since deleted is no picture (Clear media): the initials show until senders.get asks again.
    QString photo = senderId.isEmpty() ? QString() : q.value(28).toString();
    if (!photo.isEmpty() && !fileThere(photo, m.id))
        photo.clear();
    if (!senderId.isEmpty())
        m.data["senderPhoto"] = photo; // data() keeps it unless senders.get has a picture of its own
    // A positive id is a user, which is all senders.get knows: a chat that posts as itself has a negative one.
    if (!senderId.isEmpty() && !senderId.startsWith('-') && !m_senders.contains(senderId)
        && !m_sendersAsked.contains(senderId))
        m_sendersWanted.insert(senderId);
    // In groups a quote names its sender in their colour; ours is "You" in the primary colour (quoteColor "").
    // ponytail: only when the quoted message is in chats.db; store ContextInfo's participant (a quote_sender column) if older quotes need it.
    QString quoteName, quoteColor;
    if (m_group && !quote.isEmpty() && !q.value(12).isNull()) {
        if (q.value(12).toInt() != 0) {
            quoteName = tr("You");
        } else if (!q.value(14).toString().isEmpty()) {
            quoteName = q.value(14).toString();
            const int known = q.value(29).isNull() ? -1 : q.value(29).toInt();
            const QString key = q.value(13).isNull() ? quoteName : q.value(13).toString();
            quoteColor = known >= 0 && known < kSenderCount ? QString::fromLatin1(kSenders[known])
                                                            : pickColor(key, kSenders, kSenderCount);
        }
    } else if (q.value(12).isNull() && !quote.isEmpty() && !extra.value("qname").toString().isEmpty()) {
        // A reply to a message of another chat (qname and qkind): not in chats.db, so the engine's name and a hash of it for the colour.
        quoteName = extra.value("qname").toString();
        quoteColor = pickColor(quoteName, kSenders, kSenderCount);
    }
    m.data["quoteName"] = quoteName;
    m.data["quoteColor"] = quoteColor;
    // A reply to a story, or a like on one of ours: the quote shows the story's picture, and a tap plays it. An Image even when
    // empty, so a recycled card never keeps another row's.
    bool storyQuote = false;
    QString storyPoster;
    QByteArray storyThumb;
    if (!q.value(9).toString().isEmpty() && extra.value("story").toBool()) {
        storyQuote = true;
        storyPoster = extra.value("sposter").toString();
        storyThumb = QByteArray::fromBase64(extra.value("qthumb").toString().toLatin1());
    }
    m.data["quoteStory"] = storyQuote;
    m.data["storyPoster"] = storyPoster;
    m.data["hasQuoteThumb"] = !storyThumb.isEmpty();
    m.data["quoteThumb"] = QVariant::fromValue(storyThumb.isEmpty() ? bb::cascades::Image() : bb::cascades::Image(storyThumb));
    return m;
}

static QSqlDatabase database();

QString MessageModel::readTranslate() const
{
    QSqlDatabase db = database();
    if (!db.isOpen())
        return QString();
    QSqlQuery q(db);
    q.prepare("SELECT translate FROM chats WHERE jid = ?");
    q.addBindValue(m_chat);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

// A row the list draws that wants its translation is queued once and the queue goes out 200 ms later: a screenful is one
// request. A whole page at once kept Telegram busy for tens of seconds.
void MessageModel::wantTranslation(const Msg &m)
{
    if (!m.data.value("wantTr").toBool() || m_askedTr.contains(m.id) || m_toTranslate.contains(m.id))
        return;
    m_toTranslate << m.id;
    if (!m_trSoon.isActive())
        m_trSoon.start(200);
}

// Goes out in requests of at most 200 ids. The engine's msgs event reads each row again with its tr_lang, so nothing is queued
// twice. A failure forgets the ids (onFailed); one timer retries.
void MessageModel::askTranslate()
{
    QStringList ids = m_toTranslate;
    m_toTranslate.clear();
    while (!ids.isEmpty() && m_engine) {
        const QStringList part = ids.mid(0, 200);
        ids = ids.mid(part.size());
        QVariantMap args;
        args["chat"] = m_chat;
        QVariantList list;
        foreach (const QString &id, part)
            list << id;
        args["ids"] = list;
        args["to"] = m_translate;
        const QString request = m_engine->requestQuiet("msg.translate", args);
        if (request.isEmpty())
            return;
        m_translating.insert(request, part);
        if (m_translating.size() == 1)
            emit translatingChanged();
        foreach (const QString &id, part)
            m_askedTr.insert(id);
    }
}

QString MessageModel::longDay(const QDate &date, const QLocale &locale)
{
    const int day = date.toJulianDay();
    QHash<int, QString>::const_iterator it = m_longDays.constFind(day);
    if (it != m_longDays.constEnd())
        return it.value();
    const QString label = capitalized(locale.toString(date, QLocale::LongFormat));
    m_longDays.insert(day, label);
    return label;
}

// The read-only connection, opened on first use: the engine hasn't made chats.db before the first link.
static QSqlDatabase database()
{
    return ChatsDb::open(kDb);
}

void MessageModel::bindChat(QSqlQuery &q) const
{
    q.addBindValue(m_chat);
    if (m_topic)
        q.addBindValue(m_topic);
    else if (m_thread)
        q.addBindValue(qlonglong(m_thread));
}

// The chat's unread count in chats.db, 0 when it has no row; a topic's is its row's in topics; a comment thread has none: 0.
// ponytail: a thread opens at its newest comment; messageThreadInfo.unread_message_count would give the first unread.
int MessageModel::unread() const
{
    QSqlDatabase db = database();
    if (!db.isOpen() || m_thread)
        return 0;
    QSqlQuery q(db);
    q.prepare(m_topic ? "SELECT unread FROM topics WHERE chat = ? AND topic = ?" : "SELECT unread FROM chats WHERE jid = ?");
    bindChat(q);
    return q.exec() && q.next() ? q.value(0).toInt() : 0;
}

// More unread messages than this open in a window around the first unread (findUnread): loading back would hold the UI thread.
static const int kUnreadMax = 150;

// Where the chat opens: at the first unread message after chats.read_inbox. If chats.db holds every unread message and they are
// at most kUnreadMax rows, loadFirst loads back to it and chat.open verifies that far (openLimit); otherwise window mode. Run
// once, by the constructor (chats.db isn't open at the first launch). read_inbox 0 (unknown): opens at the newest.
void MessageModel::findUnread()
{
    QSqlDatabase db = database();
    if (!db.isOpen() || m_thread) // a thread has no row to read it from (unread())
        return;
    QSqlQuery q(db);
    q.prepare(m_topic ? "SELECT read_inbox, unread FROM topics WHERE chat = ? AND topic = ?"
                      : "SELECT read_inbox, unread FROM chats WHERE jid = ?");
    bindChat(q);
    if (!q.exec() || !q.next())
        return;
    const qint64 readInbox = q.value(0).toLongLong();
    const int unread = q.value(1).toInt();
    if (unread <= 0 || readInbox <= 0)
        return;
    // The cache must hold every unread message: one TDLib announced only by its last message has the newest alone, and the divider
    // would sit above it. Counts walk the (chat, ts) index from the last read message's time when chats.db has it, else all rows.
    qint64 since = 0;
    QSqlQuery at(db);
    at.prepare("SELECT ts FROM messages WHERE chat = ? AND id = ?");
    at.addBindValue(m_chat);
    at.addBindValue(QString::number(readInbox));
    if (at.exec() && at.next())
        since = at.value(0).toLongLong();
    const QString bound = since > 0 ? " AND ts >= ?" : "";
    QSqlQuery have(db);
    have.prepare(QString("SELECT count(*), min(CAST(id AS INTEGER)) FROM messages WHERE chat = ?%1%2 AND out = 0 "
                         "AND CAST(id AS INTEGER) > ?").arg(topicSql(), bound));
    bindChat(have);
    if (since > 0)
        have.addBindValue(since);
    have.addBindValue(readInbox);
    if (!have.exec() || !have.next())
        return;
    if (have.value(0).toInt() < unread) {
        m_window = true;
        m_readInbox = readInbox;
        return;
    }
    const qint64 first = have.value(1).toLongLong();
    QSqlQuery count(db);
    count.prepare(QString("SELECT count(*) FROM messages WHERE chat = ?%1%2 AND CAST(id AS INTEGER) >= ?")
                      .arg(topicSql(), bound));
    bindChat(count);
    if (since > 0)
        count.addBindValue(since);
    count.addBindValue(first);
    if (!count.exec() || !count.next())
        return;
    if (count.value(0).toInt() > kUnreadMax) {
        m_window = true;
        m_readInbox = readInbox;
        return;
    }
    m_unreadId = QString::number(first);
    m_openLimit = qMax(50, count.value(0).toInt() + 10);
}

QList<qint64> MessageModel::pageTimes(const QString &where, const QVariantList &args, int limit)
{
    QList<qint64> times;
    QSqlDatabase db = database();
    if (!db.isOpen())
        return times;
    QSqlQuery q(db);
    q.prepare(QString("SELECT ts FROM messages WHERE chat = ?%3 %1 ORDER BY ts DESC, CAST(id AS INTEGER) DESC LIMIT %2")
                  .arg(where).arg(limit).arg(topicSql()));
    bindChat(q);
    foreach (const QVariant &a, args)
        q.addBindValue(a);
    if (q.exec()) {
        while (q.next())
            times << q.value(0).toLongLong();
    }
    return times;
}

// "where" adds conditions on top of chat = ?, args are bound after it. Newest first, then reversed to the list's order.
// oldestFirst takes the oldest `limit` rows instead.
// budget (not 0, newest first only): stops once the rows kept cost `budget` (kCost*), never inside an album; the row that ends
// the page is not read (read() asks the engine for senders and previews): the next page starts with it.
// dayCut (not 0, newest first only): past that many rows, the first row of another day ends the page.
// byId: `where` names rows by id, so they are looked up by primary key: left alone SQLite walks the chat's time index.
// sqlite_autoindex_messages_1 is the PRIMARY KEY(chat, id)'s name.
QList<MessageModel::Msg> MessageModel::select(const QString &where, const QVariantList &args,
                                              int limit, bool oldestFirst, int budget, int dayCut, bool byId)
{
    QList<Msg> rows;
    QSqlDatabase db = database();
    if (!db.isOpen())
        return rows;
    m_locale = m_region.locale();
    m_clock = timeFormat(m_locale, DateFormat::Short);
    m_now = QDateTime::currentDateTime().toTime_t();
    QSqlQuery q(db);
    q.prepare(QString("SELECT %1 FROM messages%6 LEFT JOIN people ON people.user = messages.sender "
                      "WHERE chat = ?%5 %2 ORDER BY ts %3, CAST(id AS INTEGER) %3 "
                      "LIMIT %4").arg(kColumns, where, oldestFirst ? "ASC" : "DESC").arg(limit).arg(topicSql())
                  .arg(byId ? " INDEXED BY sqlite_autoindex_messages_1" : ""));
    bindChat(q);
    foreach (const QVariant &a, args)
        q.addBindValue(a);
    if (!q.exec()) {
        qWarning() << "messages:" << q.lastError().text();
        return rows;
    }
    int spent = 0;
    QString lastAlbum; // the album of the last row kept, "" for none
    int stepped = 0;   // the rows stepped over, kept or not (the day cut counts them all, as albums' members)
    int lastDay = 0;   // the julian day of the row before
    for (;;) {
        const bool more = q.next();
        if (!more)
            break;
        if (dayCut > 0 && !oldestFirst) {
            const int day = QDateTime::fromTime_t(q.value(2).toLongLong()).date().toJulianDay();
            if (stepped >= dayCut && day != lastDay)
                break;
            lastDay = day;
        }
        ++stepped;
        // Spent: the page is over unless this row is a further member of the last one's album, known from extra's text without read(),
        // which has side effects.
        if (budget > 0 && !oldestFirst && spent >= budget
            && (lastAlbum.isEmpty() || !q.value(24).toString().contains("\"album\":\"" + lastAlbum + "\"")))
            break;
        const Msg row = read(q);
        if (budget > 0 && !oldestFirst) {
            const QString album = row.data.value("albumId").toString();
            if (album.isEmpty() || album != lastAlbum)
                spent += (row.kind == 1 || row.kind == 2 || row.kind == 9) ? kCostPicture
                         : row.kind == 5 ? kCostSticker : kCostText;
            lastAlbum = album;
        }
        if (oldestFirst)
            rows.append(row);
        else
            rows.prepend(row);
    }
    for (int i = 0; i < rows.size(); ++i)
        placed(rows[i]);
    return rows;
}

// A local row (addLocal), a text of ours with no row yet: read() of a one-row table with messages' columns, so its map has exactly
// a real row's keys. Ours, sending (out 1, state 0), kind 0; with sticker: kind 5, no text, media_state 1. rowid is the caller's
// to set. An empty Msg (no id) when chats.db isn't open or the query fails.
MessageModel::Msg MessageModel::localRow(const QString &id, const QString &text, const QString &quoteId, qint64 ts, bool sticker)
{
    Msg none;
    QSqlDatabase db = database();
    if (!db.isOpen())
        return none;
    m_locale = m_region.locale();
    m_clock = timeFormat(m_locale, DateFormat::Short);
    m_now = QDateTime::currentDateTime().toTime_t();
    QSqlQuery q(db);
    q.prepare(QString("SELECT %1 FROM (SELECT ? AS chat, ? AS id, ? AS ts, 1 AS out, 0 AS state, NULL AS sender, "
                      "NULL AS sender_name, ? AS kind, ? AS text, "
                      "(SELECT replace(replace(substr(p.text, 1, 150), ?, ' '), ?, ' ') FROM messages p "
                      "WHERE p.chat = ? AND p.id = ?) AS quote_preview, "
                      "0 AS edited, 0 AS deleted, 0 AS duration, NULL AS waveform, ? AS media_state, 0 AS played, "
                      "NULL AS thumb, 0 AS width, 0 AS height, 0 AS size, NULL AS path, NULL AS extra, 0 AS starred, "
                      "? AS quote_id, NULL AS tr, NULL AS tr_lang) messages LEFT JOIN people ON people.user = messages.sender").arg(kColumns));
    q.addBindValue(m_chat);
    q.addBindValue(id);
    q.addBindValue(ts);
    q.addBindValue(sticker ? 5 : 0);
    q.addBindValue(sticker ? QVariant(QVariant::String) : QVariant(text)); // a sticker's text is NULL, as the engine writes it
    q.addBindValue(QString("\n")); // bound, not char(10): the quote's line is one line
    q.addBindValue(QString("\t"));
    q.addBindValue(m_chat);
    q.addBindValue(quoteId);
    q.addBindValue(sticker ? 1 : 0);
    q.addBindValue(quoteId);
    if (!q.exec() || !q.next()) {
        qWarning() << "messages: local row:" << q.lastError().text();
        return none;
    }
    return read(q);
}
