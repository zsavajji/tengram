#ifndef MESSAGEMODEL_H
#define MESSAGEMODEL_H

#include <bb/cascades/DataModel>
#include <bb/system/LocaleHandler>
#include <bb/utility/i18n/RelativeDateFormatter>
#include <QDate>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHash>
#include <QList>
#include <QLocale>
#include <QPointer>
#include <QSet>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include "chat/MessagePage.h"
#include "chat/MessageRead.h"
#include "media/MediaData.h"

class EngineLink;

// One chat's messages from chats.db, read-only. Flat and newest first; the list is bottom to top, so index 0 is the bottom and an
// older page appended at the end doesn't move the rows on screen.
// itemType: "header" (title), "msg", "service" (kinds 6 and 13). A "msg" map: the row's columns, MediaData.h's keys, the sender's
// name, colour, tag, picture and initials (m_senders, applied in data()), the runs' flags (markRuns), liveOn, album.
// An album is one entry keyed "album:" + its first member's id: that map plus album (members' maps, oldest first), albumCount,
// media "", the last member's time and state.
// Only rows from the verified floor up show. A chat with unread messages opens at the first, under an "Unread messages" divider
// (unreadEntry); when chats.db lacks them or they exceed kUnreadMax (findUnread) the model is in WINDOW mode (`window`): the page
// keeps its spinner while chat.newer verifies one page after read_inbox, then shows exactly [m_floor, m_top]; newer pages follow
// near the bottom (loadNewer, askNewer) until joinLive. In window mode live rows beyond the loaded newest are dropped (merge) and
// chat.open replies ignored (takeOpen); toLiveEnd or a window that never answers leaves it (leaveWindow); a jump to a message
// out of reach opens one (openWindowAt), with no divider.
// Reads are bounded (MessagePage) and off the UI thread (MessageReader): a job a time per model, at most a page of rows each, built
// into rows a few ms a turn (MessageLoading.cpp). The chat's metadata (where it opens, translation, counts) comes first (metaReady).
// A failed read is tried again later, never taken for the end of history or a deletion.
// addLocal puts a LOCAL row (id "local-<n>", state 0) in m_all at once; the engine's row for that text replaces it (itemUpdated).
// A local row nobody took goes after kLocalMs, on msg.send failure (dropLocals) or on reconnect. Never in window mode.
class MessageModel : public bb::cascades::DataModel
{
    Q_OBJECT
    Q_PROPERTY(bool empty READ empty NOTIFY emptyChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool window READ window NOTIFY windowChanged)
    // While a chat.history (older) or chat.newer (window mode) is unanswered: a spinner at the list's top or bottom edge.
    Q_PROPERTY(bool awaitingOlder READ awaitingOlder NOTIFY awaitingChanged)
    Q_PROPERTY(bool awaitingNewer READ awaitingNewer NOTIFY awaitingChanged)
    Q_PROPERTY(bool awaitingOpen READ awaitingOpen NOTIFY awaitingChanged)
    // The language this chat's incoming messages are shown in ("it"), "" for off.
    Q_PROPERTY(QString translate READ translate NOTIFY translateChanged)
    Q_PROPERTY(bool translating READ translating NOTIFY translatingChanged)
public:
    // topic: a forum topic's id (0: the whole chat); reads add `AND topic = ?`, requests carry it, the unread count and read_inbox
    // are the topic's. thread: a channel post's comment thread (root message id in the discussion group `chat`, "" for none); it
    // behaves as a topic and opens at its newest comment. secret: no forwarding or editing; messages carry timers (extra.ttl, extra.expiresAt).
    MessageModel(EngineLink *engine, const QString &chat, bool group, bool channel, bool secret, int topic, const QString &thread, QObject *parent = 0);

    int childCount(const QVariantList &indexPath);
    bool hasChildren(const QVariantList &indexPath);
    QString itemType(const QVariantList &indexPath);
    QVariant data(const QVariantList &indexPath);

    // Loads the next older page when the first visible entry (an index path) is within kNearTop of the visual top; nothing until
    // chat.open sets the floor. In window mode also the next newer page near the bottom.
    Q_INVOKABLE void nearTop(const QVariantList &firstVisible);
    // Leaves window mode for the newest message (sending from far back): drops the loaded rows, shows the newest page, has chat.open
    // sent again. No-op otherwise.
    Q_INVOKABLE void toLiveEnd();
    // Puts the rows older than the unread divider (held back by m_holdOlder) above it, once the page's scroll has settled.
    Q_INVOKABLE void releaseOlder();

