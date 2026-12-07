#include "stickers/StickerPicker.h"

#include "core/Moves.h"

#include "core/EngineLink.h"
#include "media/Sticker.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QUrl>

// Pictures downloaded or decoded at once (the engine's memory cap, two cores).
static const int kJobs = 4;
// The grid's cells are 128 px; the preview shows the sticker's own file at 360.
static const int kGridSide = 128;
static const int kPreviewSide = 360;
// A download unanswered this long is given up (requestQuiet reports no failure).
static const int kStallMs = 20000;

void StickerPicker::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    Q_UNUSED(cmd);
    const QVariantMap r = result.toMap();
    if (id.isEmpty())
        return;
    if (m_files.contains(id)) {
        const Download d = m_files.take(id);
        if (!r["path"].toString().isEmpty())
            decode(d.pic, r["path"].toString(), kGridSide);
        pump();
    } else if (id == m_idRecent) {
        m_idRecent.clear();
        setList(-2, tr("Recent"), "asset:///emoji/1f558.png", parseItems(r["stickers"]));
    } else if (id == m_idFaves) {
        m_idFaves.clear();
        setFaves(parseItems(r["stickers"]));
    } else if (id == m_idSets) {
        m_idSets.clear();
        foreach (const QVariant &s, r["sets"].toList()) {
            Set set;
            set.id = s.toMap()["set"].toString();
            set.title = s.toMap()["title"].toString();
            set.cover = parseItem(s.toMap()["cover"].toMap());
            m_sets << set;
        }
        nextSets();
    } else if (m_setIds.contains(id)) {
        const int n = m_setIds.take(id);
        const QList<Item> list = parseItems(r["stickers"]);
        if (!list.isEmpty()) {
            Group g;
            g.order = n;
            g.title = m_sets.at(n).title;
            g.icon = "asset:///emoji/1f43b.png";
            g.cover = m_sets.at(n).cover;
            g.items = list;
            insertGroup(g);
        }
        nextSets();
    } else if (m_faveIds.remove(id)) {
        m_idFaves = askGet("faves");
    } else if (id == m_previewId) {
        m_previewId.clear();
        const QString path = r["path"].toString();
        if (m_previewView && !path.isEmpty()) {
            decode(QString(), path, kPreviewSide);
        }
    }
    dropLost();
    settle();
}

// The failure carries no id, only its cmd.
void StickerPicker::onFailure()
{
    if (!m_engine)
        return;
    const QString cmd = m_engine->failure().value("cmd").toString();
    if (cmd == "stickers.sets") {
        m_idSets.clear();
        m_setsFailed = true;
    } else if (cmd == "stickers.get") {
        ++m_lost;
        nextSets();
        dropLost();
    } else {
        return;
    }
    settle();
}

void StickerPicker::fave(const QString &file, bool on)
{
    if (!m_engine)
        return;
    QVariantMap args;
    args["file"] = file;
    args["on"] = on;
    const QString id = m_engine->request("sticker.fave", args);
    if (!id.isEmpty())
        m_faveIds.insert(id);
}

QVariant StickerPicker::rowData(const QVariantList &indexPath)
{
    const int g = indexPath.value(0).toInt();
    if (g < 0 || g >= m_groups.size())
        return QVariant();
    if (indexPath.size() == 1)
        return m_groups.at(g).title;
    const int i = indexPath.value(1).toInt();
    if (i < 0 || i >= m_groups.at(g).items.size())
        return QVariant();
    const Item &it = m_groups.at(g).items.at(i);
    ask(it.pic, it.picPath);
    QVariantMap row;
    row["file"] = it.file;
    row["emoji"] = it.emoji;
    row["format"] = it.format;
    row["image"] = QVariant::fromValue(m_images.value(it.pic));
    row["hasImage"] = m_images.contains(it.pic);
    row["fave"] = m_faves.contains(it.file);
    return row;
}

// Asked once, when a cell first wants it, then queued. With no picture (a WebM without a thumbnail) the cell shows its
// emoji.
void StickerPicker::ask(const QString &pic, const QString &path)
{
    if (pic.isEmpty() || m_asked.contains(pic))
        return;
    m_asked.insert(pic);
    m_picPath.insert(pic, path);
    m_queue.append(pic);
    pump();
}

// The last asked goes first (the cell on screen). A file TDLib has is decoded; any other is downloaded first.
void StickerPicker::pump()
{
    while (m_files.size() + m_decoding < kJobs && !m_queue.isEmpty()) {
        const QString pic = m_queue.takeLast();
        const QString path = m_picPath.value(pic);
        if (!path.isEmpty()) {
            decode(pic, path, kGridSide);
            continue;
        }
        QVariantMap args;
        args["file"] = pic;
        const QString id = m_engine ? m_engine->requestQuiet("stickers.file", args) : QString();
        if (id.isEmpty()) {
            m_asked.remove(pic);
            break;
        }
        Download d;
        d.pic = pic;
        d.since = QDateTime::currentMSecsSinceEpoch();
        m_files.insert(id, d);
        if (!m_sweeper.isActive())
            m_sweeper.start();
    }
}

void StickerPicker::sweep()
{
    const qint64 old = QDateTime::currentMSecsSinceEpoch() - kStallMs;
    for (QHash<QString, Download>::iterator it = m_files.begin(); it != m_files.end();) {
        if (it.value().since < old) {
            m_asked.remove(it.value().pic);
            it = m_files.erase(it);
        } else {
            ++it;
        }
    }
    if (m_files.isEmpty())
        m_sweeper.stop();
    pump();
}

// key is the pic of a grid picture, "" for the preview's.
void StickerPicker::decode(const QString &key, const QString &path, int side)
{
    QFutureWatcher<QString> *watcher = new QFutureWatcher<QString>(this);
    watcher->setProperty("key", key);
    watcher->setProperty("gen", m_gen);
    watcher->setProperty("tok", m_previewTok);
    connect(watcher, SIGNAL(finished()), this, SLOT(onDecoded()));
    watcher->setFuture(QtConcurrent::run(&Sticker::gridPicture, path, side));
    if (!key.isEmpty())
        ++m_decoding;
}

void StickerPicker::onDecoded()
{
    QFutureWatcher<QString> *watcher = static_cast<QFutureWatcher<QString> *>(sender());
    watcher->deleteLater();
    if (watcher->property("gen").toInt() != m_gen)
        return;
    const QString file = watcher->result();
    const QString key = watcher->property("key").toString();
    if (key.isEmpty()) {
        if (watcher->property("tok").toInt() == m_previewTok && m_previewView && !file.isEmpty())
            m_previewView->setImage(bb::cascades::Image(QUrl::fromLocalFile(file)));
        return;
    }
    --m_decoding;
    if (!file.isEmpty()) {
        m_images.insert(key, bb::cascades::Image(QUrl::fromLocalFile(file)));
        shown(key);
    }
    pump();
}
