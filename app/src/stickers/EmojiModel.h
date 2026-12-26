#ifndef EMOJIMODEL_H
#define EMOJIMODEL_H

#include "stickers/EmojiSearch.h"

#include <bb/cascades/DataModel>
#include <QList>
#include <QStringList>
#include <QVariantList>

// The groups of emojiTable.h behind a "Recent" group at [g]; an emoji is its child [g, i]: {emoji, image}, image the PNG
// cell, so a cell is never text.
class EmojiModel : public bb::cascades::DataModel
{
    Q_OBJECT
public:
    explicit EmojiModel(QObject *parent = 0);

    int childCount(const QVariantList &indexPath);
    bool hasChildren(const QVariantList &indexPath);
    QString itemType(const QVariantList &indexPath);
    QVariant data(const QVariantList &indexPath);

    // Puts the emoji first in the saved recents. The model stays, so the grid doesn't move under the finger; refresh()
    // shows them.
    Q_INVOKABLE void use(const QString &emoji);
    Q_INVOKABLE void refresh();
    // {title, image} per group, Recent first.
    Q_INVOKABLE QVariantList groups();
    // The emoji a typed name or shortcode finds, in English or the phone's language (EmojiSearch.h): {emoji, image}.
    Q_INVOKABLE QVariantList search(const QString &typed, int limit);
    // "heart" (of ":heart:") -> the emoji, "" for none.
    Q_INVOKABLE QString byCode(const QString &code);
    // core/drawable.h, for a QML Label.
    Q_INVOKABLE QString drawable(const QString &text);

private:
    QStringList m_titles;
    QStringList m_icons;
    QList<QStringList> m_emoji; // [0] is Recent as of the last refresh()
    QStringList m_recent;
    std::vector<EmojiSearch::Local> m_local; // read at the first search; empty in English
    bool m_localRead;
};

#endif
