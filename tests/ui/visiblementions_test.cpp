#include "VisibleMentions.h"

#include <cassert>

struct Row {
    QString key;
    int msg;
    QList<int> members;
};

struct Message {
    QString id;
    bool unreadMention;
};

int main()
{
    const QList<Message> messages = {{"10", true}, {"11", true}, {"12", false}, {"13", true}, {"14", false}};
    const QList<Row> rows = {{"14", 4, {}}, {"13", 3, {}}, {"unread", -1, {}},
                             {"album:11", 1, {1, 2}}, {"10", 0, {}}};
    QHash<QString, float> heights = {{"14", 80}, {"13", 100}, {"unread", 30}, {"album:11", 300}, {"10", 80}};
    using VisibleMentions::find;
    // At the live end, the newest row has no mention. A preloaded card beyond the divider is offscreen.
    assert(find(rows, messages, 0, 80, false, heights).isEmpty());
    assert(find(rows, messages, 0, 210, false, heights) == QStringList("13"));
    assert(find(rows, messages, 0, 250, false, heights) == (QStringList() << "13" << "11"));
    // Scrolling into older history skips the newer cards. Only the mentioned album member counts.
    assert(find(rows, messages, 2, 300, false, heights) == QStringList("11"));
    assert(find(rows, messages, 3, 250, true, heights) == (QStringList() << "11" << "10"));
    assert(find(rows, messages, -1, 300, true, heights).isEmpty());
    assert(find(rows, messages, 1, 0, true, heights).isEmpty());
    heights.remove("unread");
    assert(find(rows, messages, 0, 500, false, heights) == QStringList("13"));
    return 0;
}
