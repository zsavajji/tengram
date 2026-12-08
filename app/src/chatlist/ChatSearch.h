#ifndef CHATSEARCH_H
#define CHATSEARCH_H

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// The search page's lists: Telegram's own search. Made by QML in the page's attachedObjects, so no engine connection outlives the page.
class ChatSearch : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // The tab searched: chats, channels or apps. A change searches again.
    Q_PROPERTY(QString tab READ tab WRITE setTab)
    // A change searches 300 ms after the last one, an empty one at once.
    Q_PROPERTY(QString query READ query WRITE setQuery)
    // The list under the field, drawn by ChatRows: rows {jid, kind, name, initials, color, photo, username, member, preview} under
    // header rows {header, clear}. A model, so a photo that arrives later replaces its row alone. No text: the recent chats under
    // "Recent" (clear: true). With text: local results, then global ones, then (Chats tab) message search under "Messages": rows
    // {msg: true, jid, id, name, initials, color, photo, preview, time, kind}, `preview` the sender's name and the line around the
    // word found, `kind` 1 when there is a sender (the row colours its name); more() adds the next page.
    Q_PROPERTY(bb::cascades::DataModel *results READ results CONSTANT)
    // The suggested people (or channels, or bots) shown with no text: {jid, kind, name, first, initials, color, photo, username,
    // member}. Empty while there is text.
    Q_PROPERTY(bb::cascades::DataModel *top READ top CONSTANT)
    // busy: a search is out (a next page too). searched: a reply came for the current text and tab. empty, hasTop: the models have no rows.
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool searched READ searched NOTIFY stateChanged)
    Q_PROPERTY(bool empty READ empty NOTIFY stateChanged)
    Q_PROPERTY(bool hasTop READ hasTop NOTIFY stateChanged)
public:
    explicit ChatSearch(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QString tab() const { return m_tab; }
    void setTab(const QString &tab);
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    bb::cascades::DataModel *results() const { return m_results; }
    bb::cascades::DataModel *top() const { return m_top; }
    bool busy() const { return !m_id.isEmpty() || !m_msgId.isEmpty(); }
    bool searched() const { return m_searched && m_msgId.isEmpty(); }
    bool empty() const { return m_results->size() == 0; }
    bool hasTop() const { return m_top->size() > 0; }

    // Searches now (the page's first search); nothing without an engine.
    Q_INVOKABLE void ask();
    // The next page of the messages, asked as the list reaches its end; nothing when none is left or one is out.
    Q_INVOKABLE void more();
    // The chat was opened from a result: Telegram puts it first among the recent ones.
    Q_INVOKABLE void remember(const QString &jid);
    Q_INVOKABLE void clearRecent();

signals:
    void stateChanged();

private slots:
    void send();
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailure();
    void onEngine();
    void onPhoto(const QString &jid, const QString &path);
    void onPictures(const QStringList &ids);

private:
    QVariantMap base(const QVariantMap &chat) const;
    QString sub(const QVariantMap &chat) const;
    void addRows(QVariantList &rows, const QString &header, bool clear, const QVariantList &chats) const;
    void takeMessages(const QVariantMap &r);
    void dropMessages();
    void showHeld();

    QPointer<EngineLink> m_engine;
    QString m_tab;
    QString m_query;
    bb::cascades::ArrayDataModel *m_results;
    bb::cascades::ArrayDataModel *m_top;
    QString m_id; // the search.chats awaited; "" for none, and what was sent for an older text or tab is dropped
    int m_chatRows; // how many rows at the model's start are search.chats's; the "Messages" header and its rows follow
    QString m_msgId; // the search.messages awaited; "" for none, dropped as m_id is
    bool m_msgFirst; // the one out is the first page: it replaces the message rows, a next one adds to them
    QString m_next; // the offset of the messages' next page; "" when there is none
    QVariantMap m_held; // a first page of messages that came before the chats: shown right after them
    bool m_searched;
    QTimer m_timer;
};

#endif
