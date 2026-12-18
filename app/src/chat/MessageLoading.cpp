#include "chat/MessageModel.h"

#include "chat/MessageReader.h"
#include "chat/Pins.h"
#include "core/EngineLink.h"
#include "core/dates.h"

#include <bb/utility/i18n/Formatting>

#include <QDateTime>
#include <QDebug>
#include <QTimer>

// Every read of chats.db goes through here: a job is queued (queue), turned into a MessageRequest only when its turn comes (request,
// so it reads from the state of that moment), read by MessageReader on its thread, built into rows a few ms a turn (applyRows) and
// applied in one go (finish). One job at a time per model, in order: an event's reread queued after a page is read after it, so a
// page never brings back an older version of a row. A job of the loaded rows' generation (m_gen) is dropped once they are dropped;
// a jump's (m_seek) once another jump starts. A failed read is not a deletion nor the end of history: it is asked again after a
// pause growing from kRetryMs to kRetryMaxMs.

static const int kPage = MessagePage::kRows;
static const int kPageMin = MessagePage::kDayCut;
static const int kUnreadPages = 4;
static const int kRetryMs = 250;
static const int kRetryMaxMs = 5000;
// The UI thread builds rows (read) this long, then lets the event loop run.
static const int kSliceMs = 4;
// Ids waiting to be read again (reread) beyond this: the loaded range is read again instead (reload).
static const int kDirtyMax = 500;
// Without the chat's metadata by then (chats.db locked or missing), the chat opens at its newest message.
static const int kMetaWaitMs = 1000;
// Lets the page's push reach the system before the first rows take the UI thread.
static const int kFirstLoadMs = 50;
static const int kHistoryMs = 15000;

void MessageModel::startReading()
{
    MessageReader *reader = MessageReader::instance();
    connect(this, SIGNAL(readWanted(MessageRequest)), reader, SLOT(read(MessageRequest)));
    connect(reader, SIGNAL(done(MessageRead)), this, SLOT(onRead(MessageRead)));
    m_retryMs = kRetryMs;
    m_backoff.setSingleShot(true);
    connect(&m_backoff, SIGNAL(timeout()), this, SLOT(dispatch()));
    m_metaWait.setSingleShot(true);
    m_metaWait.setInterval(kMetaWaitMs);
    connect(&m_metaWait, SIGNAL(timeout()), this, SLOT(metaFallback()));
    m_born.start();
    m_metaWait.start();
    Work w;
    w.job = JMeta;
    queue(w);
}

void MessageModel::queue(const Work &w)
{
    Work x = w;
    x.gen = m_gen;
    m_jobs.append(x);
    dispatch();
}

bool MessageModel::waiting(int job) const
{
    foreach (const Work &w, m_jobs) {
        if (w.job == job)
            return true;
    }
    return false;
}

bool MessageModel::queued(int job) const
{
    return (m_reading && m_current.job == job) || waiting(job);
}

// Jobs of the loaded rows lose their meaning when the rows are dropped; a jump's when another starts.
bool MessageModel::stale(const Work &w) const
{
    switch (w.job) {
    case JPage: case JCount: case JNewer: case JJoin: case JWindow:
        return w.gen != m_gen;
    case JScan: case JVerify: case JCatch:
        return w.gen != m_gen || w.a != m_scanGen;
    case JLookup: case JNear: case JCached:
        return w.id != m_seek;
    default:
        return false;
    }
}

void MessageModel::dispatch()
{
    while (!m_reading && !m_backoff.isActive() && !m_jobs.isEmpty()) {
        Work w = m_jobs.takeFirst();
        MessageRequest r;
        if (stale(w) || !request(w, r))
            continue;
        r.owner = quintptr(this);
        r.serial = ++m_serial;
        r.chat = m_chat;
        r.topic = m_topic;
        r.thread = m_thread;
        m_current = w;
        m_reading = true;
        emit readWanted(r);
    }
}

