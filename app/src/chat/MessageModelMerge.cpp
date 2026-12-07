#include "chat/MessageModel.h"

#include "chat/Albums.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "media/PreviewMaker.h"
#include "settings/Settings.h"
#include "core/colors.h"
#include "core/dates.h"

#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>
#include <QtConcurrentRun>
#include <QHash>
#include <QLocale>
#include <QSet>

using namespace bb::cascades;
using namespace bb::utility::i18n;

// Longer than this without the engine's row is a lost request: the local row goes.
static const qint64 kLocalMs = 15000;

// An Image can't be compared, so a row with a picture is never the same; empty Images are skipped, a voice note's wave is
// told by waveData.
static bool sameCard(const QVariantMap &a, const QVariantMap &b)
{
    if (a.size() != b.size() || a.value("hasThumb").toBool() || a.value("hasLinkThumb").toBool()
        || a.value("hasQuoteThumb").toBool())
        return false;
    QVariantMap::const_iterator i = a.constBegin(), j = b.constBegin();
    for (; i != a.constEnd(); ++i, ++j) {
        const QString &key = i.key();
        if (key != j.key())
            return false;
        if (key == "thumb" || key == "linkThumb" || key == "quoteThumb" || key == "wave")
            continue;
        if (i.value() != j.value())
            return false;
    }
    return true;
}

void MessageModel::keepPlace(Msg &m, const Msg &old)
{
    const QPair<qint64, int> at = m_place.contains(old.id) ? m_place.value(old.id) : qMakePair(old.ts, old.day);
    m.ts = at.first;
    m.day = at.second;
    m_place.insert(m.id, at);
}

void MessageModel::placed(Msg &m) const
{
    if (m_place.contains(m.id)) {
        const QPair<qint64, int> at = m_place.value(m.id);
        m.ts = at.first;
        m.day = at.second;
    }
}

// asked: the ids read again; fresh: the rows that came back (an asked id not in fresh is gone).
void MessageModel::merge(const QStringList &asked, const QList<Msg> &fresh, bool older)
{
    QHash<QString, Msg> back;
    foreach (const Msg &m, fresh)
        back.insert(m.id, m);
    const QSet<QString> was = QSet<QString>::fromList(asked);

    QSet<QString> loaded, updated;
    QList<Msg> all;
    QStringList sending;
    foreach (const Msg &m, m_all) {
        loaded.insert(m.id);
        if (!was.contains(m.id))
            all.append(m);
        else if (back.contains(m.id)) {
            Msg again = back.value(m.id);
            placed(again);
            all.append(again);
            if (again.kind != m.kind || again.service != m.service || again.ts != m.ts || again.who != m.who
                || !sameCard(again.data, m.data))
                updated.insert(m.id);
        } else if (m.data["out"].toBool() && m.data["state"].toInt() == 0)
            sending << m.id;
    }
    const bool empty = m_all.isEmpty();
    bool incoming = false;
    // In window mode what is beyond the loaded newest arrives with loadNewer or joinLive: a live row appended now would leave a gap.
    const qint64 reach = m_all.isEmpty() ? m_top : m_all.last().rowid;
    foreach (const Msg &m, fresh) {
        if (loaded.contains(m.id))
            continue;
        if (m_window && !older && m.rowid > reach)
            continue;
        // A row of ours takes the entry of the local row it stands for (addLocal), itemUpdated under the new id: no blink. The engine
        // names the pair (extra.was, extra.local); the in-order pairings below are for rows without names.
        if (!older && m.data["out"].toBool()) {
            const QString was = m.data.value("wasId").toString();
            if (!was.isEmpty() && sending.contains(was)) {
                sending.removeOne(was);
                Msg done = m;
                foreach (const Msg &old, m_all) {
                    if (old.id == was) {
                        keepPlace(done, old);
                        break;
                    }
                }
                all.append(done);
                renameEntry(was, m.id);
                updated.insert(m.id);
                continue;
            }
            const bool named = !m.data.value("sentAs").toString().isEmpty();
            if ((named || sending.isEmpty()) && takeLocal(m, all)) {
                updated.insert(m.id);
                continue;
            }
        }
        if (older || empty || atStart() || m.ts > m_all.first().ts
            || (m.ts == m_all.first().ts && m.rowid > m_all.first().rowid)) {
            all.append(m);
            if (!older && !m.data["out"].toBool())
                incoming = true;
            if (!sending.isEmpty() && m.data["out"].toBool()) {
                const QString from = sending.takeFirst();
                foreach (const Msg &old, m_all) {
                    if (old.id == from) {
                        keepPlace(all.last(), old);
                        break;
                    }
                }
                renameEntry(from, m.id);
                updated.insert(m.id);
            }
        }
    }
    qStableSort(all.begin(), all.end(), lessThan);

    const QStringList old = keys();
    m_all = all;
    refresh(old, updated);
    askSenders();
    if (incoming)
        emit this->incoming();
}

