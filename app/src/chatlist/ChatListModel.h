#ifndef CHATLISTMODEL_H
#define CHATLISTMODEL_H

#include <bb/cascades/DataModel>
#include <bb/system/LocaleHandler>
#include <bb/utility/i18n/RelativeDateFormatter>
#include <QDate>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QLocale>
#include <QMap>
#include <QMetaType>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;
class QThread;

struct ChatListGroup
{
    QString title;
    QList<QVariantMap> rows;
};

// What a row's time and its group's title come from, for a reload and a patch alike. Made on the UI thread, then a plain value:
// the reader's thread uses a copy, and place() asks nothing but Qt.
struct RowClock
{
    RowClock() : now(0) {}
    explicit RowClock(const QLocale &l);   // UI thread only
    // Sets row["time"] from last_ts (null when the chat has no message) and pinned; returns the row's group title.
    QString place(QVariantMap *row, const QVariant &lastTs, bool pinned) const;

    QLocale locale;
    QString clock;
    QDate today;
    qint64 now;
    QHash<int, QString> days; // the day's label by julian day, tomorrow to six days back
};

struct ChatListRequest
{
    bool archived;
    QString filter;
    QString kinds; // setKinds'
    QStringList only; // setOnly's
    int folder; // a folder's id, 0 for the model's own list
    RowClock clock;
};

// ok is false when chats.db could not be read (the engine hasn't made it yet).
struct ChatListRead
{
    ChatListRead() : ok(false), folder(0), roundGen(-1), chats(0), queryMs(0), fetchMs(0), rowsMs(0) {}
    bool ok;
    int folder; // the request's: a read of another folder than the model's now is dropped
    QList<ChatListGroup> groups;
    QHash<QString, int> groupAt;              // new group index, by title (Moves::groups)
    QHash<QString, QPair<int, int> > itemAt;  // new [g, i], by jid (Moves::items)
    // Pictures' round copies the reader found (path -> file), for roundKnown; ignored when roundGen is not roundGeneration's.
    QHash<QString, QString> rounds;
    int roundGen;
    int chats;
    int queryMs, fetchMs, rowsMs;
};
Q_DECLARE_METATYPE(ChatListRequest)
Q_DECLARE_METATYPE(ChatListRead)

// Reads the list on its own thread, under its own connection to chats.db.
class ChatListReader : public QObject
{
    Q_OBJECT
public:
    explicit ChatListReader(const QString &connectionName); // no parent: it moves to a thread
public slots:
    void read(const ChatListRequest &request);
signals:
    void done(const ChatListRead &read);
    void rounds(const QHash<QString, QString> &found, int generation);
private slots:
    void moreRounds();
private:
    QString m_dbName;
    // The pictures looked at, path -> round copy's file, "" for none; each once per run, on this thread.
    QHash<QString, QString> m_rounds;
    int m_roundGen; // roundGeneration's count m_rounds was found under
    QString roundOf(const QString &path); // m_rounds, looked up once
    // The pictures still to look up after a read, a batch per event, so a read asked for meanwhile goes first: at start-up a
    // lookup can take 20 ms.
    QStringList m_rest;
    bool m_restQueued;
};

// chats.db's chats that aren't archived (or, for the Archived page, only those), pinned first, then newest. Headers ("Pinned",
// "Today", "Monday", "Jan 20") are the top level ([g]), their chats the children ([g, i]): a map of jid, kind, name, initials,
// color, preview, time, out, state, unread, muted, pinned, pinOrder (a qint64), ts (last_ts, -1 for none), photo (a path, or ""), forum
// and bot (chats.bot).
class ChatListModel : public bb::cascades::DataModel
{
    Q_OBJECT
    // True when there's no chat to show, once the first read has answered.
    Q_PROPERTY(bool empty READ empty NOTIFY emptyChanged)
    // The Active Frame's rows: unread in 1:1 chats, groups and channels ([0], [1], [2]) with those chats' names, newest first; an
    // unmuted chat counts its unread messages, a muted one its unread mentions and replies to us. [3] is the Passport's fourth row,
    // the unread missed calls and their callers. Recomputed only while the app isn't fullscreen. unreadTotal counts the first three.
    Q_PROPERTY(int unreadTotal READ unreadTotal NOTIFY frameChanged)
    Q_PROPERTY(QVariantList frameCounts READ frameCounts NOTIFY frameChanged)
    Q_PROPERTY(QStringList frameNames READ frameNames NOTIFY frameChanged)
    // Bumped after each reload or patch, so a QML binding that calls chat() is evaluated again.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    // A folder's id: the list is that folder's chats (archived ones too), pinned as the folder has them. 0: the model's own list.
    Q_PROPERTY(int folder READ folder WRITE setFolder NOTIFY folderChanged)
    // True while the user drags pinned chats (ChatList's rearrange mode): the rows are left alone, a change waits for its end.
    Q_PROPERTY(bool reordering READ reordering WRITE setReordering NOTIFY reorderingChanged)
public:
    enum Mode { Chats, Archived };
    explicit ChatListModel(EngineLink *engine, Mode mode = Chats, QObject *parent = 0);
    ~ChatListModel();