    // The entry showing message id; -1 when it isn't shown, -2 while chats.db is asked (revealed(id) follows).
    Q_INVOKABLE int reveal(const QString &id);
    Q_INVOKABLE int unreadEntry() const;
    // The "id" data(entry) carries, without building its map; "" for a header, the divider or out of range.
    Q_INVOKABLE QString idAt(int entry) const;
    Q_INVOKABLE void unspoil(const QString &id);
    // The map data() gives the entry holding message id (an album's for a member), empty when it isn't loaded.
    QVariantMap rowOf(const QString &id);

    bool empty() const { return m_entries.isEmpty(); }
    bool loading() const { return m_loading; }
    bool window() const { return m_window; }
    bool awaitingOlder() const { return !m_historyId.isEmpty(); }
    bool awaitingNewer() const { return !m_newerId.isEmpty(); }
    bool awaitingOpen() const { return !m_floorKnown; }
    QString translate() const { return m_translate; }
    bool translating() const { return !m_translating.isEmpty(); }
    QString shownUpTo(int first) const;
    QString entryKey(int index) const { return m_entries.value(index).key; }
    QStringList visibleMentions(int first, float height, bool atEnd, const QHash<QString, float> &heights) const;
    QString newestLoaded() const { return m_all.isEmpty() ? QString() : m_all.last().id; }

    void expectOpen(const QString &requestId);

    // A text of ours as a row at the bottom now (see the class comment), built in memory: no read. Returns its id, "" when none was
    // added (window mode, loading, blank text). sticker: one emoji, which TDLib sends as an animated sticker.
    QString addLocal(const QString &text, const QString &quoteId, bool sticker);
    void dropLocal(const QString &id);
    void dropLocals();

    // From the metadata (metaReady): the chat's (or topic's) unread count, -1 marked unread, 0 for a thread; the unread mentions and
    // reactions (countsRead).
    bool metaKnown() const { return m_metaKnown; }
    int unread() const { return m_unreadCount; }
    int mentions() const { return m_mentions; }
    int reactions() const { return m_reactions; }
    void askCounts();
    // pinsRead() follows: [{id, preview}], preview "" for one not in chats.db.
    void askPins(const QStringList &ids);

    // "500 m" under a kilometre, else "1.5 km", in the locale's digits.
    static QString distance(int metres, const QLocale &locale);

    int openLimit() const { return m_openLimit; }