// False: the job has nothing to read any more.
bool MessageModel::request(Work &w, MessageRequest &r)
{
    using namespace MessagePage;
    switch (w.job) {
    case JMeta:
        r.kind = MessageRequest::Meta;
        return true;
    case JTranslate:
        r.kind = MessageRequest::Translate;
        return true;
    case JCounts:
        r.kind = MessageRequest::Counts;
        return !m_thread;
    case JPins:
        r.kind = MessageRequest::Pins;
        r.ids = w.ids;
        return true;
    case JPage:
        olderWhere(r.where, r.args);
        r.limit = kPage;
        r.dayCut = kPageMin;
        r.budget = w.budget;
        return true;
    case JCount:
        if (!m_floorKnown || !m_more || !m_engine || m_loading
            || (!m_historyId.isEmpty() && m_historyAt.isValid() && m_historyAt.elapsed() < kHistoryMs))
            return false;
        r.kind = MessageRequest::Count;
        olderWhere(r.where, r.args);
        r.limit = kPage;
        return true;
    case JWindow:
        if (!m_window)
            return false;
        r.where = "AND CAST(id AS INTEGER) BETWEEN ? AND ?";
        r.args << w.b << w.c;
        r.limit = kPage;
        r.oldestFirst = true;
        return true;
    case JNewer: {
        const Msg *n = m_window ? newestRow() : 0;
        if (!n)
            return false;
        r.where = where(Newer) + " AND CAST(id AS INTEGER) <= ?";
        r.args = args(n->cursor()) << m_top;
        r.limit = kPage;
        r.oldestFirst = true;
        return true;
    }
    case JJoin: {
        if (!m_window)
            return false;
        const Msg *n = newestRow();
        if (n) {
            r.where = where(Newer);
            r.args = args(n->cursor());
        } else {
            r.where = "AND CAST(id AS INTEGER) > ?";
            r.args << m_top;
        }
        r.limit = kPage;
        r.oldestFirst = true;
        r.newest = true;
        return true;
    }
    case JLookup:
        r.kind = MessageRequest::Lookup;
        r.ids << w.id;
        return true;
    case JNear:
        olderWhere(r.where, r.args);
        r.where += where(AtOrNewer);
        r.args << args(w.cursor);
        r.limit = kPage;
        return true;
    case JCached: {
        const Msg *n = newestRow();
        w.b = qMax(m_top, n ? n->rowid : 0);
        r.where = where(AtOrNewer) + " AND CAST(id AS INTEGER) <= ?";
        r.args = args(w.cursor) << w.b;
        r.limit = kPage;
        r.oldestFirst = true;
        return true;
    }
    case JReread:
        w.ids = m_dirtyIds;
        m_dirtyIds.clear();
        m_dirty.clear();
        r.ids = w.ids;
        return !w.ids.isEmpty();
    case JScan:
        r.where = where(m_scan.started ? Newer : AtOrNewer) + where(AtOrOlder);
        r.args = args(m_scan.from) << args(m_scan.to);
        r.limit = kPage;
        r.oldestFirst = true;
        return true;
    case JVerify:
        while (!m_scan.verify.isEmpty() && w.ids.size() < kPage)
            w.ids << m_scan.verify.takeFirst();
        r.ids = w.ids;
        return !w.ids.isEmpty();
    case JCatch: {
        const Msg *n = newestRow();
        if (!n) {
            m_scan = Scan();
            return false;
        }
        r.where = where(Newer);
        r.args = args(n->cursor());
        r.limit = kPage;
        r.oldestFirst = true;
        r.newest = true;
        return true;
    }
    }
    return false;
}

void MessageModel::onRead(const MessageRead &result)
{
    if (result.request.owner != quintptr(this) || !m_reading || result.request.serial != m_serial)
        return;
    m_result = result;
    m_built = 0;
    m_prepared.clear();
    applyRows();
}

// An event's row that this list would not show (older than the loaded rows, past a window's reach) is not built: building asks for
// senders and pictures.
bool MessageModel::wanted(const QVariantList &c) const
{
    const QString id = c.value(1).toString();
    if (m_rowOf.contains(id))
        return true;
    const qint64 rowid = c.value(0).toLongLong();
    const Msg *n = newestRow();
    if (m_window && rowid > (n ? n->rowid : m_top))
        return false;
    const Msg *o = oldestRow();
    return !o || atStart() || rowid >= o->rowid;
}

