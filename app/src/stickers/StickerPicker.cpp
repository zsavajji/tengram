#include "stickers/StickerPicker.h"

#include "core/Moves.h"

#include "core/EngineLink.h"
#include "media/Sticker.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QUrl>

// Sets asked at once: each answer lists up to 120 stickers, held by the engine only while it answers.
static const int kSetJobs = 4;

static QVariantList at(int group, int item = -1)
{
    QVariantList path;
    path << group;
    if (item >= 0)
        path << item;
    return path;
}

// Qt 4's signals are protected, so the model sends them for the picker.
class StickerModel : public bb::cascades::DataModel
{
public:
    explicit StickerModel(StickerPicker *picker) : DataModel(picker), m_picker(picker) {}

    int childCount(const QVariantList &indexPath)
    {
        if (indexPath.isEmpty())
            return m_picker->groupCount();
        if (indexPath.size() == 1)
            return m_picker->m_groups.value(indexPath[0].toInt()).items.size();
        return 0;
    }
    bool hasChildren(const QVariantList &indexPath) { return indexPath.size() < 2 && childCount(indexPath) > 0; }
    QString itemType(const QVariantList &indexPath) { return indexPath.size() == 1 ? "header" : "item"; }
    QVariant data(const QVariantList &indexPath) { return m_picker->rowData(indexPath); }

    void added(const QVariantList &path) { emit itemAdded(path); }
    void removed(const QVariantList &path) { emit itemRemoved(path); }
    void updated(const QVariantList &path) { emit itemUpdated(path); }
    void reset() { emit itemsChanged(bb::cascades::DataModelChangeType::Init); }
    // Moves keeps the cells the grid holds: a bare AddRemove remade every cell and the page blinked.
    void changed(Moves *moves)
    {
        emit itemsChanged(bb::cascades::DataModelChangeType::AddRemove,
                          QSharedPointer<bb::cascades::DataModel::IndexMapper>(moves));
    }

private:
    StickerPicker *m_picker;
};

static StickerPicker *s_picker = 0;

StickerPicker *StickerPicker::shared(EngineLink *engine)
{
    if (!s_picker)
        s_picker = new StickerPicker(engine);
    return s_picker;
}

// Nothing if the picker was never made.
void StickerPicker::forgetPictures()
{
    if (!s_picker)
        return;
    // m_decoding is zeroed as reset() does: onDecoded returns before its --m_decoding for another gen.
    ++s_picker->m_gen;
    s_picker->m_decoding = 0;
    s_picker->m_images.clear();
    s_picker->m_asked.clear();
    s_picker->m_queue.clear();
    s_picker->m_model->reset();
    emit s_picker->stripChanged();
}

StickerPicker::StickerPicker(EngineLink *engine)
    : QObject(QCoreApplication::instance())
    , m_engine(engine)
    , m_model(new StickerModel(this))
    , m_stripDirty(false)
    , m_wanted(false)
    , m_started(false)
    , m_setsFailed(false)
    , m_loading(false)
    , m_gen(0)
    , m_lost(0)
    , m_next(0)
    , m_decoding(0)
    , m_previewTok(0)
{
    m_sweeper.setInterval(5000);
    connect(&m_sweeper, SIGNAL(timeout()), this, SLOT(sweep()));
    m_flush.setSingleShot(true);
    m_flush.setInterval(250);
    connect(&m_flush, SIGNAL(timeout()), this, SLOT(flush()));
    connect(engine, SIGNAL(replied(QString, QString, QVariant)), this, SLOT(onReplied(QString, QString, QVariant)));
    connect(engine, SIGNAL(failureChanged()), this, SLOT(onFailure()));
    connect(engine, SIGNAL(connectedChanged()), this, SLOT(onConnected()));
}

bb::cascades::DataModel *StickerPicker::model() const
{
    return m_model;
}

QVariantList StickerPicker::strip() const
{
    QVariantList list;
    foreach (const Group &g, m_groups) {
        QVariantMap row;
        if (!g.cover.pic.isEmpty() && m_images.contains(g.cover.pic)) {
            row["image"] = QVariant::fromValue(m_images.value(g.cover.pic));
            row["key"] = "pic:" + g.cover.pic;
        } else {
            row["image"] = g.icon;
            row["key"] = g.icon;
        }
        list << QVariant(row);
    }
    return list;
}