    // Messages deleted for me that may be taken back: they leave the list at once; unhide brings them back.
    void hide(const QStringList &ids);
    void unhide(const QStringList &ids);

signals:
    void emptyChanged();
    void loadingChanged();
    void windowChanged();
    void translateChanged();
    void translatingChanged();
    // A msg.translate of this model's failed (the engine's error code, or no_engine).
    void translateStalled(const QString &code);
    // awaitingOlder or awaitingNewer changed (one signal for both).
    void awaitingChanged();
    // The model left window mode and has no verified floor: the controller sends chat.open again.
    void wantOpen();
    // A merge added a message that isn't ours (not a first load or an older page): the controller decides whether it was seen.
    void incoming();
    // A new row is about to go in at the bottom (index 0), before itemAdded: the page pins the list there so the row slides in.
    void newestComing();
    // Where the chat opens is known (the controller sends chat.open then), or the wait for it ran out.
    void metaReady();
    void countsRead();
    void pinsRead(const QVariantList &pins);
    // A reveal() that answered -2 is done: reveal(id) again says where.
    void revealed(const QString &id);
    void readWanted(const MessageRequest &request);

private slots:
    void checkFiles();
    void onFilesChecked();
    void loadFirst();
    void loadRest();
    void onRead(const MessageRead &result);
    void applyRows();
    void dispatch();
    void metaFallback();
    void checkHandoffs();
    void onMsgs(const QString &chat, const QStringList &ids);
    void onPreviews(const QStringList &ids);
    void onMade(const QStringList &targets, const QStringList &failed);
    void onConnected();
    void onChats(const QStringList &jids);
    void onFailed(const QString &id, const QString &cmd, const QString &code);
    void retryTranslate();
    void askTranslate();
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onPhoto(const QString &jid, const QString &path);
    void giveUp();
    void tickExpiry();
    void tickLive();
    void tickLocal();
    void onFullscreen();
    void retryHistory();
    void syncEdge();

private:
    void edgeChanged() { emit awaitingChanged(); m_edgeSync.start(); }
    // Whether the list's top edge shows the loading row (the model's last entry).
    bool edgeWaiting() const;
    // Sets a request slot (m_historyId or m_newerId) and tells the page when it empties or fills.
    void setAsked(QString &slot, const QString &id);
    struct Msg
    {
        qint64 ts;     // as sorted: placed() may keep a sent message's first ts
        qint64 dbTs;   // as in chats.db: the cursors' (MessagePage::Cursor)
        qint64 rowid;  // the message id as a number (messages.id is text): the tie-breaker of ts
        int day;       // ts's day in local time, a julian day: read once, when the row is
        QString id;
        int kind;
        QString who;   // messages.sender (else its name): the sender Albums compares
        bool service;
        bool unreadMention;
        QVariantMap data;
        MediaData::Need need; // the picture file it waits for: asked when data() first gives it, put in by onMade
        // What a local row quoting this one shows (localRow): out, sender, sender_name, kind, its text's first line, colour.
        QVariantList asQuote;
        MessagePage::Cursor cursor() const { return MessagePage::Cursor(dbTs, rowid); }
    };
    // A read waiting its turn (MessageLoading.cpp); request() makes it a MessageRequest, finish() applies the answer.
    enum Job { JMeta, JTranslate, JCounts, JPins, JPage, JCount, JWindow, JNewer, JJoin, JLookup, JNear, JCached, JReread,
               JScan, JVerify, JCatch };
    enum Purpose { PPlain, PFirst, PUnread };
    struct Work
    {
        int job;
        int gen;
        int purpose;
        int budget;
        bool more;
        qint64 a, b, c;
        QString id;
        QStringList ids;
        MessagePage::Cursor cursor;
        Work() : job(JMeta), gen(0), purpose(PPlain), budget(0), more(false), a(0), b(0), c(0) {}
    };
    struct Entry
    {
        QString key;       // the message id, "album:" and the first member's id, "day:" and the julian day, "unread", or "loading"
        QString title;
        int msg;           // index into m_all; -1 for a header, the divider and the loading row; an album's first member
        QList<int> members;
        QString sig;       // an album's member ids joined: refresh tells a changed album by it
        // The name shows on a run's oldest message, the picture on its newest (markRuns).
        bool showName;
        bool showTile;
        // Round mode's shared tail (markRuns, tailOf): joined when the older neighbour is in the same run, showTail on the run's newest.
        bool joined;
        bool showTail;
        bool service; // drawn by a ServiceCard: refresh gives a row that became one (an opened view-once photo) a new card
        Entry() : msg(-1), showName(true), showTile(false), joined(false), showTail(true), service(false) {}
    };
    struct Sender
    {
        int color;       // 0 to 6: an index into kSenders
        QString tag;     // an admin's tag, "" for none
        QString photo;   // the small picture's path, "" for none yet
    };

    // A local row not taken yet (addLocal): its id, the words it shows (see words()) and when it went in.
    struct Local
    {
        QString id;
        QString text;
        qint64 at;
    };

