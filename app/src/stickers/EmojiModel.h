#ifndef EMOJIMODEL_H
#define EMOJIMODEL_H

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
    // The emoji a typed name or shortcode finds (EmojiSearch.h), {emoji, image, code}: code its shortcode, without colons.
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
};

#endif