StickerPicker::Item StickerPicker::parseItem(const QVariantMap &sticker)
{
    Item i;
    i.file = sticker["file"].toString();
    i.emoji = sticker["emoji"].toString();
    i.format = sticker["format"].toString();
    i.pic = sticker["pic"].toString();
    i.picPath = sticker["picPath"].toString();
    return i;
}

QList<StickerPicker::Item> StickerPicker::parseItems(const QVariant &stickers)
{
    QList<Item> list;
    foreach (const QVariant &s, stickers.toList())
        list << parseItem(s.toMap());
    return list;
}

bool StickerPicker::sameStickers(const QList<Item> &a, const QList<Item> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i) {
        if (a.at(i).file != b.at(i).file)
            return false;
    }
    return true;
}

void StickerPicker::reset()
{
    ++m_gen;
    m_groups.clear();
    m_pending.clear();
    m_flush.stop();
    m_stripDirty = false;
    m_faves.clear();
    m_idRecent.clear();
    m_idFaves.clear();
    m_idSets.clear();
    m_setIds.clear();
    m_lost = 0;
    m_faveIds.clear();
    m_sets.clear();
    m_next = 0;
    m_images.clear();
    m_asked.clear();
    m_picPath.clear();
    m_queue.clear();
    m_files.clear();
    m_decoding = 0;
    m_sweeper.stop();
    m_started = false;
    m_setsFailed = false;
    m_model->reset();
    emit stripChanged();
    settle();
}

void StickerPicker::settle()
{
    const bool loading = m_wanted
        && (!m_started || !m_idRecent.isEmpty() || !m_idFaves.isEmpty() || !m_idSets.isEmpty() || !m_setIds.isEmpty()
            || m_next < m_sets.size() || !m_pending.isEmpty());
    if (loading != m_loading) {
        m_loading = loading;
        emit loadingChanged();
    }
}

QString StickerPicker::askGet(const QString &set)
{
    QVariantMap args;
    args["set"] = set;
    return m_engine ? m_engine->request("stickers.get", args) : QString();
}

void StickerPicker::onConnected()
{
    if (!m_engine || !m_engine->connected())
        return;
    if (m_started)
        reset();
    if (m_wanted)
        load();
}

// A full load that failed at stickers.sets is not held.
void StickerPicker::load()
{
    m_wanted = true;
    const bool held = m_started && !m_setsFailed;
    if (!held)
        reset();
    if (!m_engine || !m_engine->connected()) {
        settle();
        return;
    }
    m_idRecent = askGet("recent");
    m_idFaves = askGet("faves");
    if (!held) {
        m_idSets = m_engine->request("stickers.sets", QVariantMap());
        m_started = true;
    }
    settle();
}

void StickerPicker::release()
{
    m_wanted = false;
    settle();
}

// A failed request names no id (see dropLost).
void StickerPicker::nextSets()
{
    while (m_engine && m_engine->connected() && m_next < m_sets.size()
           && qMax(0, m_setIds.size() - m_lost) < kSetJobs) {
        const QString id = askGet(m_sets.at(m_next).id);
        if (id.isEmpty())
            break;
        m_setIds.insert(id, m_next++);
    }
}

// A stickers.get failure names no id, so it is only counted; when nothing is left to ask and no more are out than failed,
// the rest are dropped and their set skipped.
// ponytail: a failed Recent or Favourites counts as a set's, so one more set is asked at once; open the page again to
// retry.
void StickerPicker::dropLost()
{
    const int out = (m_idRecent.isEmpty() ? 0 : 1) + (m_idFaves.isEmpty() ? 0 : 1) + m_setIds.size();
    if (m_lost == 0 || m_next < m_sets.size() || !m_idSets.isEmpty() || out > m_lost)
        return;
    m_idRecent.clear();
    m_idFaves.clear();
    m_setIds.clear();
    m_lost = 0;
}

// flush() inserts the waiting groups at most every 250 ms: telling the grid of each sticker stalled the UI thread.
void StickerPicker::insertGroup(const Group &group)
{
    m_pending.append(group);
    if (!m_flush.isActive())
        m_flush.start();
    ask(group.cover.pic, group.cover.picPath);
}

QString StickerPicker::groupKey(const Group &g)
{
    return QString::number(g.order);
}

QString StickerPicker::cellKey(const Group &g, int i)
{
    return QString::number(g.order) + ":" + g.items.at(i).file;
}

