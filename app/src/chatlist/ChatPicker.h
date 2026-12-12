#ifndef CHATPICKER_H
#define CHATPICKER_H

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <QFutureWatcher>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// A tick list of chats (PickChatsPage): every chat of chats.db, or the list an engine reply gave. m_chosen survives a filter,
// and holds jids that are not in the list too: a folder may include a chat that is not in the chat list.
class ChatPicker : public QObject
{
    Q_OBJECT
    // Rows: jid, kind, name, initials, color, photo, chosen.
    Q_PROPERTY(bb::cascades::DataModel *model READ model CONSTANT)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    // The filter's count, apart from the model's size: a binding doesn't re-read size().
    Q_PROPERTY(int shown READ shown NOTIFY shownChanged)
    Q_PROPERTY(int chosenCount READ chosenCount NOTIFY chosenChanged)
public:
    explicit ChatPicker(QObject *parent = 0);

    bb::cascades::DataModel *model() const { return m_model; }
    bool loaded() const { return m_loaded; }
    int shown() const { return m_model->size(); }
    int chosenCount() const { return m_chosen.size(); }

    // Reads chats.db on a worker.
    Q_INVOKABLE void loadAll(const QVariantList &chosenJids);
    // chats: [{jid, name, kind}] of an engine reply.
    Q_INVOKABLE void loadList(const QVariantList &chats, const QVariantList &chosenJids);
    // A word of the name starts with text, ignoring case; "" shows all.
    Q_INVOKABLE void filter(const QString &text);
    // Redraws just that row.
    Q_INVOKABLE void toggle(const QVariantList &indexPath);
    // In the order they were ticked, the ones given to load first.
    Q_INVOKABLE QStringList chosen() const { return m_order; }
    // [{jid, name, kind}] of the chosen ones the list holds.
    Q_INVOKABLE QVariantList chosenChats() const;

signals:
    void loadedChanged();
    void shownChanged();
    void chosenChanged();

private slots:
    void onRead();

private:
    void setChosen(const QVariantList &jids);
    void fill(const QVariantList &chats);

    bb::cascades::ArrayDataModel *m_model;
    QFutureWatcher<QVariantList> m_watcher;
    QVariantList m_all;
    QString m_text;
    QSet<QString> m_chosen;
    QStringList m_order;
    bool m_loaded;
};

#endif