void MessageModel::renameEntry(const QString &from, const QString &to)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        Entry &e = m_entries[i];
        if (e.key == from)
            e.key = to;
        else if (e.key == "album:" + from)
            e.key = "album:" + to;
    }
}

// Takes the place of the oldest local row with the same words, so a lost request's row doesn't hold the ones after it; m gets
// the local id as `local` (reportSlide). False when none matches.
bool MessageModel::takeLocal(const Msg &m, QList<Msg> &all)
{
    if (m_locals.isEmpty())
        return false;
    // Only the local row the engine names (extra.local), so two quick sends of the same words can't swap; words are matched for a
    // row with no tag.
    const QString sentAs = m.data.value("sentAs").toString();
    if (m.kind != 0 && sentAs.isEmpty())
        return false;
    const QString said = words(m.data["text"].toString());
    for (int i = 0; i < m_locals.size(); ++i) {
        if (sentAs.isEmpty() ? m_locals[i].text != said : m_locals[i].id != sentAs)
            continue;
        const QString local = m_locals.takeAt(i).id;
        int at = -1;
        for (int j = 0; j < all.size() && at < 0; ++j) {
            if (all[j].id == local)
                at = j;
        }
        if (at < 0) { // the model was cleared under it: forgotten, and the next local row with these words has its turn
            --i;
            continue;
        }
        if (m.kind != all.at(at).kind) {
            all.removeAt(at);
            return false;
        }
        Msg taken = m;
        keepPlace(taken, all.at(at));
        all.removeAt(at);
        taken.data["local"] = local;
        all.append(taken);
        renameEntry(local, m.id);
        return true;
    }
    return false;
}

void MessageModel::dropLocal(const QString &id)
{
    removeLocals(QStringList(id));
}

void MessageModel::dropLocals()
{
    QStringList ids;
    foreach (const Local &l, m_locals)
        ids << l.id;
    removeLocals(ids);
}

void MessageModel::removeLocals(const QStringList &ids)
{
    QList<Msg> kept;
    foreach (const Msg &m, m_all) {
        if (!ids.contains(m.id))
            kept.append(m);
    }
    for (int i = m_locals.size() - 1; i >= 0; --i) {
        if (ids.contains(m_locals[i].id))
            m_locals.removeAt(i);
    }
    if (kept.size() == m_all.size())
        return;
    const QStringList old = keys();
    m_all = kept;
    refresh(old, QSet<QString>());
}

void MessageModel::tickLocal()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QStringList gone;
    foreach (const Local &l, m_locals) {
        if (now - l.at >= kLocalMs)
            gone << l.id;
    }
    if (!gone.isEmpty())
        qDebug() << "chat:" << gone.size() << "local row(s) not taken by the engine's after" << kLocalMs << "ms";
    removeLocals(gone);
    if (m_locals.isEmpty())
        m_localExpiry.stop();
}

QStringList MessageModel::keys() const
{
    QStringList k;
    foreach (const Entry &e, m_entries)
        k << e.key;
    return k;
}

static bool isSubsequence(const QStringList &a, const QStringList &b)
{
    int i = 0;
    for (int j = 0; j < b.size() && i < a.size(); ++j) {
        if (a[i] == b[j])
            ++i;
    }
    return i == a.size();
}

static int runBits(bool name, bool tile, bool joined, bool tail)
{
    return (name ? 1 : 0) | (tile ? 2 : 0) | (joined ? 4 : 0) | (tail ? 8 : 0);
}

