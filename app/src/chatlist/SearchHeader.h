#ifndef SEARCHHEADER_H
#define SEARCHHEADER_H

#include <bb/cascades/CustomControl>
#include <QVariantMap>

namespace bb {
namespace cascades {
class KeyEvent;
class Label;
class ListView;
}
}

// A header of the search page's results (a ChatRows type "header" in a list with searchList set): its text, and "Clear all" at the
// right on the recent chats' header. A Label of its own, so the trackpad reaches it; a touch leaves the search field's focus alone.
class SearchHeader : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    SearchHeader(bb::cascades::ListView *list);

    // {header, clear}.
    void show(const QVariantMap &row);

private slots:
    void onFocus(bool focused);
    void onTap();
    void onKey(bb::cascades::KeyEvent *event);

private:
    bb::cascades::ListView *m_list;
    bb::cascades::Label *m_text;
    bb::cascades::Label *m_clear;
};

#endif