    int childCount(const QVariantList &indexPath);
    bool hasChildren(const QVariantList &indexPath);
    QString itemType(const QVariantList &indexPath);
    QVariant data(const QVariantList &indexPath);
    bool empty() const;
    int unreadTotal() const { return m_unreadTotal; }
    QVariantList frameCounts() const { return m_frameCounts; }
    QStringList frameNames() const { return m_frameNames; }
    int revision() const { return m_revision; }
    int folder() const { return m_folder; }
    void setFolder(int folder);
    bool reordering() const { return m_reordering; }
    void setReordering(bool on);
    // The chat's map as the rows have it, archived chats included; empty when there is none.
    Q_INVOKABLE QVariantMap chat(const QString &jid);
    // The jids of the main list's (or the folder's) pinned chats, top first (all of them, whatever the filter), for chat.pinOrder.
    Q_INVOKABLE QStringList pinnedJids();
    // The jids of the pinned group as the rows have them now, top first: the order to send after a drag. Empty without one.
    Q_INVOKABLE QStringList pinnedShown() const;
    // A drag's proposed move of a pinned chat, rows [group, index]: done (itemMoved) and true only inside the pinned group, with no
    // filter set; else false and nothing changes.
    Q_INVOKABLE bool movePinned(const QVariantList &from, const QVariantList &to);
    // The rows as chats.db has them, soon: after an order Telegram refused, which left them as the user dragged them.
    Q_INVOKABLE void reread();
    Q_INVOKABLE void setFilter(const QString &text);
    // Only chats of these kinds, comma-separated: user, bot, group, channel ("" all). The bot pickers' (SharePage.kinds).
    Q_INVOKABLE void setKinds(const QString &kinds);
    // Only the chats with these jids, with the kinds ([] all): what a bot's chat button accepts (SharePage.only).
    Q_INVOKABLE void setOnly(const QVariantList &jids);

signals:
    void emptyChanged();
    void frameChanged();
    void revisionChanged();
    void folderChanged();
    void reorderingChanged();
    void readWanted(const ChatListRequest &request);

private slots:
    void onChats(const QStringList &jids);
    void onConnected();
    void onFullscreenChanged();
    void reloadSoon();
    void update();
    void reload();
    void updateFrame();
    void onRead(const ChatListRead &read);
    void onRounds(const QHash<QString, QString> &found, int generation);
    void onPictures(const QStringList &ids);
    void onFolders();

private:
    bool matches(const QVariantMap &row) const;
    typedef QMap<QPair<int, int>, QVariantMap> Patches; // new rows, by [g, i]
    typedef ChatListGroup Group;
    bool patch();
    const QVariantMap *adjacent(int g, int i, int step, const Patches &patched) const;
    EngineLink *m_engine;
    Mode m_mode;
    QString m_dbName;
    QList<Group> m_groups;
    int m_unreadTotal;
    QVariantList m_frameCounts;
    QStringList m_frameNames;
    int m_revision;
    bool m_reordering;
    bool m_stale;          // the app was not in front for a change: read the list when it is
    bool m_full;           // the changed jids are not all there is: reload, don't patch
    QSet<QString> m_changed; // jids of chats events since the last update
    QString m_filter;
    QString m_kinds;
    QStringList m_only;
    int m_folder;
    QTimer m_soon;
    bb::system::LocaleHandler m_region;
    QThread *m_thread;       // no parent, see ~ChatListModel
    bool m_reading;          // a read is out
    bool m_again;            // something changed while it was out: read again when it is back
    bool m_loaded;           // the first answer has come: before it an empty list is not "no chats"
    QElapsedTimer m_readTimer;
};

#endif