// itemAdded and itemRemoved never move the rows on screen; an AddRemove does: removals descending, then insertions ascending,
// and an AddRemove only for a reorder. An album that keeps its key but changes members is itemUpdated.
void MessageModel::refresh(const QStringList &old, const QSet<QString> &updated)
{
    QHash<QString, QString> sigs; // the albums as they were: m_entries is still the old list
    QHash<QString, int> drawn;
    foreach (const Entry &e, m_entries) {
        if (!e.sig.isEmpty())
            sigs.insert(e.key, e.sig);
        drawn.insert(e.key, runBits(e.showName, e.showTile, e.joined, e.showTail));
    }
    rebuild();
    const QStringList now = keys();

    if (old.isEmpty()) {
        if (!now.isEmpty())
            emit itemsChanged(DataModelChangeType::Init);
        return;
    }
    const QSet<QString> there = QSet<QString>::fromList(now);
    QStringList kept;
    foreach (const QString &k, old) {
        if (there.contains(k))
            kept << k;
    }
    if (isSubsequence(kept, now)) {
        if (!now.isEmpty() && !QSet<QString>::fromList(old).contains(now[0]))
            emit newestComing();
        for (int j = old.size() - 1; j >= 0; --j) {
            if (!there.contains(old[j]))
                emit itemRemoved(QVariantList() << j);
        }
        int i = 0;
        for (int j = 0; j < now.size(); ++j) {
            if (i < kept.size() && kept[i] == now[j])
                ++i;
            else
                emit itemAdded(QVariantList() << j);
        }
    } else {
        // ponytail: if a sent message's new server time reorders rows and the list jumps, emit itemMoved.
        Moves *moves = new Moves;
        qDebug() << "chat: rows reordered, the list is told AddRemove";
        moves->oldGroups = old;
        for (int i = 0; i < now.size(); ++i)
            moves->groups.insert(now[i], i);
        emit itemsChanged(DataModelChangeType::AddRemove, QSharedPointer<IndexMapper>(moves));
    }
    QSet<int> touched;
    foreach (const QString &id, updated)
        touched.insert(entryOf(id));
    for (int j = 0; j < m_entries.size(); ++j) {
        const Entry &e = m_entries[j];
        if (!e.sig.isEmpty() && sigs.contains(e.key) && sigs.value(e.key) != e.sig)
            touched.insert(j);
        const QHash<QString, int>::const_iterator was = drawn.constFind(e.key);
        if (was != drawn.constEnd() && was.value() != runBits(e.showName, e.showTile, e.joined, e.showTail))
            touched.insert(j);
    }
    touched.remove(-1);
    foreach (int at, touched) {
        emit itemUpdated(QVariantList() << at);
    }
}

void MessageModel::hide(const QStringList &ids)
{
    const QStringList old = keys();
    foreach (const QString &id, ids)
        m_hidden.insert(id);
    refresh(old, QSet<QString>());
}

void MessageModel::unhide(const QStringList &ids)
{
    const QStringList old = keys();
    foreach (const QString &id, ids)
        m_hidden.remove(id);
    refresh(old, QSet<QString>());
}

// Once per day shown: the formatter is dear.
QString MessageModel::dayTitle(const Msg &m)
{
    const QDate today = QDate::currentDate();
    if (m_titlesDay != today.toJulianDay()) {
        m_titlesDay = today.toJulianDay();
        m_dayTitles.clear();
        dayFormatter().applyCurrentTimeAsAnchor();
    }
    QHash<int, QString>::const_iterator it = m_dayTitles.constFind(m.day);
    if (it != m_dayTitles.constEnd())
        return it.value();
    const QDateTime when = QDateTime::fromTime_t(m.ts);
    const QString title = when.date().daysTo(today) < 7 ? dayLabel(when, today, m_locale, dayFormatter())
                                                      : longDay(when.date(), m_locale);
    m_dayTitles.insert(m.day, title);
    return title;
}