void StickerPicker::flush()
{
    const bool added = !m_pending.isEmpty();
    Moves *moves = added ? new Moves : 0;
    if (moves) {
        foreach (const Group &g, m_groups) {
            moves->oldGroups << groupKey(g);
            QStringList cells;
            for (int i = 0; i < g.items.size(); ++i)
                cells << cellKey(g, i);
            moves->oldItems << cells;
        }
    }
    foreach (const Group &group, m_pending) {
        int pos = 0;
        while (pos < m_groups.size() && m_groups.at(pos).order < group.order)
            ++pos;
        if (pos < m_groups.size() && m_groups.at(pos).order == group.order)
            m_groups[pos] = group;
        else
            m_groups.insert(pos, group);
    }
    m_pending.clear();
    if (moves) {
        for (int g = 0; g < m_groups.size(); ++g) {
            moves->groups.insert(groupKey(m_groups.at(g)), g);
            for (int i = 0; i < m_groups.at(g).items.size(); ++i)
                moves->items.insert(cellKey(m_groups.at(g), i), qMakePair(g, i));
        }
        m_model->changed(moves);
    }
    if (added || m_stripDirty)
        emit stripChanged();
    m_stripDirty = false;
    settle();
}

// An equal list leaves the group alone, an empty one removes it, else it replaces the old in place (removing first showed a
// hole).
void StickerPicker::setList(int order, const QString &title, const QString &icon, const QList<Item> &items)
{
    for (int g = 0; g < m_pending.size(); ++g) {
        if (m_pending.at(g).order == order) {
            m_pending.removeAt(g);
            break;
        }
    }
    int shown = -1;
    for (int g = 0; g < m_groups.size() && shown < 0; ++g) {
        if (m_groups.at(g).order == order)
            shown = g;
    }
    if (shown >= 0 && sameStickers(m_groups.at(shown).items, items))
        return;
    if (items.isEmpty()) {
        if (shown >= 0) {
            m_groups.removeAt(shown);
            m_model->removed(at(shown));
            emit stripChanged();
        }
        return;
    }
    Group g;
    g.order = order;
    g.title = title;
    g.icon = icon;
    g.items = items;
    insertGroup(g);
}

void StickerPicker::setFaves(const QList<Item> &list)
{
    QSet<QString> now;
    foreach (const Item &i, list)
        now.insert(i.file);
    QSet<QString> changed = now;
    changed.unite(m_faves);
    QSet<QString> both = now;
    both.intersect(m_faves);
    changed.subtract(both);
    m_faves = now;
    setList(-1, tr("Favourites"), "asset:///emoji/2b50.png", list);
    for (int g = 0; g < m_groups.size(); ++g) {
        if (m_groups.at(g).order == -1)
            continue;
        for (int i = 0; i < m_groups.at(g).items.size(); ++i) {
            if (changed.contains(m_groups.at(g).items.at(i).file))
                m_model->updated(at(g, i));
        }
    }
}

// Every cell that has it is read again (a sticker may be in Recent and in its set), and the strip when it is a cover.
void StickerPicker::shown(const QString &pic)
{
    bool cover = false;
    for (int g = 0; g < m_groups.size(); ++g) {
        cover = cover || m_groups.at(g).cover.pic == pic;
        for (int i = 0; i < m_groups.at(g).items.size(); ++i) {
            if (m_groups.at(g).items.at(i).pic == pic)
                m_model->updated(at(g, i));
        }
    }
    if (cover) {
        m_stripDirty = true;
        if (!m_flush.isActive())
            m_flush.start();
    }
}

// A WebM keeps the grid picture (no VP9 decoder). An answer or decode for an earlier preview is dropped.
void StickerPicker::preview(QObject *imageView, const QString &file, const QString &format)
{
    m_previewView = qobject_cast<bb::cascades::ImageView *>(imageView);
    m_previewFormat = format;
    m_previewId.clear();
    ++m_previewTok;
    if (!m_engine || !m_previewView || (format != "tgs" && format != "webp"))
        return;
    QVariantMap args;
    args["file"] = file;
    m_previewId = m_engine->requestQuiet("stickers.file", args);
}

void StickerPicker::endPreview(QObject *imageView)
{
    Q_UNUSED(imageView);
    m_previewView = 0;
    m_previewId.clear();
    ++m_previewTok;
}
