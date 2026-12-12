#ifndef TOPICMODEL_H
#define TOPICMODEL_H

#include <bb/cascades/DataModel>
#include <bb/system/LocaleHandler>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantMap>

class EngineLink;

// The topics of one forum: the chat's rows of chats.db's `topics`, pinned first then TDLib's order, the hidden General topic left
// out. Flat ([i]), every item "item": a map of topic, name, initials ("#" for General), color ("#RRGGBB", "" for none: the accent),
// preview, time, unread, muted, pinned, closed, and iconPic (the PNG of the topic's custom emoji, "" until PreviewMaker has made it) with iconPaint (draw it in the text's colour) (no out or photo). Made by QML in the page's attachedObjects.
class TopicModel : public bb::cascades::DataModel
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // True from open() until topics.list has answered: the page shows a spinner while there is nothing to list.
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool empty READ empty NOTIFY emptyChanged)
public:
    explicit TopicModel(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    bool loading() const { return m_loading; }
    bool empty() const { return m_rows.isEmpty(); }

    int childCount(const QVariantList &indexPath);
    bool hasChildren(const QVariantList &indexPath);
    QString itemType(const QVariantList &indexPath);
    QVariant data(const QVariantList &indexPath);

    // Shows the cached topics of the forum (a chat list row's jid) and asks the engine for its list (topics.list).
    Q_INVOKABLE void open(const QString &chat);
    // Marks every topic with unread messages read (chat.read with its topic).
    Q_INVOKABLE void readAll();

signals:
    void loadingChanged();
    void emptyChanged();

public slots:
    void reload();

private slots:
    void onTopics(const QString &chat);
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onConnected();
    void onPictures(const QStringList &ids);

private:
    void ask();
    // The PNG of an icon file: found by PreviewMaker's worker; this thread only looks (one stat) for one not known yet.
    QString iconPic(const QString &path);

    QPointer<EngineLink> m_engine;
    QString m_chat;
    QString m_id; // the topics.list request awaited
    bool m_loading;
    QList<QVariantMap> m_rows;
    QHash<QString, QString> m_icons; // icon file -> its PNG, once made
    QTimer m_soon; // the engine sends a topics event every 50 ms while it lists: one read for a burst
    bb::system::LocaleHandler m_region;
};

#endif
