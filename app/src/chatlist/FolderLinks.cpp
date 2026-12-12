#include "chatlist/FolderLinks.h"

#include <bb/system/Clipboard>

FolderLinks::FolderLinks(QObject *parent)
    : FolderCalls(parent)
    , m_loaded(false)
{
}

void FolderLinks::load(int folder)
{
    QVariantMap args;
    args["folder"] = folder;
    send("folder.links", args);
}

void FolderLinks::askOptions(int folder)
{
    QVariantMap args;
    args["folder"] = folder;
    send("folder.link.options", args);
}

void FolderLinks::save(int folder, const QString &link, const QString &name, const QVariantList &chats)
{
    QVariantMap args;
    args["folder"] = folder;
    if (!link.isEmpty())
        args["link"] = link;
    args["name"] = name;
    args["chats"] = chats;
    send("folder.link.save", args);
}

void FolderLinks::remove(int folder, const QString &link)
{
    QVariantMap args;
    args["folder"] = folder;
    args["link"] = link;
    send("folder.link.delete", args);
}

void FolderLinks::join(const QString &link, const QVariantList &chats)
{
    QVariantMap args;
    args["link"] = link;
    args["chats"] = chats;
    send("folder.join", args);
}

void FolderLinks::askNews(int folder)
{
    QVariantMap args;
    args["folder"] = folder;
    send("folder.news", args);
}

void FolderLinks::newsDone(int folder, const QVariantList &chats)
{
    QVariantMap args;
    args["folder"] = folder;
    args["chats"] = chats;
    send("folder.news.done", args);
}

void FolderLinks::copy(const QString &text)
{
    bb::system::Clipboard clipboard;
    clipboard.clear();
    clipboard.insert("text/plain", text.toUtf8());
}

void FolderLinks::answered(const QString &cmd, const QVariantMap &args, const QVariant &result)
{
    const QVariantMap map = result.toMap();
    if (cmd == "folder.links") {
        m_links = map["links"].toList();
        m_loaded = true;
        emit linksChanged();
    } else if (cmd == "folder.link.options") {
        emit options(map["chats"].toList());
    } else if (cmd == "folder.link.save" || cmd == "folder.link.delete") {
        load(args["folder"].toInt());
    } else if (cmd == "folder.news") {
        emit news(args["folder"].toInt(), map["chats"].toList());
    } else if (cmd == "folder.join" || cmd == "folder.news.done") {
        emit joined();
    }
}