void MessageModel::applyRows()
{
    if (!m_reading)
        return;
    const bool drop = stale(m_current);
    if (!drop && m_result.ok) {
        QElapsedTimer slice;
        slice.start();
        if (m_built == 0) {
            m_locale = m_region.locale();
            m_clock = bb::utility::i18n::timeFormat(m_locale, bb::utility::i18n::DateFormat::Short);
            m_now = QDateTime::currentDateTime().toTime_t();
        }
        const bool filter = m_current.job == JReread;
        while (m_built < m_result.rows.size()) {
            const QVariantList &c = m_result.rows.at(m_built++);
            if (!filter || wanted(c))
                m_prepared.append(read(c));
            if (slice.elapsed() >= kSliceMs && m_built < m_result.rows.size()) {
                QTimer::singleShot(0, this, SLOT(applyRows()));
                return;
            }
        }
        for (int i = 0; i < m_prepared.size(); ++i)
            placed(m_prepared[i]);
    }
    const Work w = m_current;
    const MessageRead result = m_result;
    const QList<Msg> rows = m_prepared;
    m_result = MessageRead();
    m_prepared.clear();
    m_reading = false;
    if (!drop) {
        if (result.ok)
            m_retryMs = kRetryMs;
        finish(w, result, rows);
    }
    dispatch();
}

// Asked again first, after the pause.
void MessageModel::retry(const Work &w)
{
    m_jobs.prepend(w);
    m_backoff.start(m_retryMs);
    m_retryMs = qMin(kRetryMaxMs, m_retryMs * 2);
}

void MessageModel::finish(const Work &w, const MessageRead &r, const QList<Msg> &rows)
{
    switch (w.job) {
    case JMeta:
        takeMeta(r, m_metaKnown);
        return;
    case JTranslate: {
        const QString now = r.meta.value("translate").toString();
        if (r.ok && now != m_translate)
            translateNow(now);
        return;
    }
    case JCounts:
        if (r.ok) {
            m_mentions = r.meta.value("mentions").toInt();
            m_reactions = r.meta.value("reactions").toInt();
            emit countsRead();
        }
        return;
    case JPins: {
        QVariantList out;
        for (int i = 0; i < w.ids.size(); ++i) {
            const QVariantMap p = r.pins.value(i).toMap();
            QVariantMap pin;
            pin["id"] = w.ids[i];
            pin["preview"] = !r.ok || !p.value("found").toBool() ? QString()
                             : p.value("deleted").toBool() ? tr("This message was deleted")
                                                           : Pins::summary(p.value("kind").toInt(), p.value("text").toString());
            out << pin;
        }
        emit pinsRead(out);
        return;
    }
    case JPage:
        takePage(w, r, rows);
        return;
    case JCount:
        if (r.ok && r.count < kPage)
            askHistory();
        return;
    case JWindow:
        takeWindowRows(w, r, rows);
        return;
    case JNewer:
        if (!r.ok) {
            retry(w);
            return;
        }
        merge(QStringList(), rows, true);
        if (!r.more || rows.last().rowid >= m_top) {
            if (m_newerMore)
                askNewer();
            else
                joinLive();
        }
        return;
    case JJoin:
        if (!r.ok) {
            retry(w);
            return;
        }
        setAsked(m_newerId, QString());
        if (r.more) {
            // More live rows than a page: still a window (the read ceiling, ChatController::markRead) up to chats.db's newest,
            // which loadNewer pages in near the bottom until this runs again.
            m_top = qMax(m_top, r.newestId);
            m_newerMore = false;
            merge(QStringList(), rows, true);
            return;
        }
        m_window = false;
        emit windowChanged();
        merge(QStringList(), rows, true);
        return;
    case JLookup:
        takeLookup(w, r);
        return;
    case JNear:
        if (!r.ok) {
            revealDone(w.id);
        } else if (!r.more) {
            merge(QStringList(), rows, true);
            revealDone(w.id);
        } else {
            Work c = w;
            c.job = JCached;
            queue(c);
        }
        return;
    case JCached:
        if (r.ok)
            cachedWindow(w, r, rows);
        revealDone(w.id);
        return;
    case JReread:
        if (!r.ok) {
            QStringList back = w.ids;
            foreach (const QString &id, m_dirtyIds) {
                if (!back.contains(id))
                    back << id;
            }
            m_dirtyIds = back;
            m_dirty = QSet<QString>::fromList(back);
            Work again;
            again.job = JReread;
            again.gen = m_gen;
            retry(again);
            return;
        }
        merge(w.ids, rows, false);
        return;
    case JScan: case JVerify: case JCatch:
        takeScan(w, r, rows);
        return;
    }
}