    static bool lessThan(const Msg &a, const Msg &b);
    static bool isLocal(const QString &id) { return id.startsWith("local-"); }
    // A text as compared: white space runs are one space and the ends are cut, so what TDLib tidies still reads as typed.
    static QString words(const QString &text) { return text.simplified(); }
    // The row's map from its columns (MessageReader::columns()); the UI's half of a read.
    Msg read(const QVariantList &q);
    // A local row as a Msg: read() of the columns a real row of ours would have, in memory.
    Msg localRow(const QString &id, const QString &text, const QString &quoteId, qint64 ts, bool sticker);
    // The loaded rows at either end of chats.db's order, local rows passed by; 0 when none.
    const Msg *oldestRow() const;
    const Msg *newestRow() const;
    void startReading();
    void queue(const Work &w);
    bool waiting(int job) const;
    bool queued(int job) const;
    bool stale(const Work &w) const;
    bool request(Work &w, MessageRequest &r);
    bool wanted(const QVariantList &columns) const;
    void retry(const Work &w);
    void finish(const Work &w, const MessageRead &r, const QList<Msg> &rows);
    void takeMeta(const MessageRead &r, bool late);
    void finishFirst(bool atNewest);
    // The model's loading ends: the spinner goes and the ids onMsgs held meanwhile are read.
    void loaded();
    void loadPage(int purpose = PPlain, int budget = 0, bool force = false);
    void takePage(const Work &w, const MessageRead &r, const QList<Msg> &rows);
    void askHistory();
    void takeWindowRows(const Work &w, const MessageRead &r, const QList<Msg> &rows);
    void takeLookup(const Work &w, const MessageRead &r);
    void revealDone(const QString &id);
    void cachedWindow(const Work &w, const MessageRead &r, const QList<Msg> &rows);
    void takeScan(const Work &w, const MessageRead &r, const QList<Msg> &rows);
    void translateNow(const QString &language);
    void olderWhere(QString &where, QVariantList &args) const;
    void askOlder();
    void takeOpen(const QVariantMap &r);
    void takeHistory(const QVariantMap &r);
    void askBridge(const QString &before);
    void takeBridge(const QVariantMap &r);
    void askWindow();
    void takeNewer(const QVariantMap &r);
    void takeWindow(const QVariantMap &r);
    void askNewer();
    void loadNewer();
    void joinLive();
    void leaveWindow();
    void dropLoaded();
    void openWindowAt(const QString &id);
    void dropBelowFloor();
    bool atStart() const;
    void merge(const QStringList &asked, const QList<Msg> &fresh, bool older);
    bool updateInPlace(const QStringList &asked, const QList<Msg> &fresh);
    // Row m takes the place of the oldest local row with the same words; false when none waits for it.
    bool takeLocal(const Msg &m, QList<Msg> &all);
    // The entry keyed `from` (or the album keyed after it) is keyed `to` from now on: itemUpdated, not moved.
    void renameEntry(const QString &from, const QString &to);
    void removeLocals(const QStringList &ids);
    // Reads these rows again and merges them (no loading check), with the others waiting.
    void reread(const QStringList &ids);
    void rebuild();
    void fillShort();
    void pageIfNearTop();
    QString runOf(int entry) const;
    QString tailOf(int entry) const;
    void markRuns();
    void askSenders();
    void takeSenders(const QString &id, const QVariantMap &r);
    void updateSenders(const QSet<QString> &senders, bool tilesOnly);
    QStringList keys() const;
    int entryOf(const QString &id) const;
    QVariantMap albumData(const Entry &e) const;
    void refresh(const QStringList &old, const QSet<QString> &updated);
    QString longDay(const QDate &date, const QLocale &locale);
    // A time as the foot shows it: "10 s", "5 min", "1 h", "7 d", rounded up.
    static QString span(qint64 secs);
    // A live location's label as of now: ended, or last update, time left and proximity alert distance.
    static QString liveLabel(const QVariantMap &d, const QLocale &locale);
    QString dayTitle(const Msg &m);
    // Every loaded row read again, or the first page when none is loaded.
    void reload();
    void wantTranslation(const Msg &m);

