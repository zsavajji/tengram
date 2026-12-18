#include "chat/MessageModel.h"

#include "chat/Albums.h"
#include "chat/VisibleMentions.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "media/PreviewMaker.h"
#include "settings/Settings.h"
#include "core/colors.h"
#include "core/dates.h"

#include <bb/cascades/Image>
#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>
#include <QtConcurrentRun>
#include <QUrl>
#include <QHash>
#include <QLocale>
#include <QSet>

using namespace bb::cascades;
using namespace bb::utility::i18n;

void MessageModel::dropLoaded()
{
    const bool had = !m_entries.isEmpty();
    m_windowGiveUp.stop();
    m_restPending = false;
    m_restTimer.stop();
    setAsked(m_newerId, QString());
    m_newerMore = false;
    m_unreadId.clear();
    m_holdOlder = false;
    if (m_floorKnown) {
        m_floorKnown = false;
        edgeChanged();
    }
    m_floor = 0;
    m_top = 0;
    m_more = false;
    m_starved = false;
    setAsked(m_historyId, QString()); // requests of the window's floor: their replies must not set the new one
    m_bridgeId.clear();
    // The reads queued for the rows dropped lose their meaning (stale); a reread's ids stay (their rows are filtered as they come).
    ++m_gen;
    ++m_scanGen;
    m_unreadLeft = 0;
    m_pageForce = false;
    m_scan = Scan();
    m_sought.clear();
    m_all.clear();
    rebuild();
    if (had)
        emit itemsChanged(DataModelChangeType::Init);
}

void MessageModel::leaveWindow()
{
    const bool wasLoading = m_loading;
    m_window = false;
    emit windowChanged();
    dropLoaded();
    // Loading (a window that never came): the spinner stays until the newest page is in (finishFirst).
    if (wasLoading) {
        m_firstAt.start();
        m_firstAtNewest = true;
        loadPage(PFirst, MessagePage::kBudget);
    } else {
        loadPage();
    }
    emit wantOpen();
}

// Out of reach of the loaded rows and the cache: chat.newer verifies a page from the message; the spinner stays until it
// answers (ChatPage.loaded).
void MessageModel::openWindowAt(const QString &id)
{
    m_jumpWindow = id;
    dropLoaded();
    m_window = true;
    emit windowChanged();
    // One server id back, not id - 1: TDLib ids keep a type in their low 20 bits and id - 1 is no valid id.
    m_readInbox = id.toLongLong() - (Q_INT64_C(1) << 20);
    if (!m_loading) {
        m_loading = true;
        emit loadingChanged();
    }
    askWindow();
    m_windowGiveUp.start();
    qDebug() << "chat: window at" << id;
}

void MessageModel::releaseOlder()
{
    if (!m_holdOlder)
        return;
    const QStringList old = keys();
    m_holdOlder = false;
    m_edgeSync.start();
    refresh(old, QSet<QString>());
    qDebug() << "chat: older rows released," << old.size() << "->" << m_entries.size() << "entries";
}

void MessageModel::toLiveEnd()
{
    m_jumpWindow.clear();
    if (m_window)
        leaveWindow();
}

QStringList MessageModel::visibleMentions(int first, float height, bool atEnd, const QHash<QString, float> &heights) const
{
    return VisibleMentions::find(m_entries, m_all, first, height, atEnd, heights);
}

// Headers and the divider walk up, an album gives its newest member, a local row is walked past. "" when none.
QString MessageModel::shownUpTo(int first) const
{
    for (int i = qMax(first, 0); i < m_entries.size(); ++i) {
        const Entry &e = m_entries[i];
        if (e.msg < 0)
            continue;
        const QString id = e.members.isEmpty() ? m_all[e.msg].id : m_all[e.members.last()].id;
        if (!isLocal(id))
            return id;
    }
    return QString();
}

void MessageModel::unspoil(const QString &id)
{
    m_revealed.insert(id);
    onMsgs(m_chat, QStringList(id));
}