// --- opening ---

void MessageModel::metaFallback()
{
    if (m_metaKnown)
        return;
    qDebug() << "chat: no metadata after" << kMetaWaitMs << "ms, opening at the newest";
    takeMeta(MessageRead(), false);
}

// late: the fallback opened the chat already; only the translation and the counts are taken.
void MessageModel::takeMeta(const MessageRead &r, bool late)
{
    const QVariantMap m = r.meta;
    if (r.ok) {
        m_unreadCount = m.value("unread").toInt();
        m_mentions = m.value("mentions").toInt();
        m_reactions = m.value("reactions").toInt();
        const QString tr = m.value("translate").toString();
        if (tr != m_translate) {
            if (late && !m_loading)
                translateNow(tr);
            else {
                m_translate = tr;
                emit translateChanged();
            }
        }
        emit countsRead();
    }
    if (late)
        return;
    m_metaWait.stop();
    if (r.ok) {
        m_unreadId = m.value("unreadId").toString();
        m_openLimit = m.value("openLimit", 50).toInt();
        m_readInbox = m.value("readInbox").toLongLong();
        if (m.value("window").toBool()) {
            m_window = true;
            emit windowChanged();
        }
    }
    m_metaKnown = true;
    emit metaReady();
    QTimer::singleShot(qMax<qint64>(0, kFirstLoadMs - m_born.elapsed()), this, SLOT(loadFirst()));
}

// The page moves first, with a spinner. A chat with unread messages reads back to the first a page at a time (PUnread); the
// spinner stays until it is in.
void MessageModel::loadFirst()
{
    if (m_window) {
        askWindow();
        m_windowGiveUp.start();
        return;
    }
    m_firstAt.start();
    m_holdOlder = !m_unreadId.isEmpty(); // rebuild stops at the divider until the page releases the rest
    m_firstAtNewest = m_unreadId.isEmpty();
    loadPage(PFirst, m_firstAtNewest ? MessagePage::kBudget : 0);
}

void MessageModel::finishFirst(bool atNewest)
{
    if (!m_unreadId.isEmpty() && entryOf(m_unreadId) < 0) {
        m_unreadId.clear();
        m_holdOlder = false;
    }
    if (atNewest && !m_all.isEmpty() && !m_starved) {
        m_restPending = true;
        m_restTimer.start();
    }
    loaded();
    m_edgeSync.start();
    askOlder();
    qDebug() << "chat: first page," << m_all.size() << "messages in" << m_firstAt.elapsed() << "ms"
             << (m_unreadId.isEmpty() ? "" : "(opens at the first unread)");
}

void MessageModel::loaded()
{
    if (m_loading) {
        m_loading = false;
        emit loadingChanged();
    }
    if (!m_heldIds.isEmpty()) {
        const QStringList held = m_heldIds;
        m_heldIds.clear();
        reread(held);
    }
}

// --- pages ---

// One older page at a time: asked again while one is on its way, a page waits for it (force: then it goes), else it is dropped:
// pageIfNearTop looks again once the page is in.
void MessageModel::loadPage(int purpose, int budget, bool force)
{
    if (queued(JPage)) {
        if (force)
            m_pageForce = true;
        return;
    }
    Work w;
    w.job = JPage;
    w.purpose = purpose;
    w.budget = budget;
    queue(w);
}

