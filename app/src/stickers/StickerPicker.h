#ifndef STICKERPICKER_H
#define STICKERPICKER_H

#include <bb/cascades/DataModel>
#include <bb/cascades/Image>
#include <bb/cascades/ImageView>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;
class StickerModel;

// The sticker page's data (Recent, Favourites, installed sets), one per app so a loaded page is there when the next opens;
// kept until the engine restarts (its file ids go). Up to four sets are asked at once; a picture is asked, downloaded and
// decoded only when the grid shows its cell.
class StickerPicker : public QObject
{
    Q_OBJECT
public:
    static StickerPicker *shared(EngineLink *engine);
    // Clear cache has deleted the files.
    static void forgetPictures();

    // Groups at the top level (itemType "header", data the title), stickers as children (itemType "item", data {file,
    // emoji, format, image, hasImage, fave}); image is empty until ready.
    bb::cascades::DataModel *model() const;
    // {image, key} per group; image is an asset string or an Image (a set's cover); an equal key means the same picture.
    QVariantList strip() const;
    bool loading() const { return m_loading; }

    // A page opened. Asks for everything the first time and after the engine reconnected; else only Recent and Favourites.
    void load();
    // What is held stays; an engine that reconnects is not asked until a page opens again.
    void release();
    void fave(const QString &file, bool on);
    // WebP and TGS (frame 0) show still at the preview's size; a WebM keeps the grid picture. Nothing animates on the
    // sticker page.
    void preview(QObject *imageView, const QString &file, const QString &format);
    void endPreview(QObject *imageView);

signals:
    void stripChanged();
    void loadingChanged();

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onConnected();
    void onDecoded();
    void sweep();
    void flush();

private:
    friend class StickerModel;

    struct Item {
        QString file, emoji, format, pic, picPath;
    };
    struct Group {
        int order; // Recent -2, Favourites -1, a set its place in the engine's list
        QString title;
        QString icon;
        Item cover;
        QList<Item> items;
    };
    struct Download {
        QString pic;
        qint64 since;
    };
    struct Set {
        QString id, title;
        Item cover;
    };

    explicit StickerPicker(EngineLink *engine);

    static Item parseItem(const QVariantMap &sticker);
    static QString groupKey(const Group &g);
    static QString cellKey(const Group &g, int i);
    static QList<Item> parseItems(const QVariant &stickers);
    static bool sameStickers(const QList<Item> &a, const QList<Item> &b);
    void reset();
    void settle();
    QString askGet(const QString &set);
    void nextSets();
    void dropLost();
    void insertGroup(const Group &group);
    void setList(int order, const QString &title, const QString &icon, const QList<Item> &items);
    void setFaves(const QList<Item> &items);
    void ask(const QString &pic, const QString &path);
    void pump();
    void decode(const QString &key, const QString &path, int side);
    void shown(const QString &pic);

    int groupCount() const { return m_groups.size(); }
    QVariant rowData(const QVariantList &indexPath);

    QPointer<EngineLink> m_engine;
    StickerModel *m_model;
    QList<Group> m_groups;
    QList<Group> m_pending;
    QTimer m_flush; // single shot, 250 ms
    bool m_stripDirty;
    QSet<QString> m_faves;
    bool m_wanted;
    bool m_started;
    bool m_setsFailed;
    bool m_loading;
    int m_gen; // decodes tagged with another gen are for a list that is gone
    QString m_idRecent, m_idFaves, m_idSets;
    QHash<QString, int> m_setIds;
    int m_lost; // stickers.get failures that named no request (dropLost)
    QSet<QString> m_faveIds;
    QList<Set> m_sets;
    int m_next;
    QHash<QString, bb::cascades::Image> m_images;
    QSet<QString> m_asked;
    QHash<QString, QString> m_picPath;
    QStringList m_queue; // the last asked goes first: it is on screen
    QHash<QString, Download> m_files;
    int m_decoding;
    QTimer m_sweeper;
    QPointer<bb::cascades::ImageView> m_previewView;
    QString m_previewFormat;
    QString m_previewId;
    int m_previewTok;
};

#endif