void MessageModel::onPreviews(const QStringList &ids)
{
    foreach (const QString &id, ids) {
        if (!id.startsWith("round:"))
            continue;
        const QString path = id.mid(6);
        for (int i = 0; i < m_entries.size(); ++i) {
            const Entry &e = m_entries[i];
            if (e.msg < 0 || !(e.showTile || e.showTail))
                continue;
            const QVariantMap &d = m_all[e.msg].data;
            const QHash<QString, Sender>::const_iterator it = m_senders.constFind(d.value("senderId").toString());
            const QString shown = it != m_senders.constEnd() && !it->photo.isEmpty() ? it->photo
                                                                                    : d.value("senderPhoto").toString();
            if (shown == path) {
                emit itemUpdated(QVariantList() << i);
            }
        }
    }
}

void MessageModel::askNeed(Msg &m)
{
    const MediaData::Need &n = m.need;
    if (n.job < 0 || m_waiting.value(n.target).contains(m.id))
        return;
    m_waiting[n.target].insert(m.id);
    if (n.job == PreviewMaker::BlurPicture)
        PreviewMaker::instance()->wantBlur(m.id, n.source, n.bytes, n.target);
    else
        PreviewMaker::instance()->want(m.id, PreviewMaker::Job(n.job), n.source, n.target);
}

// A picture file is made (or can't be): only the rows that wait for that very file take it, in place, and their entries are redrawn
// once; no row is read again. A row read again since (another file, revealed, gone) is passed by.
void MessageModel::onMade(const QStringList &targets, const QStringList &failed)
{
    PreviewMaker *maker = PreviewMaker::instance();
    QSet<int> touched;
    for (int f = 0; f < 2; ++f) {
        const QStringList &list = f == 0 ? targets : failed;
        foreach (const QString &target, list) {
            if (!m_waiting.contains(target))
                continue;
            foreach (const QString &id, m_waiting.take(target)) {
                const int i = m_rowOf.value(id, -1);
                if (i < 0 || m_all[i].need.target != target)
                    continue;
                Msg &m = m_all[i];
                const int job = m.need.job;
                m.need = MediaData::Need();
                if (f == 0) {
                    m.data["thumb"] = QVariant::fromValue(Image(QUrl::fromLocalFile(target)));
                    m.data["hasThumb"] = true;
                    const QVariantMap info = maker->info(target);
                    if (job == PreviewMaker::StickerPicture)
                        m.data["tgs"] = info.value("tgs").toBool();
                    const int w = info.value("width").toInt(), h = info.value("height").toInt();
                    if (job == PreviewMaker::PhotoPreview && w > 0 && h > 0 && m.data.value("ratio").toDouble() == 0.75)
                        m.data["ratio"] = double(h) / w;
                } else if (job == PreviewMaker::StickerPicture) {
                    m.data["stickerFailed"] = true;
                } else {
                    continue; // a photo keeps its inline thumbnail, a covered one its plain box
                }
                touched.insert(m_entryOf.value(id, -1));
            }
        }
    }
    touched.remove(-1);
    foreach (int at, touched)
        emit itemUpdated(QVariantList() << at);
}

// While loading (a first page read a turn at a time, a window on its way) the ids wait for loaded().
void MessageModel::onMsgs(const QString &chat, const QStringList &ids)
{
    if (chat != m_chat)
        return;
    foreach (const QString &id, ids) {
        foreach (const QString &path, m_goneOf.take(id))
            m_there.remove(path);
    }
    if (m_loading) {
        foreach (const QString &id, ids) {
            if (!m_heldIds.contains(id))
                m_heldIds << id;
        }
        return;
    }
    reread(ids);
}

// A worker (QtConcurrent) runs this: QFile only.
static QHash<QString, bool> filesThere(const QStringList &paths)
{
    QHash<QString, bool> there;
    foreach (const QString &path, paths)
        there.insert(path, QFile::exists(path));
    return there;
}

// As the worker found it, else taken as there and queued: the worker has the row read again if it isn't (onFilesChecked).
bool MessageModel::fileThere(const QString &path, const QString &id)
{
    const QHash<QString, bool>::const_iterator known = m_there.constFind(path);
    if (known != m_there.constEnd()) {
        if (!known.value() && !m_goneOf.value(id).contains(path))
            m_goneOf[id] << path;
        return known.value();
    }
    QStringList &rows = m_checking.contains(path) ? m_checking[path] : m_toCheck[path];
    if (!rows.contains(id))
        rows << id;
    if (!m_checkSoon.isActive() && m_checker->isFinished())
        m_checkSoon.start();
    return true;
}