void MessageModel::takePage(const Work &w, const MessageRead &r, const QList<Msg> &rows)
{
    if (!r.ok) {
        // An opening page that fails opens what is there (nothing) and keeps asking.
        if (w.purpose != PPlain) {
            m_unreadLeft = 0;
            finishFirst(m_firstAtNewest && w.purpose == PFirst);
        }
        Work again = w;
        again.purpose = PPlain;
        retry(again);
        return;
    }
    m_starved = rows.isEmpty();
    m_sought.clear(); // a jump that found nothing to show may find it now
    merge(QStringList(), rows, true);
    askOlder();
    const bool unreadOut = !m_unreadId.isEmpty() && entryOf(m_unreadId) < 0 && !m_starved;
    if (w.purpose == PFirst) {
        if (unreadOut) {
            m_unreadLeft = kUnreadPages;
            loadPage(PUnread);
        } else {
            finishFirst(m_firstAtNewest);
        }
    } else if (w.purpose == PUnread) {
        if (--m_unreadLeft > 0 && unreadOut) {
            loadPage(PUnread);
        } else {
            m_unreadLeft = 0;
            finishFirst(false);
        }
    } else if (m_pageForce) {
        m_pageForce = false;
        loadPage();
    } else {
        pageIfNearTop();
    }
}

void MessageModel::askOlder()
{
    if (!m_floorKnown || !m_more || !m_engine || m_loading || queued(JCount))
        return;
    if (!m_historyId.isEmpty() && m_historyAt.isValid() && m_historyAt.elapsed() < kHistoryMs)
        return;
    Work w;
    w.job = JCount;
    queue(w);
}

// chats.db has less than a page below the loaded rows: the engine fetches the next.
void MessageModel::askHistory()
{
    if (!m_floorKnown || !m_more || !m_engine || m_loading)
        return;
    if (!m_historyId.isEmpty() && m_historyAt.isValid() && m_historyAt.elapsed() < kHistoryMs)
        return;
    QVariantMap ask;
    ask["chat"] = m_chat;
    if (m_topic)
        ask["topic"] = m_topic;
    if (m_thread)
        ask["thread"] = QString::number(m_thread); // a string: ids exceed 2^53
    ask["before"] = QString::number(m_floor);
    ask["limit"] = kPage;
    setAsked(m_historyId, m_engine->requestQuiet("chat.history", ask));
    m_historyAt.start();
}

// --- windows ---

void MessageModel::takeWindow(const QVariantMap &r)
{
    const QString oldest = r["oldest"].toString();
    if (oldest.isEmpty()) {
        leaveWindow();
        return;
    }
    Work w;
    w.job = JWindow;
    w.b = oldest.toLongLong();
    w.c = r["newest"].toString().toLongLong();
    w.more = r["more"].toBool();
    queue(w);
}

// The window's oldest page; the rest a page a turn (loadNewer).
void MessageModel::takeWindowRows(const Work &w, const MessageRead &r, const QList<Msg> &rows)
{
    if (rows.isEmpty()) { // the engine said it wrote them (or chats.db failed): not showing anything would be worse than the newest
        leaveWindow();
        return;
    }
    m_floorKnown = true;
    edgeChanged();
    m_floor = w.b;
    m_top = w.c;
    m_newerMore = w.more;
    m_more = true;
    if (m_jumpWindow.isEmpty()) {
        foreach (const Msg &m, rows) {
            if (!m.data["out"].toBool()) {
                m_unreadId = m.id;
                break;
            }
        }
    }
    m_windowGiveUp.stop();
    m_holdOlder = !m_unreadId.isEmpty();
    merge(QStringList(), rows, true);
    loaded();
    askOlder();
    if (r.more)
        loadNewer();
    else if (m_newerMore)
        askNewer();
    else
        joinLive();
    qDebug() << "chat: window of" << m_all.size() << "messages after" << m_readInbox
             << (m_jumpWindow.isEmpty() ? "" : "(a jump)");
}

