#ifndef SHAREDMEDIA_H
#define SHAREDMEDIA_H

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <bb/system/LocaleHandler>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// A chat's shared media (SharedMediaPage): the tabs' counts and one tab's messages, a page at a time, newest first. Made by QML
// in the page's attachedObjects so no engine connection outlives the page.
// It stays current: a msgs event naming a message newer than the list's newest asks the first page again, 400 ms later, and merges it.
class SharedMedia : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // The tab's items, newest first (see items()).
    Q_PROPERTY(bb::cascades::DataModel *model READ model CONSTANT)
    // shared.counts' answer: {media, files, links, music, voice}; empty until it comes (and when the chat has none to ask).
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY countsChanged)
    // A page is being asked for.
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    // The last page asked for failed.
    Q_PROPERTY(bool failed READ failed NOTIFY loadingChanged)
    // The model's size as a property: a binding doesn't re-read size().
    Q_PROPERTY(bool empty READ empty NOTIFY emptyChanged)
public:
    explicit SharedMedia(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    bb::cascades::DataModel *model() const { return m_model; }
    QVariantMap counts() const { return m_counts; }
    bool loading() const { return !m_listId.isEmpty() || m_reading; }
    bool failed() const { return m_failed; }
    bool empty() const { return m_model->size() == 0; }

    // shared.counts
    Q_INVOKABLE void count(const QString &chat);
    // Empties the model and asks the tab's first page.
    Q_INVOKABLE void open(const QString &chat, const QString &tab);
    // The next page; nothing while one is asked for or when there is none.
    Q_INVOKABLE void more();
    // topics.name, "" when chats.db has no such row.
    Q_INVOKABLE QString topicName(const QString &chat, int topic) const;
    // To the clipboard.
    Q_INVOKABLE void copy(const QString &text);

signals:
    void countsChanged();
    void loadingChanged();
    void emptyChanged();
    // voice.play's answer (any on this link), for the page's VoicePlayer, which knows its own request.
    void voiceReady(const QString &id, const QString &path);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailed(const QString &id, const QString &cmd, const QString &code);
    void onMsgs(const QString &chat, const QStringList &ids);
    void onPreviews(const QStringList &ids);
    void askHead();
    void readSome();

private:
    void ask();
    void refresh(const QString &id);
    bool setTile(const QString &id);
    void checkEmpty();
    void hold(const QString &id);
    void recount();
    void mergeHead(const QStringList &ids, const QString &next);
    // The id's run of items in the model: where it starts and how many; false when it has none.
    bool run(const QString &id, int &first, int &n) const;
    // The row's items: one for a message, one for each link of a message in the Links tab; none when chats.db has no row.
    QVariantList items(const QString &id);

    QPointer<EngineLink> m_engine;
    bb::cascades::ArrayDataModel *m_model;
    QVariantMap m_counts;
    QString m_chat;
    QString m_tab;
    QString m_next;
    QString m_listId;
    // A page that came: its ids still to read, a few a turn of the event loop, and where the page after it starts.
    QStringList m_toRead;
    QString m_readNext;
    bool m_reading;
    qint64 m_readMs;
    int m_readRows;
    qint64 m_listMs;
    int m_turns;
    qint64 m_stageNs[5]; // a page's rows: query, JSON, file checks, fill, tile (items())
    QString m_countId;
    QString m_countChat;
    // The first page asked again for new messages, and the ids it was asked for.
    QString m_headId;
    QSet<QString> m_sent;
    // Ids a msgs event named that the list does not hold and that are newer than its newest.
    QSet<QString> m_fresh;
    qlonglong m_newest;
    QTimer m_headTimer;
    QSet<QString> m_held;
    bool m_done;
    bool m_failed;
    bool m_wasEmpty;
    bb::system::LocaleHandler m_region;
};

#endif
