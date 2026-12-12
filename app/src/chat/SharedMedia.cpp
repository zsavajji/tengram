#include "chat/SharedMedia.h"

#include "chat/MessageKinds.h"
#include "chat/Pins.h"
#include "chat/SharedRows.h"
#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "media/MediaData.h"
#include "media/PreviewMaker.h"

#include <bb/cascades/Image>
#include <bb/system/Clipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>
#include <QUrl>

// MessageModel's read-only connection.
static const char *const kDb = "chats";

SharedMedia::SharedMedia(QObject *parent)
    : QObject(parent)
    , m_model(new bb::cascades::ArrayDataModel(this))
    , m_reading(false)
    , m_readMs(0)
    , m_readRows(0)
    , m_newest(0)
    , m_done(true)
    , m_failed(false)
    , m_wasEmpty(true)
    , m_region(bb::system::LocaleType::Region)
{
    connect(PreviewMaker::instance(), SIGNAL(ready(QStringList)), this, SLOT(onPreviews(QStringList)));
    m_headTimer.setSingleShot(true);
    m_headTimer.setInterval(400);
    connect(&m_headTimer, SIGNAL(timeout()), this, SLOT(askHead()));
}

QObject *SharedMedia::link() const
{
    return m_engine;
}

void SharedMedia::setLink(QObject *link)
{
    m_engine = qobject_cast<EngineLink *>(link);
    if (m_engine) {
        connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
                SLOT(onReplied(QString, QString, QVariant)));
        connect(m_engine, SIGNAL(failed(QString, QString, QString)), this, SLOT(onFailed(QString, QString, QString)));
        connect(m_engine, SIGNAL(msgsChanged(QString, QStringList)), this, SLOT(onMsgs(QString, QStringList)));
    }
}

void SharedMedia::count(const QString &chat)
{
    // The same chat asked again keeps its counts until the new ones come: the tabs must not vanish for a moment.
    if (chat != m_countChat && !m_counts.isEmpty()) {
        m_counts.clear();
        emit countsChanged();
    }
    m_countChat = chat;
    if (!m_engine || chat.isEmpty())
        return;
    QVariantMap args;
    args["chat"] = chat;
    m_countId = m_engine->requestQuiet("shared.counts", args);
}

// A request that went out is told apart by its id: an older page's reply, after open(), is stale.
void SharedMedia::ask()
{
    QVariantMap args;
    args["chat"] = m_chat;
    args["tab"] = m_tab;
    if (!m_next.isEmpty())
        args["before"] = m_next;
    m_listId = m_engine ? m_engine->requestQuiet("shared.list", args) : QString();
    m_failed = m_listId.isEmpty();
    emit loadingChanged();
}

void SharedMedia::open(const QString &chat, const QString &tab)
{
    m_chat = chat;
    m_tab = tab;
    m_next.clear();
    m_toRead.clear();
    m_reading = false;
    m_held.clear();
    m_headId.clear();
    m_fresh.clear();
    m_headTimer.stop();
    m_newest = 0;
    m_done = false;
    m_model->clear();
    checkEmpty();
    ask();
}

void SharedMedia::more()
{
    if (m_done || loading() || m_chat.isEmpty())
        return;
    ask();
}

void SharedMedia::checkEmpty()
{
    if (empty() != m_wasEmpty) {
        m_wasEmpty = empty();
        emit emptyChanged();
    }
}

void SharedMedia::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    if (cmd == "voice.play") {
        emit voiceReady(id, result.toMap()["path"].toString());
        return;
    }
    if (id.isEmpty())
        return;
    if (id == m_countId) {
        m_countId.clear();
        const QVariantMap answer = result.toMap();
        QVariantMap counts;
        foreach (const QString &key, answer.keys())
            counts[key] = answer.value(key).toInt();
        if (counts != m_counts) {
            m_counts = counts;
            emit countsChanged();
        }
        return;
    }
    if (id == m_headId) {
        m_headId.clear();
        mergeHead(result.toMap().value("ids").toStringList(), result.toMap().value("next").toString());
        return;
    }
    if (id != m_listId)
        return;
    m_listId.clear();
    const QVariantMap answer = result.toMap();
    m_toRead = answer.value("ids").toStringList();
    m_readNext = answer.value("next").toString();
    m_reading = true;
    m_readMs = 0;
    m_readRows = 0;
    readSome();
}

// A page's rows a few at a time, the event loop in between: fifty read at once held the UI thread (a 1.4 s stall in the Classic's
// log when the first page came), and the list could not scroll meanwhile. loading() stays true until the last.
void SharedMedia::readSome()
{
    if (!m_reading)
        return; // a turn queued before open() changed the tab
    QElapsedTimer took;
    took.start();
    QVariantList page;
    for (int n = 0; n < 6 && !m_toRead.isEmpty(); n++) {
        const QString rowId = m_toRead.takeFirst();
        if (m_held.contains(rowId))
            continue;
        const QVariantList rows = items(rowId);
        if (rows.isEmpty())
            continue;
        hold(rowId);
        page += rows;
    }
    if (!page.isEmpty())
        m_model->append(page);
    m_readMs += took.elapsed();
    m_readRows += page.size();
    if (!m_toRead.isEmpty()) {
        QTimer::singleShot(0, this, SLOT(readSome()));
        return;
    }
    m_reading = false;
    qDebug("shared: %d rows of %s read in %lld ms", m_readRows, qPrintable(m_tab), m_readMs);
    m_fresh.subtract(m_held);
    if (m_fresh.isEmpty())
        m_headTimer.stop();
    m_next = m_readNext;
    m_done = m_next.isEmpty();
    emit loadingChanged();
    checkEmpty();
}