void MessageModel::checkFiles()
{
    if (m_toCheck.isEmpty() || !m_checker->isFinished())
        return;
    m_checking = m_toCheck;
    m_toCheck.clear();
    m_checker->setFuture(QtConcurrent::run(filesThere, QStringList(m_checking.keys())));
}

void MessageModel::onFilesChecked()
{
    const QHash<QString, bool> there = m_checker->result();
    QStringList again;
    for (QHash<QString, bool>::const_iterator i = there.constBegin(); i != there.constEnd(); ++i) {
        m_there.insert(i.key(), i.value());
        if (i.value())
            continue;
        foreach (const QString &id, m_checking.value(i.key())) {
            if (!m_goneOf.value(id).contains(i.key()))
                m_goneOf[id] << i.key();
            if (!again.contains(id))
                again << id;
        }
    }
    m_checking.clear();
    if (!m_toCheck.isEmpty())
        m_checkSoon.start();
    if (!again.isEmpty())
        reread(again);
}

// Events sent while the link was down are lost: read everything from the oldest loaded message on, not the newest N, which
// would push loaded ones out.
void MessageModel::onConnected()
{
    if (!m_engine || !m_engine->connected())
        return;
    dropLocals();
    // The window's first request went out before the engine was there or died with its restart: ask again.
    if (m_window && !m_floorKnown) {
        if (m_newerAt.isValid())
            askWindow();
        return;
    }
    if (m_loading)
        return;
    m_asked.clear(); // a fetch the engine lost with its restart is asked again
    m_askedMaps.clear();
    m_stickerAsks.clear();
    m_stickerFailed.clear();
    m_refetch.clear();
    setAsked(m_historyId, QString());
    m_bridgeId.clear();
    setAsked(m_newerId, QString());
    m_senderAsks.clear();
    m_sendersAsked = QSet<QString>::fromList(m_senders.keys());
    m_askedTr.clear();
    m_toTranslate.clear();
    if (!m_translating.isEmpty()) {
        m_translating.clear();
        emit translatingChanged();
    }
    m_retries = 0;
    m_retry.stop();
    const bool had = !m_all.isEmpty();
    reload();
    if (had && m_window) {
        askOlder();
        askNewer();
    }
}

void MessageModel::onFailed(const QString &id, const QString &cmd, const QString &code)
{
    // The window's first chat.newer failed: opening at the newest now beats the spinner until giveUp. Not for no_engine:
    // onConnected asks again.
    if (!m_newerId.isEmpty() && id == m_newerId) {
        setAsked(m_newerId, QString());
        if (m_window && !m_floorKnown && code != "no_engine") {
            qDebug() << "chat: the window's chat.newer failed (" << code << "), opening at the newest";
            leaveWindow();
        }
        return;
    }
    if (m_stickerAsks.contains(id)) {
        const QString msg = m_stickerAsks.take(id);
        if (code != "no_engine") {
            m_stickerFailed.insert(msg);
            reread(QStringList(msg));
        }
        return;
    }
    if (cmd != "msg.translate" || !m_translating.contains(id))
        return;
    foreach (const QString &m, m_translating.take(id))
        m_askedTr.remove(m);
    if (m_translating.isEmpty())
        emit translatingChanged();
    emit translateStalled(code);
    // ponytail: a fixed 60 s, 5 times; after the fifth the next page or reconnect asks again.
    if ((code == "rate_limited" || code == "offline" || code == "no_engine") && m_retries < 5 && !m_retry.isActive())
        m_retry.start(60000);
}

void MessageModel::retryTranslate()
{
    if (m_loading || !m_engine || !m_engine->connected())
        return;
    ++m_retries;
    reload();
}

QVariantMap MessageModel::rowOf(const QString &id)
{
    const int entry = entryOf(id);
    return entry < 0 ? QVariantMap() : data(QVariantList() << entry).toMap();
}