    QPointer<EngineLink> m_engine;
    QString m_chat;
    bool m_group;
    bool m_channel; // a channel (kind 3): read-only for us
    bool m_secret; // a secret chat: no forward, edit or reaction
    int m_topic; // the forum topic shown, 0 for the whole chat
    qint64 m_thread; // the comment thread's root id shown, 0 for none
    QString m_translate; // the language this chat's incoming messages are shown in (chats.translate), "" for off
    QSet<QString> m_askedTr; // the ids asked to be translated: never twice until the chat is reopened (or the link comes back)
    QHash<QString, QStringList> m_translating;
    QTimer m_retry; // single shot: the one retry armed after a failure that may pass (rate_limited, offline, no_engine)
    int m_retries; // the retries run in a row; a reply, a new language or a reconnect starts the count again
    QStringList m_toTranslate;
    QTimer m_trSoon; // single shot, 200 ms: a screenful of rows is one request
    qint64 m_floor; // the oldest verified message id: older rows are not shown
    bool m_floorKnown;
    int m_seenFirst; // the first visible entry the list last reported (nearTop), whatever the model's state; -1 before any
    // Newest id of the verified run that starts at m_floor (0 for none): a chat.open page that reaches it extends the run, else it
    // is a gap (takeOpen).
    qint64 m_top;
    bool m_more;
    bool m_starved; // the last loadPage found no row
    bool m_loading;
    // m_there: whether files exist (fileThere), as a worker found them; m_toCheck, m_checking: paths waiting and on the worker;
    // m_goneOf: paths found missing, rechecked when the engine rewrites the row.
    // ponytail: a file the engine deletes while the chat is open (its cache cap) is taken as there until the chat opens again.
    QHash<QString, bool> m_there;
    QHash<QString, QStringList> m_toCheck;
    QHash<QString, QStringList> m_checking;
    QHash<QString, QStringList> m_goneOf;
    QFutureWatcher<QHash<QString, bool> > *m_checker;
    QTimer m_checkSoon; // single shot, 0 ms: the paths a select() queued go to the worker together
    bool fileThere(const QString &path, const QString &id);
    int m_openLimit;
    QString m_unreadId;
    QString m_openId;
    QString m_historyId;
    QElapsedTimer m_historyAt;
    bool m_restPending; // a budgeted first page stopped early: loadRest reads the rest (nearTop and fillShort wait for it)
    QTimer m_restTimer;
    QTimer m_edgeSync;
    QTimer m_historyRetry;
    QString m_bridgeId;
    QElapsedTimer m_bridgeAt;
    int m_bridgePages;
    qint64 m_bridgeNewest; // the newest id of the chat.open page that started the bridge
    qint64 m_bridgeBefore; // the before of the bridge's last request
    // Nothing older than the divider shows until the page has scrolled (releaseOlder): scrollToItem doesn't say where it leaves an item.
    bool m_holdOlder;
    bool m_window; // window mode (the class comment): the rows from m_floor to the newest loaded, not the newest end
    QString m_jumpWindow; // the message a jump window was opened at, "" none; a jump to it that finds nothing gives up instead of opening again
    bool m_newerMore;
    qint64 m_readInbox; // chats.read_inbox when the window was chosen: the window starts after it
    QString m_newerId;
    QElapsedTimer m_newerAt;
    QTimer m_windowGiveUp;
    QTimer m_expiry;
    QTimer m_liveTick;
    int m_low; // the lowest visible entry the list last reported: whether the bottom is within reach
    QList<Msg> m_all;
    QSet<QString> m_hidden;
    QSet<QString> m_revealed;
    QSet<QString> m_asked;
    QHash<QString, QString> m_stickerAsks;
    QSet<QString> m_stickerFailed; // the stickers whose file the engine could not get: their word, not a spinner
    QHash<QString, QString> m_refetch;
    QSet<QString> m_askedMaps; // the locations' maps asked for, by id "@" lat "," lon: a live location's every point once
    QHash<QString, QString> m_lastMap; // the map a location's card last showed, by message id: kept while a new point's comes
    QHash<QString, Sender> m_senders;
    QSet<QString> m_sendersAsked;
    QSet<QString> m_sendersWanted;
    QHash<QString, QStringList> m_senderAsks;
    QList<Entry> m_entries;
    // By message id, made with m_entries (rebuild): its index in m_all, and the entry that shows it (an album's for a member).
    QHash<QString, int> m_rowOf;
    QHash<QString, int> m_entryOf;
    // The picture files asked for (Msg::need, data()), with the ids of the rows waiting for each.
    QHash<QString, QSet<QString> > m_waiting;
    void askNeed(Msg &m);
    bb::system::LocaleHandler m_region;
    QLocale m_locale;
    QString m_clock;
    uint m_now;
    QHash<int, QString> m_longDays;
    QHash<int, QString> m_dayTitles;
    int m_titlesDay; // today's julian day when m_dayTitles was filled: "Today" moves at midnight
    QList<Local> m_locals;
    QTimer m_localExpiry;
    int m_localCount;
    // Ours sent while the chat is open keep the ts and day they first sorted by, by id, through their local, temporary and final
    // rows and every later read.
    QHash<QString, QPair<qint64, int> > m_place;

    // The reads (MessageLoading.cpp).
    QList<Work> m_jobs;
    Work m_current;          // the job being read or built
    bool m_reading;
    qint64 m_serial;
    int m_gen;               // the loaded rows' generation: dropLoaded raises it
    int m_scanGen;
    MessageRead m_result;
    QList<Msg> m_prepared;
    int m_built;
    QTimer m_backoff;
    int m_retryMs;
    QTimer m_metaWait;
    QElapsedTimer m_born;
    QElapsedTimer m_firstAt;
    bool m_metaKnown;
    int m_unreadCount;
    int m_mentions;
    int m_reactions;
    QStringList m_heldIds;  // onMsgs while loading: read when loaded()
    QSet<QString> m_dirty;  // ids waiting to be read again (reread)
    QStringList m_dirtyIds;
    int m_unreadLeft;      // pages still to read back to the first unread (the spinner stays)
    bool m_firstAtNewest;  // the first page opened at the newest message (loadRest follows)
    bool m_pageForce;      // a page asked with force while one was on its way
    QHash<QString, qint64> m_handoffs; // temporary rows gone from chats.db waiting for their final row (merge), since when
    QTimer m_handoffTimer;
    QString m_seek;        // the message reveal() is looking for in chats.db
    QString m_sought;      // the last one it looked for and didn't find to show
    // reload's scan (takeScan).
    struct Scan
    {
        bool on;
        bool started;
        MessagePage::Cursor from;
        MessagePage::Cursor to;
        QSet<QString> unseen;
        QStringList verify;
        Scan() : on(false), started(false) {}
    } m_scan;
    void keepPlace(Msg &m, const Msg &old);
    void placed(Msg &m) const;
};

#endif