void SharedMedia::onFailed(const QString &id, const QString &, const QString &)
{
    if (id.isEmpty())
        return;
    if (id == m_countId) {
        m_countId.clear();
    } else if (id == m_listId) {
        m_listId.clear();
        m_failed = true;
        emit loadingChanged();
    }
}

void SharedMedia::onMsgs(const QString &chat, const QStringList &ids)
{
    if (chat != m_chat)
        return;
    foreach (const QString &id, ids) {
        if (m_held.contains(id))
            refresh(id);
        else if (id.toLongLong() > m_newest)
            m_fresh.insert(id);
    }
    if (!m_fresh.isEmpty())
        m_headTimer.start();
}

void SharedMedia::hold(const QString &id)
{
    m_held.insert(id);
    m_newest = qMax(m_newest, id.toLongLong());
}

void SharedMedia::recount()
{
    if (!m_countChat.isEmpty())
        count(m_countChat);
}

// The first page again, quietly: no spinner, and a failure is dropped (the next new message asks again). Not while a page is on its
// way: a first page's own reply judges the ids, and a later page's is waited for.
void SharedMedia::askHead()
{
    if (m_fresh.isEmpty() || m_chat.isEmpty() || !m_engine)
        return;
    if (loading()) {
        m_headTimer.start();
        return;
    }
    QVariantMap args;
    args["chat"] = m_chat;
    args["tab"] = m_tab;
    m_sent = m_fresh;
    m_headId = m_engine->requestQuiet("shared.list", args);
}

// The page's new ids go among the held ones where withHead says; a whole page of new ones with more behind it means a gap, and the
// list starts again from its first page.
void SharedMedia::mergeHead(const QStringList &ids, const QString &next)
{
    m_fresh.subtract(m_sent); // every one of them was judged by this page: in the tab or not
    m_fresh.subtract(m_held);
    if (m_fresh.isEmpty())
        m_headTimer.stop();
    bool any = false;
    foreach (const QString &id, ids)
        any = any || m_held.contains(id);
    if (!empty() && !any && !next.isEmpty()) {
        open(m_chat, m_tab);
        return;
    }
    // One pass over the model: its ids in order and how many items each has (a message of several links has several).
    QStringList order;
    QHash<QString, int> length;
    for (int i = 0; i < m_model->size(); i++) {
        const QString id = m_model->value(i).toMap().value("id").toString();
        if (++length[id] == 1)
            order << id;
    }
    int at = 0;
    bool added = false;
    foreach (const QString &id, SharedRows::withHead(order, ids)) {
        if (length.contains(id)) {
            at += length.value(id);
            continue;
        }
        const QVariantList rows = items(id);
        for (int k = 0; k < rows.size(); k++)
            m_model->insert(at + k, rows.at(k));
        if (!rows.isEmpty()) {
            at += rows.size();
            hold(id);
            added = true;
        }
    }
    checkEmpty();
    if (added)
        recount();
}

// ponytail: the batch carries no chat, so another chat's row with a held id is read again too (harmless: it reads our chat's row).
void SharedMedia::onPreviews(const QStringList &ids)
{
    foreach (const QString &id, ids)
        refresh(id);
}

void SharedMedia::refresh(const QString &id)
{
    if (!m_held.contains(id))
        return;
    int first, n;
    if (!run(id, first, n)) {
        m_held.remove(id);
        return;
    }
    const QVariantList now = items(id);
    int k;
    if (now.size() == n) {
        for (k = 0; k < n; k++)
            m_model->replace(first + k, now.at(k));
        return;
    }
    for (k = 0; k < n; k++)
        m_model->removeAt(first);
    for (k = 0; k < now.size(); k++)
        m_model->insert(first + k, now.at(k));
    checkEmpty();
    if (now.isEmpty()) {
        m_held.remove(id);
        recount(); // a deleted message
    }
}

// ponytail: a linear scan for the id's run; fine for a few thousand items, index the ids if a chat's list ever grows past that.
bool SharedMedia::run(const QString &id, int &first, int &n) const
{
    first = -1;
    n = 0;
    for (int i = 0; i < m_model->size(); i++) {
        if (m_model->value(i).toMap().value("id").toString() == id) {
            if (first < 0)
                first = i;
            n++;
        } else if (first >= 0) {
            break;
        }
    }
    return first >= 0;
}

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
    const QVariantMap extra = MessageKinds::parse(q.value(13).toString());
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
    if (filled && grid) {
        item["path"] = path;
        const QString source = kind == 1 && mediaState == 2 && !path.isEmpty() ? path : previewPath;
        const QString small = source.isEmpty() || spoiler ? QString() : MediaData::tile(id, source);
        if (!small.isEmpty()) {
            item["thumb"] = QVariant::fromValue(bb::cascades::Image(QUrl::fromLocalFile(small)));
            item["hasThumb"] = true;
        }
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

void SharedMedia::copy(const QString &text)
{
    bb::system::Clipboard clipboard;
    clipboard.clear();
    clipboard.insert("text/plain", text.toUtf8());
}
