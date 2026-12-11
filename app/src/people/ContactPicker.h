#ifndef CONTACTPICKER_H
#define CONTACTPICKER_H

#include <bb/cascades/ArrayDataModel>
#include <bb/cascades/DataModel>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// The new chat and new group pages' contacts: contacts.list drawn as chat-list rows, filtered as the user types, ticked
// (m_chosen survives a filter) and created as a group. loadGroup() switches to group-members mode (us left out, toggle()
// stops at 31).
class ContactPicker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // Rows: jid, kind 0, name, initials, color.
    Q_PROPERTY(bb::cascades::DataModel *model READ model CONSTANT)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    // total: all contacts (members other than us in group mode); the filter's count is separate because a binding doesn't
    // re-read size().
    Q_PROPERTY(int total READ total NOTIFY loadedChanged)
    Q_PROPERTY(int shown READ shown NOTIFY shownChanged)
    Q_PROPERTY(int chosenCount READ chosenCount NOTIFY chosenChanged)
    // The most that may be ticked, 0 for no limit (loadGroup sets 31; a bot's users button its own).
    Q_PROPERTY(int limit READ limit WRITE setLimit)
public:
    explicit ContactPicker(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    bb::cascades::DataModel *model() const;
    bool loaded() const;
    int total() const;
    int shown() const;
    int chosenCount() const;
    int limit() const { return m_limit; }
    void setLimit(int limit) { m_limit = limit; }

    Q_INVOKABLE void load();
    // Asks group.info and lists the members but us, with a limit of 31 ticks (a group call's most).
    Q_INVOKABLE void loadGroup(const QString &chat);
    // The people a bot's users button accepts: bot.share.options with args ({chat, id, row, col, text}), its `people` listed as
    // contacts.list's reply is.
    Q_INVOKABLE void loadShare(const QVariantMap &args);
    // A word of the name starts with text, ignoring case; "" shows all.
    Q_INVOKABLE void filter(const QString &text);
    // Redraws just that row. False and unchanged when ticking would pass the limit (none outside group mode).
    Q_INVOKABLE bool toggle(const QVariantList &indexPath);
    // For a story's audience (StoryAudienceSheet); in no order.
    Q_INVOKABLE QStringList chosen() const;
    Q_INVOKABLE void clearChosen();
    // The request's id, "" when the engine isn't connected. The reply comes as groupCreated.
    Q_INVOKABLE QString createGroup(const QString &name);

signals:
    void loadedChanged();
    void shownChanged();
    void chosenChanged();
    // refused: how many the privacy settings kept out.
    void groupCreated(const QString &jid, int refused);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onConnected();
    void onPhoto(const QString &jid, const QString &path);

private:
    void ask();

    QPointer<EngineLink> m_engine;
    bb::cascades::ArrayDataModel *m_model;
    QVariantList m_all;
    QString m_text;
    QString m_askId;
    QString m_chat;
    QVariantMap m_share; // loadShare's args
    int m_limit;
    QString m_createId;
    QSet<QString> m_chosen;
    bool m_loaded;
    bool m_wanted;
};

#endif