// Appended at index 0 like a live message: an end-append never moves the rows on screen.
void MessageModel::loadNewer()
{
    if (!m_window || m_all.isEmpty() || queued(JNewer))
        return;
    Work w;
    w.job = JNewer;
    queue(w);
}

// The window reaches the newest verified message: the live rows past it (merge skipped them) come in, a page; that page being the
// last leaves window mode.
void MessageModel::joinLive()
{
    if (queued(JJoin))
        return;
    Work w;
    w.job = JJoin;
    queue(w);
}

// --- jumps ---

// -1 when the message isn't shown; -2 while chats.db is asked (revealed(id) follows). A message of the verified run in the cache
// (from m_floor up) is read with at most a page: the one older page down to it when it is that near, else a window from the cache at
// it (cachedWindow, no request, so offline too). Any other opens a window at it (openWindowAt) and returns -1 until it is in
// (ChatPage.loaded). A later jump replaces an earlier one.
int MessageModel::reveal(const QString &id)
{
    releaseOlder();
    const int at = entryOf(id);
    if (at >= 0)
        return at;
    if (id == m_jumpWindow || id == m_sought)
        return -1;
    if (id == m_seek)
        return -2;
    if (m_window) {
        openWindowAt(id);
        return -1;
    }
    if (atStart() || m_all.isEmpty())
        return -1;
    m_seek = id;
    Work w;
    w.job = JLookup;
    w.id = id;
    queue(w);
    return -2;
}

void MessageModel::takeLookup(const Work &w, const MessageRead &r)
{
    const MessagePage::Cursor target(r.ts, r.id);
    const Msg *oldest = oldestRow();
    if (!r.ok || (r.found && oldest && !MessagePage::before(target, oldest->cursor()))) {
        revealDone(w.id); // chats.db failed, or within the loaded rows and not shown (hidden)
        return;
    }
    if (r.found && m_floorKnown && target.id >= m_floor) {
        Work n = w;
        n.job = JNear;
        n.cursor = target;
        queue(n);
        return;
    }
    m_seek.clear();
    openWindowAt(w.id);
    emit revealed(w.id);
}

void MessageModel::revealDone(const QString &id)
{
    m_seek.clear();
    if (entryOf(id) < 0)
        m_sought = id;
    emit revealed(id);
}

// The verified run stays (m_floor, m_more), its top is the newest loaded: the window has its first page from the target, newer pages
// near the bottom (loadNewer) and older ones near the top, all from chats.db, then joinLive.
void MessageModel::cachedWindow(const Work &w, const MessageRead &r, const QList<Msg> &rows)
{
    const qint64 floor = m_floor;
    const bool more = m_more;
    m_jumpWindow = w.id;
    dropLoaded();
    m_window = true;
    emit windowChanged();
    m_floorKnown = true;
    edgeChanged();
    m_floor = floor;
    m_top = w.b;
    m_more = more;
    m_newerMore = false;
    merge(QStringList(), rows, true);
    askOlder();
    if (!r.more)
        joinLive();
    qDebug() << "chat: window from the cache at" << w.id << "," << m_all.size() << "messages";
}

// --- events and reloads ---

// Coalesced: ids asked while a reread waits join it. Past kDirtyMax the loaded range is read again instead.
void MessageModel::reread(const QStringList &ids)
{
    foreach (const QString &id, ids) {
        if (!m_dirty.contains(id)) {
            m_dirty.insert(id);
            m_dirtyIds << id;
        }
    }
    if (m_dirtyIds.size() > kDirtyMax) {
        qDebug() << "chat:" << m_dirtyIds.size() << "rows changed at once, reading the loaded range again";
        m_dirty.clear();
        m_dirtyIds.clear();
        reload();
        return;
    }
    if (!m_dirtyIds.isEmpty() && !waiting(JReread)) {
        Work w;
        w.job = JReread;
        queue(w);
    }
}