// ponytail: rebuilds the entries on each change, fine for the hundreds of rows a chat holds.
void MessageModel::rebuild()
{
    const bool wasEmpty = m_entries.isEmpty();
    m_entries.clear();
    // A day's header follows its messages, none for a day of hidden ones.
    std::vector<Albums::Row> rows;
    QList<int> shown;
    for (int i = 0; i < m_all.size(); ++i) {
        const Msg &m = m_all[i];
        if (m_hidden.contains(m.id))
            continue;
        shown.append(i);
        Albums::Row r;
        r.kind = m.kind;
        r.deleted = m.data["deleted"].toBool();
        r.spoiler = m.data["spoiler"].toBool();
        r.album = m.data["albumId"].toString().toUtf8().constData();
        rows.push_back(r);
    }
    const std::vector<Albums::Run> runs = Albums::find(rows);
    QList<Entry> units;
    int run = 0;
    for (int k = 0; k < shown.size();) {
        Entry e;
        e.key = m_all[shown[k]].id;
        e.msg = shown[k];
        int n = 1;
        if (run < int(runs.size()) && runs[run].start == k) {
            n = runs[run++].count;
            QStringList ids;
            for (int j = k; j < k + n; ++j) {
                e.members << shown[j];
                ids << m_all[shown[j]].id;
            }
            e.key = "album:" + e.key;
            e.sig = ids.join(",");
        }
        k += n;
        units.append(e);
    }
    for (int u = units.size() - 1; u >= 0; --u) {
        const Msg &m = m_all[units[u].msg];
        m_entries.append(units[u]);
        if (!m_unreadId.isEmpty()) {
            bool first = units[u].key == m_unreadId;
            foreach (int j, units[u].members) {
                if (m_all[j].id == m_unreadId)
                    first = true;
            }
            if (first) {
                Entry h;
                h.key = "unread";
                h.title = tr("Unread messages");
                h.msg = -1;
                m_entries.append(h);
                if (m_holdOlder)
                    break;
            }
        }
        if (u == 0 ? atStart() : m_all[units[u - 1].msg].day != m.day) {
            Entry h;
            h.key = "day:" + QString::number(m.day);
            h.title = dayTitle(m);
            h.msg = -1;
            m_entries.append(h);
        }
    }
    // msg < 0, so markRuns and runOf treat it as a header. None on an empty list: EmptyNote has its own spinner.
    if (!m_entries.isEmpty() && edgeWaiting()) {
        Entry l;
        l.key = "loading";
        l.msg = -1;
        m_entries.append(l);
    }
    markRuns();
    if (wasEmpty != m_entries.isEmpty())
        emit emptyChanged();
}

// "" (header, divider, service line, our own, past either end) breaks a run.
QString MessageModel::runOf(int i) const
{
    if (i < 0 || i >= m_entries.size() || m_entries[i].msg < 0)
        return QString();
    return m_all[m_entries[i].msg].data.value("senderId").toString();
}

// "o" ours, "i" plus the sender's id for theirs; "" for what stands apart. A sticker is in its person's run: the card above
// it has no tail.
QString MessageModel::tailOf(int i) const
{
    if (i < 0 || i >= m_entries.size() || m_entries[i].msg < 0)
        return QString();
    const Msg &m = m_all[m_entries[i].msg];
    if (m.service)
        return QString();
    if (m.data.value("out").toBool())
        return QString::fromLatin1("o");
    const QString who = m.data.value("senderId").toString();
    return m_group && who.isEmpty() ? QString() : QString::fromLatin1("i") + who;
}

static const int kRunPause = 5 * 60;

// A message with no sender id has no picture. Round mode's cards of one side share a tail (tailOf). The list is newest first; a
// pause over kRunPause starts a new run.
void MessageModel::markRuns()
{
    QStringList sides;
    for (int i = 0; i < m_entries.size(); ++i)
        sides << tailOf(i);
    for (int i = 0; i < m_entries.size(); ++i) {
        Entry &e = m_entries[i];
        const QString side = sides[i];
        const bool older = !side.isEmpty() && sides.value(i + 1) == side
                           && qAbs(m_all[e.msg].ts - m_all[m_entries[i + 1].msg].ts) <= kRunPause;
        const bool newer = !side.isEmpty() && sides.value(i - 1) == side
                           && qAbs(m_all[e.msg].ts - m_all[m_entries[i - 1].msg].ts) <= kRunPause;
        e.joined = older;
        e.showTail = !newer;
        if (!m_group)
            continue;
        const QString who = runOf(i);
        e.showName = who.isEmpty() || runOf(i + 1) != who;
        e.showTile = !who.isEmpty() && runOf(i - 1) != who;
    }
}
