#include "chat/MessageModel.h"

#include <bb/cascades/Image>

#include "stickers/BigEmoji.h"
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
#include <QSqlError>

using namespace bb::utility::i18n;


MessageModel::Msg MessageModel::read(const QVariantList &q)
{
    Msg m;
    m.rowid = q.value(0).toLongLong();
    m.id = q.value(1).toString();
    m.ts = q.value(2).toLongLong();
    m.dbTs = m.ts;
    // As a local row quoting this one shows it: its text's first 150 characters on one line.
    QString line = q.value(8).toString().left(150);
    line.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\t'), QLatin1Char(' '));
    m.asQuote << q.value(3) << q.value(5) << q.value(6) << q.value(7) << line << q.value(27);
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
    m.unreadMention = !deleted && extra.value("unreadMention").toBool();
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
    // for our own message still sending, nor for a view-once one (it has none).
    if (!m.data["once"].toBool() && ((kind == 1 && mediaState != 2) || kind == 2) && !deleted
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
        else if (m_lastMap.contains(m.id) && fileThere(m_lastMap.value(m.id), m.id))
            previewPath = m_lastMap.value(m.id);
    }
    const bool covered = m.data["spoiler"].toBool() && !deleted && !m_revealed.contains(m.id);
    m.data["spoiler"] = covered;
    const bool filled = MediaData::fill(m.data, m.id, deleted ? 0 : kind, text, q.value(19).toByteArray(),
                        q.value(20).toInt(), q.value(21).toInt(), q.value(22).toLongLong(),
                        q.value(15).toInt(), mediaState, path, previewPath, locale, covered, &m.need);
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
    const bool destructs = m.data["once"].toBool() || extra.contains("ttl"); // Telegram neither edits nor forwards one
    m.data["editable"] = !m_secret && !destructs && out && !deleted && (kind == 0 || ((kind == 1 || kind == 2) && !text.isEmpty())) && state >= 1 && state <= 3
                         && m_now - m.ts < 15 * 60;
    // Forward: what the engine can send again; a media row of ours still uploading isn't one that failed.
    const bool media = kind == 1 || kind == 2 || kind == 3 || kind == 4 || kind == 5 || kind == 8;
    m.data["forwardable"] = !m_secret && !deleted && !destructs && (kind == 0 || media) && !(out && media && (state == 0 || state == 4));
    m.data["secret"] = m_secret;
    // A bot's inline keyboard ([[[text, kind(, style)]]], KeyboardBubble) and the inline bot it came through (a username, "" none).
    m.data["kb"] = deleted ? QVariantList() : extra.value("kb").toList();
    m.data["via"] = deleted ? QString() : extra.value("via").toString();
    m.data["bot"] = extra.value("bot").toString(); // in a group, the sending bot's username: a tapped /command names it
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
    m.data["albumId"] = m.data["once"].toBool() ? QString() : extra.value("album").toString();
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

// A local row (addLocal), a text of ours with no row yet: read() of the columns the engine's row will have, so its map has exactly
// a real row's keys. Ours, sending (out 1, state 0), kind 0; with sticker: kind 5, no text, media_state 1. The quote's columns come
// from the quoted row when it is loaded (Msg::asQuote); else only its id, as a quote of a message not in chats.db. rowid is the
// caller's to set. No read: nothing waits on chats.db when Send is pressed.
MessageModel::Msg MessageModel::localRow(const QString &id, const QString &text, const QString &quoteId, qint64 ts, bool sticker)
{
    m_locale = m_region.locale();
    m_clock = timeFormat(m_locale, DateFormat::Short);
    m_now = QDateTime::currentDateTime().toTime_t();
    const int quoted = quoteId.isEmpty() ? -1 : m_rowOf.value(quoteId, -1);
    const QVariantList qt = quoted >= 0 ? m_all[quoted].asQuote : QVariantList();
    const QVariant none;
    QVariantList c;
    c << 0 << id << ts << 1 << 0 << none << none << (sticker ? 5 : 0)
      << (sticker ? QVariant(QVariant::String) : QVariant(text)) // a sticker's text is NULL, as the engine writes it
      << qt.value(4) << 0 << 0 << qt.value(0) << qt.value(1) << qt.value(2) << 0 << none << (sticker ? 1 : 0) << 0
      << none << 0 << 0 << 0 << none << none << 0 << quoteId << none << none << qt.value(5) << none << none << qt.value(3);
    return read(c);
}
