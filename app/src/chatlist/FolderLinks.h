#ifndef FOLDERLINKS_H
#define FOLDERLINKS_H

#include "chatlist/FolderCalls.h"

#include <QVariantList>

// A shared folder's invite links and the joining of one, made by QML in a page's attachedObjects.
class FolderLinks : public FolderCalls
{
    Q_OBJECT
    Q_PROPERTY(bool loaded READ loaded NOTIFY linksChanged)
    // folder.links' [{link, name, chats: [{jid, name, kind}]}].
    Q_PROPERTY(QVariantList links READ links NOTIFY linksChanged)
public:
    explicit FolderLinks(QObject *parent = 0);

    bool loaded() const { return m_loaded; }
    QVariantList links() const { return m_links; }

    Q_INVOKABLE void load(int folder);
    Q_INVOKABLE void askOptions(int folder);
    // link "" makes a new link; the links are read again when it is done.
    Q_INVOKABLE void save(int folder, const QString &link, const QString &name, const QVariantList &chats);
    Q_INVOKABLE void remove(int folder, const QString &link);
    // chats: the jids of an offer's `missing` to join; joined() when done.
    Q_INVOKABLE void join(const QString &link, const QVariantList &chats);
    Q_INVOKABLE void askNews(int folder);
    Q_INVOKABLE void newsDone(int folder, const QVariantList &chats);
    Q_INVOKABLE void copy(const QString &text);

signals:
    void linksChanged();
    // The folder's chats a link may share: [{jid, name, kind}].
    void options(const QVariantList &chats);
    void news(int folder, const QVariantList &chats);
    void joined();

protected:
    void answered(const QString &cmd, const QVariantMap &args, const QVariant &result);

private:
    bool m_loaded;
    QVariantList m_links;
};

#endif
