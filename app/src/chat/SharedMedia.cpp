#include "chat/SharedMedia.h"

#include "chat/SharedRows.h"
#include "core/EngineLink.h"
#include "media/PreviewMaker.h"

#include <bb/cascades/Image>
#include <bb/system/Clipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QTimer>
#include <QUrl>

static const int kTurnMs = 12; // a page's read gives the event loop a turn after about this long

SharedMedia::SharedMedia(QObject *parent)
    : QObject(parent)
    , m_model(new bb::cascades::ArrayDataModel(this))
    , m_reading(false)
    , m_readMs(0)
    , m_readRows(0)
    , m_listMs(0)
    , m_turns(0)
    , m_newest(0)
    , m_done(true)
    , m_failed(false)
    , m_wasEmpty(true)
    , m_region(bb::system::LocaleType::Region)
{
    connect(PreviewMaker::instance(), SIGNAL(ready(QStringList)), this, SLOT(onPreviews(QStringList)));
    for (int i = 0; i < 5; i++)
        m_stageNs[i] = 0;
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
    m_listMs = 0;
    m_turns = 0;
    for (int i = 0; i < 5; i++)
        m_stageNs[i] = 0;
    readSome();
}

// A page's rows a few at a time, the event loop in between: fifty read at once held the UI thread (a 1.4 s stall in the Classic's
// log when the first page came), and the list could not scroll meanwhile; six a turn still stuttered (90 ms a turn). A turn reads
// until it has had about a frame. loading() stays true until the last.
void SharedMedia::readSome()
{
    if (!m_reading)
        return; // a turn queued before open() changed the tab
    QElapsedTimer took;
    took.start();
    QVariantList page;
    while (!m_toRead.isEmpty() && (page.isEmpty() || took.elapsed() < kTurnMs)) {
        const QString rowId = m_toRead.takeFirst();
        if (m_held.contains(rowId))
            continue;
        const QVariantList rows = items(rowId);
        if (rows.isEmpty())
            continue;
        hold(rowId);
        page += rows;
    }
    const qint64 rowsMs = took.elapsed();
    if (!page.isEmpty())
        m_model->append(page);
    m_readMs += rowsMs;
    m_listMs += took.elapsed() - rowsMs;
    m_turns++;
    m_readRows += page.size();
    if (!m_toRead.isEmpty()) {
        QTimer::singleShot(0, this, SLOT(readSome()));
        return;
    }
    m_reading = false;
    qDebug("shared: %d rows of %s in %d turns: rows %lld ms (query %lld, json %lld, files %lld, fill %lld, tile %lld), into the "
           "list %lld ms", m_readRows, qPrintable(m_tab), m_turns, m_readMs, m_stageNs[0] / 1000000, m_stageNs[1] / 1000000,
           m_stageNs[2] / 1000000, m_stageNs[3] / 1000000, m_stageNs[4] / 1000000, m_listMs);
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
    QElapsedTimer took;
    took.start();
    int held = 0;
    foreach (const QString &id, ids) {
        if (!m_held.contains(id))
            continue;
        held++;
        if (!setTile(id))
            refresh(id);
    }
    if (took.elapsed() > 30)
        qDebug("shared: %d of %d tiles redrawn in %lld ms", held, ids.size(), took.elapsed());
}

// A grid tile's small picture is made: only its picture changes. Reading the row again for it cost 15 ms a tile on the Classic, three
// a batch, while the page was being scrolled. False when it is not that: the row is read again.
bool SharedMedia::setTile(const QString &id)
{
    int first, n;
    if (!run(id, first, n) || n != 1)
        return false;
    QVariantMap item = m_model->value(first).toMap();
    const QString file = item.take("tileFile").toString();
    if (file.isEmpty() || !QFile::exists(file))
        return false;
    item["thumb"] = QVariant::fromValue(bb::cascades::Image(QUrl::fromLocalFile(file)));
    item["hasThumb"] = true;
    m_model->replace(first, item);
    return true;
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

void SharedMedia::copy(const QString &text)
{
    bb::system::Clipboard clipboard;
    clipboard.clear();
    clipboard.insert("text/plain", text.toUtf8());
}