// Every loaded row read again, a page a turn: the range [from, to] in chats.db's order (the rows there now, new ones added), then the
// loaded ids it didn't meet, by id (deleted, or moved out of the range), then the rows newer than the loaded newest (JCatch). A reload
// during one starts it over. The first page when nothing is loaded.
void MessageModel::reload()
{
    ++m_scanGen;
    m_scan = Scan();
    const Msg *oldest = oldestRow();
    if (!oldest) {
        loadPage();
        return;
    }
    m_scan.on = true;
    m_scan.from = oldest->cursor();
    m_scan.to = newestRow()->cursor();
    foreach (const Msg &m, m_all) {
        if (!isLocal(m.id)) // a local row waits for the engine's own; it is not read again here
            m_scan.unseen.insert(m.id);
    }
    Work w;
    w.job = JScan;
    w.a = m_scanGen;
    queue(w);
}

void MessageModel::takeScan(const Work &w, const MessageRead &r, const QList<Msg> &rows)
{
    if (!r.ok) {
        if (w.job == JVerify)
            m_scan.verify = w.ids + m_scan.verify;
        Work again = w;
        again.ids.clear();
        retry(again);
        return;
    }
    Work next = w;
    next.ids.clear();
    if (w.job == JScan) {
        QStringList asked;
        foreach (const Msg &m, rows) {
            asked << m.id;
            m_scan.unseen.remove(m.id);
        }
        merge(asked, rows, false);
        if (r.more && !rows.isEmpty() && MessagePage::before(m_scan.from, rows.last().cursor())) {
            m_scan.from = rows.last().cursor();
            m_scan.started = true;
            queue(next);
            return;
        }
        if (r.more)
            qWarning() << "chat: reload made no progress, its scan ends";
        foreach (const Msg &m, m_all) {
            if (m_scan.unseen.contains(m.id))
                m_scan.verify << m.id;
        }
        m_scan.unseen.clear();
    } else if (w.job == JVerify) {
        merge(w.ids, rows, false);
    } else {
        // Newer than the loaded newest (sent while the link was down): a page merges as live rows; more opens a window from the loaded
        // rows (the read ceiling stays at the newest loaded) that loadNewer pages to chats.db's newest, then joinLive. With a local row
        // waiting, or no verified floor (takeOpen ignores a window), a page a turn instead.
        const bool window = r.more && m_locals.isEmpty() && m_floorKnown;
        if (window) {
            m_window = true;
            emit windowChanged();
            m_top = qMax(r.newestId, rows.isEmpty() ? 0 : rows.last().rowid);
            m_newerMore = false;
            qDebug() << "chat: more than a page since the newest loaded, a window to the live end";
        }
        merge(QStringList(), rows, window);
        if (!r.more || window)
            m_scan = Scan();
        else
            queue(next);
        return;
    }
    if (!m_scan.verify.isEmpty()) {
        next.job = JVerify;
        queue(next);
    } else if (!m_window) {
        next.job = JCatch;
        queue(next);
    } else {
        m_scan = Scan();
    }
}

// --- the chat's settings and counts ---

void MessageModel::onChats(const QStringList &jids)
{
    if (m_loading || !jids.contains(m_chat) || waiting(JTranslate))
        return;
    Work w;
    w.job = JTranslate;
    queue(w);
}

void MessageModel::translateNow(const QString &language)
{
    m_translate = language;
    emit translateChanged();
    m_askedTr.clear();
    m_toTranslate.clear();
    // Requests still with Telegram are for the language just left: not translating, and a late failure isn't this language's.
    if (!m_translating.isEmpty()) {
        m_translating.clear();
        emit translatingChanged();
    }
    m_retries = 0;
    m_retry.stop();
    reload();
}

void MessageModel::askCounts()
{
    if (m_thread || waiting(JCounts))
        return;
    Work w;
    w.job = JCounts;
    queue(w);
}

void MessageModel::askPins(const QStringList &ids)
{
    Work w;
    w.job = JPins;
    w.ids = ids;
    queue(w);
}
