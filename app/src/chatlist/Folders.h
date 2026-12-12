#ifndef FOLDERS_H
#define FOLDERS_H

#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// What a worker read from chats.db for the tab strip.
struct FolderRead
{
    FolderRead() : ok(false), tags(false) {}
    bool ok;
    QVariantList tabs;
    bool tags;
};

// The chat folders for the tab strip and the row menu. The strip's tabs are read on a worker, one read at a time.
class Folders : public QObject
{
    Q_OBJECT
    // One map per tab in display order: {id, name, unread, loud, shareable}. All chats is id 0 with name "": QML words it.
    // unread counts the chats with something unread, loud says one of them is not muted or has a mention.
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)
    // The number of folders: 0 hides the strip.
    Q_PROPERTY(int count READ count NOTIFY tabsChanged)
    // Whether the chat rows show their folders' tags.
    Q_PROPERTY(bool tagsOn READ tagsOn NOTIFY tabsChanged)
    // askOptions()'s last answer: {jid, add (the ids of the folders the chat can be added to), n (a count, so two equal
    // answers still differ)}. A property, not a signal: a list's binding ends with the list.
    Q_PROPERTY(QVariantMap answer READ answer NOTIFY answerChanged)
public:
    explicit Folders(EngineLink *engine, QObject *parent = 0);

    QVariantList tabs() const { return m_read.tabs; }
    int count() const { return qMax(0, m_read.tabs.size() - 1); }
    bool tagsOn() const { return m_read.tags; }
    QVariantMap answer() const { return m_answer; }

    // The ids of the folders that hold the chat. Reads on the calling thread: for a menu that is opening.
    Q_INVOKABLE QVariantList memberOf(const QString &jid);
    Q_INVOKABLE void setChat(int folder, const QString &jid, bool in);
    // Answered in `answer`.
    Q_INVOKABLE void askOptions(const QString &jid);
    // folder 0: every chat of the main list.
    Q_INVOKABLE void readAll(int folder);
    Q_INVOKABLE void remove(int folder);
    // FolderTabs::moved of the tabs.
    Q_INVOKABLE QVariantMap moved(int index, int delta) const;

signals:
    void tabsChanged();
    void answerChanged();

private slots:
    void refresh();
    void onChats();
    void onFullscreenChanged();
    void onDone();
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);

private:
    QPointer<EngineLink> m_engine;
    FolderRead m_read;
    QFutureWatcher<FolderRead> m_watcher;
    QTimer m_soon;
    bool m_reading;
    bool m_again;   // asked while a read was out
    bool m_stale;   // asked while the app was not in front
    QHash<QString, QString> m_asked; // folder.chat.options request id -> the chat
    QVariantMap m_answer;
};

#endif
