#ifndef FOLDEREDITOR_H
#define FOLDEREDITOR_H

#include "chatlist/FolderCalls.h"

#include <QStringList>
#include <QVariantList>

// One chat folder's definition and the requests on the list of folders, made by QML in a page's attachedObjects.
class FolderEditor : public FolderCalls
{
    Q_OBJECT
    Q_PROPERTY(bool loaded READ loaded NOTIFY folderChanged)
    // folder.get's reply, each chat of included and excluded with initials and color as the chat rows have them.
    Q_PROPERTY(QVariantMap folder READ folder NOTIFY folderChanged)
    // folder.recommended's [{n, name, desc}].
    Q_PROPERTY(QVariantList recommended READ recommended NOTIFY recommendedChanged)
    // The seven folder colours as "#RRGGBB", in the id order 0..6 that folder.save takes.
    Q_PROPERTY(QStringList colors READ colors CONSTANT)
public:
    explicit FolderEditor(QObject *parent = 0);

    bool loaded() const { return m_loaded; }
    QVariantMap folder() const { return m_folder; }
    QVariantList recommended() const { return m_recommended; }
    QStringList colors() const;

    // 0 is a new folder: loaded at once, empty.
    Q_INVOKABLE void load(int folder);
    // folder.save's arguments; saved() when done.
    Q_INVOKABLE void save(const QVariantMap &definition);
    // leave: the chats of a shared folder to leave with it.
    Q_INVOKABLE void remove(int folder, const QVariantList &leave);
    Q_INVOKABLE void askLeave(int folder);
    // ids: every folder's id in the new order; main: where All chats goes among them.
    Q_INVOKABLE void order(const QVariantList &ids, int main);
    Q_INVOKABLE void setTags(bool on);
    Q_INVOKABLE void askRecommended();
    Q_INVOKABLE void addRecommended(int n);

signals:
    void folderChanged();
    void recommendedChanged();
    void saved(int folder);
    void removed();
    // The chats Telegram suggests leaving with a shared folder: [{jid, name, kind}].
    void leaveOptions(const QVariantList &chats);

protected:
    void answered(const QString &cmd, const QVariantMap &args, const QVariant &result);

private:
    QVariantList withTiles(const QVariantList &chats) const;

    bool m_loaded;
    QVariantMap m_folder;
    QVariantList m_recommended;
};

#endif
