#include "chatlist/FolderEditor.h"

#include "core/colors.h"

FolderEditor::FolderEditor(QObject *parent)
    : FolderCalls(parent)
    , m_loaded(false)
{
}

QStringList FolderEditor::colors() const
{
    QStringList list;
    for (int i = 0; i < kSenderCount; ++i)
        list << kSenders[i];
    return list;
}

QVariantList FolderEditor::withTiles(const QVariantList &chats) const
{
    QVariantList out;
    foreach (const QVariant &v, chats) {
        QVariantMap c = v.toMap();
        c["initials"] = initials(c["name"].toString());
        c["color"] = pickColor(c["jid"].toString(), kSenders, kSenderCount);
        out << c;
    }
    return out;
}

void FolderEditor::load(int folder)
{
    if (folder != 0) {
        QVariantMap args;
        args["folder"] = folder;
        send("folder.get", args);
        return;
    }
    QVariantMap empty;
    empty["name"] = QString();
    empty["color"] = -1;
    empty["shareable"] = false;
    const char *const switches[] = { "contacts", "nonContacts", "bots", "groups", "channels", "noMuted", "noRead",
                                     "noArchived" };
    for (unsigned i = 0; i < sizeof switches / sizeof *switches; ++i)
        empty[switches[i]] = false;
    empty["included"] = QVariantList();
    empty["excluded"] = QVariantList();
    m_folder = empty;
    m_loaded = true;
    emit folderChanged();
}

void FolderEditor::save(const QVariantMap &definition)
{
    send("folder.save", definition);
}

void FolderEditor::remove(int folder, const QVariantList &leave)
{
    QVariantMap args;
    args["folder"] = folder;
    if (!leave.isEmpty())
        args["leave"] = leave;
    send("folder.delete", args);
}

void FolderEditor::askLeave(int folder)
{
    QVariantMap args;
    args["folder"] = folder;
    send("folder.leave.options", args);
}

void FolderEditor::order(const QVariantList &ids, int main)
{
    QVariantMap args;
    args["ids"] = ids;
    args["main"] = main;
    send("folder.order", args);
}

void FolderEditor::setTags(bool on)
{
    QVariantMap args;
    args["on"] = on;
    send("folder.tags", args);
}

void FolderEditor::askRecommended()
{
    send("folder.recommended");
}

void FolderEditor::addRecommended(int n)
{
    QVariantMap args;
    args["n"] = n;
    send("folder.recommended.add", args);
}

void FolderEditor::answered(const QString &cmd, const QVariantMap &, const QVariant &result)
{
    const QVariantMap map = result.toMap();
    if (cmd == "folder.get") {
        m_folder = map;
        m_folder["included"] = withTiles(map["included"].toList());
        m_folder["excluded"] = withTiles(map["excluded"].toList());
        m_loaded = true;
        emit folderChanged();
    } else if (cmd == "folder.save" || cmd == "folder.recommended.add") {
        emit saved(map["folder"].toInt());
    } else if (cmd == "folder.delete") {
        emit removed();
    } else if (cmd == "folder.leave.options") {
        emit leaveOptions(map["chats"].toList());
    } else if (cmd == "folder.recommended") {
        m_recommended = map["folders"].toList();
        emit recommendedChanged();
    }
}
