#include "chat/SharedMedia.h"

#include "chat/MessageKinds.h"
#include "chat/Pins.h"
#include "chat/SharedRows.h"
#include "core/ChatsDb.h"
#include "media/MediaData.h"

#include <bb/cascades/Image>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUrl>

// SharedMedia's rows read from chats.db: one message is one item, or one a link for the Links tab.

// MessageModel's read-only connection, as SharedMedia.cpp names it.
static const char *const kDb = "chats";

static QString join(const QStringList &parts)
{
    QStringList kept;
    foreach (const QString &part, parts) {
        if (!part.isEmpty())
            kept << part;
    }
    return kept.join(QString::fromUtf8(" · "));
}

QVariantList SharedMedia::items(const QString &id)
{
    QVariantList out;
    // ponytail: where a row's time goes, for ui.log (the grid stuttered at 16 ms a row on the Classic); drop when it is smooth.
    QElapsedTimer stage;
    stage.start();
    QSqlDatabase db = ChatsDb::open(kDb);
    if (!db.isOpen())
        return out;
    QSqlQuery q(db);
    q.prepare("SELECT id, ts, out, sender_name, kind, text, duration, media_state, thumb, width, height, size, path, extra, topic "
              "FROM messages WHERE chat = ? AND id = ?");
    q.addBindValue(m_chat);
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return out;
    const int kind = q.value(4).toInt();
    const QString text = q.value(5).toString();
    const int duration = q.value(6).toInt();
    m_stageNs[0] += stage.nsecsElapsed();
    stage.start();
    const QVariantMap extra = MessageKinds::parse(q.value(13).toString());
    m_stageNs[1] += stage.nsecsElapsed();
    stage.start();
    // As MessageRows reads a row: a file the cap or "Clear media" deleted is not here, and a missing preview is none.
    int mediaState = q.value(7).toInt();
    QString path = q.value(12).toString();
    if (mediaState == 2 && !QFile::exists(path)) {
        mediaState = 1;
        path.clear();
    }
    QString previewPath = extra.value("preview").toString();
    if (!previewPath.isEmpty() && !QFile::exists(previewPath))
        previewPath.clear();
    m_stageNs[2] += stage.nsecsElapsed();
    stage.start();
    // Nothing is fetched for the grid (the user, 2026-12-12: asking a display-size picture for every tile made it slow to scroll): a
    // tile shows a small copy of the picture that is already here (MediaData::tile, made once on a worker), else Telegram's tiny
    // inline thumbnail until a tap fetches the file. fill() gets no file for the grid: it would show and make the 640 px preview.
    const bool grid = m_tab == "media";
    const bool spoiler = extra.value("spoiler").toBool();

    QVariantMap item;
    const QLocale locale = m_region.locale();
    const bool filled = MediaData::fill(item, id, kind, text, q.value(8).toByteArray(), q.value(9).toInt(), q.value(10).toInt(),
                                        q.value(11).toLongLong(), duration, mediaState, grid ? QString() : path,
                                        grid ? QString() : previewPath, locale, spoiler);
    m_stageNs[3] += stage.nsecsElapsed();
    stage.start();
    if (filled && grid) {
        item["path"] = path;
        const QString source = kind == 1 && mediaState == 2 && !path.isEmpty() ? path : previewPath;
        const QString small = source.isEmpty() || spoiler ? QString() : MediaData::tile(id, source);
        if (!small.isEmpty()) {
            item["thumb"] = QVariant::fromValue(bb::cascades::Image(QUrl::fromLocalFile(small)));
            item["hasThumb"] = true;
        } else if (!source.isEmpty() && !spoiler) {
            item["tileFile"] = MediaData::tileFile(source); // being made: setTile() puts it in
        }
        m_stageNs[4] += stage.nsecsElapsed();
    }
    if (!filled) {
        item["thumb"] = QVariant::fromValue(bb::cascades::Image());
        item["hasThumb"] = false;
        item["ratio"] = 0.75;
        item["mediaState"] = mediaState;
        item["path"] = path;
        item["sizeText"] = QString();
        item["durationText"] = QString();
    }
    item["id"] = id;
    item["topic"] = q.value(14).toInt();
    item["kind"] = kind;
    item["url"] = QString();
    item["gif"] = extra.value("gif").toBool();
    item["round"] = false;
    item["title"] = QString();
    item["detail"] = QString();

    const QString date = locale.toString(QDateTime::fromTime_t(q.value(1).toUInt()).date(), QLocale::ShortFormat);
    const QString who = q.value(2).toInt() != 0 ? QCoreApplication::translate("ChatController", "You")
                                                : q.value(3).toString();
    const QString size = item["sizeText"].toString();
    const QString length = duration > 0 ? MediaData::clock(duration) : QString();
    if (m_tab == "media") {
        item["media"] = kind == 2 ? "video" : "photo";
    } else if (m_tab == "files") {
        item["media"] = "doc";
        item["title"] = text.isEmpty() ? MediaData::kindName(4) : text;
        item["detail"] = join(QStringList() << size << date << who);
    } else if (m_tab == "music") {
        QString title = extra.value("title").toString();
        if (title.isEmpty())
            title = extra.value("name").toString();
        item["media"] = "audio";
        item["title"] = title.isEmpty() ? MediaData::kindName(8) : title;
        item["detail"] = join(QStringList() << extra.value("performer").toString() << length << size << date);
    } else if (m_tab == "voice") {
        item["media"] = kind == 3 ? "voice" : "video";
        item["round"] = kind == 2;
        item["title"] = !who.isEmpty() ? who
                        : kind == 3 ? QCoreApplication::translate("Pins", "Voice message")
                                    : QCoreApplication::translate("SharedMedia", "Video message");
        item["detail"] = join(QStringList() << length << date);
    } else {
        item["media"] = "link";
        const QStringList links = SharedRows::links(kind == 4 || kind == 8 ? extra.value("caption").toString() : text, extra);
        if (links.isEmpty()) {
            item["title"] = Pins::summary(kind, text);
            item["detail"] = date;
            out << item;
        }
        for (int i = 0; i < links.size(); i++) {
            QVariantMap one = item;
            // A document's or an audio file's title is its own, not a link preview's.
            const QString title = kind == 4 || kind == 8 ? QString() : extra.value("title").toString();
            one["url"] = links.at(i);
            one["detail"] = links.at(i);
            one["title"] = i == 0 && !title.isEmpty() ? title : SharedRows::host(links.at(i));
            out << one;
        }
        return out;
    }
    out << item;
    return out;
}

QString SharedMedia::topicName(const QString &chat, int topic) const
{
    QSqlDatabase db = ChatsDb::open(kDb);
    if (!db.isOpen())
        return QString();
    QSqlQuery q(db);
    q.prepare("SELECT name FROM topics WHERE chat = ? AND topic = ?");
    q.addBindValue(chat);
    q.addBindValue(topic);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}
