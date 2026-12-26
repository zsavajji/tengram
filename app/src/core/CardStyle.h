#ifndef CARDSTYLE_H
#define CARDSTYLE_H

#include "core/drawable.h"

#include <bb/cascades/Color>
#include <bb/cascades/Control>
#include <bb/cascades/FontSize>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/Label>
#include <bb/cascades/LayoutOrientation>
#include <bb/cascades/ListView>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/StackLayout>
#include <bb/cascades/StackLayoutProperties>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TextStyle>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/UIConfig>
#include <bb/cascades/VerticalAlignment>
#include <bb/device/DisplayInfo>
#include <QCoreApplication>
#include <QMetaObject>
#include <QString>
#include <QUrl>
#include <QVariant>

// Reads the chat page's list properties the cards depend on, and setters every card repeats.
namespace Card {

// Text sizes in percent of the emoji style.
inline int bodySize(bb::cascades::ListView *list) { return list->property("bodySize").toInt(); }
inline int smallSize(bb::cascades::ListView *list) { return list->property("smallSize").toInt(); }
inline float textScale(bb::cascades::ListView *list) { return list->property("textScale").toFloat(); }
inline bool isRound(bb::cascades::ListView *list) { return list->property("round").toBool(); }
inline QString quoteTint(bb::cascades::ListView *list) { return list->property("quoteTint").toString(); }
inline QString pressColor(bb::cascades::ListView *list) { return list->property("pressColor").toString(); }
inline QString secretColor(bb::cascades::ListView *list) { return list->property("secretColor").toString(); }
inline QString inColor(bb::cascades::ListView *list) { return list->property("inColor").toString(); }
inline QString outColor(bb::cascades::ListView *list) { return list->property("outColor").toString(); }
inline QString outMeta(bb::cascades::ListView *list) { return list->property("outMeta").toString(); }
inline QString serviceColor(bb::cascades::ListView *list) { return list->property("serviceColor").toString(); }
// The page colour behind the cards: picture corner masks take it.
inline QString pageColor(bb::cascades::ListView *list) { return list->property("pageColor").toString(); }
inline QString foundId(bb::cascades::ListView *list) { return list->property("foundId").toString(); }
inline bb::cascades::TextStyle emojiStyle(bb::cascades::ListView *list)
{
    return list->property("emojiStyle").value<bb::cascades::TextStyle>();
}

// "#RRGGBB" or "#AARRGGBB"; six digits are opaque.
inline bb::cascades::Color color(const QString &hex)
{
    bool ok = false;
    unsigned int argb = hex.mid(1).toUInt(&ok, 16);
    if (!ok)
        return bb::cascades::Color();
    if (hex.size() == 7)
        argb |= 0xFF000000u;
    return bb::cascades::Color::fromARGB(argb);
}

inline void style(bb::cascades::Label *label, bb::cascades::ListView *list, int percent)
{
    bb::cascades::TextStyleDefinition *s = label->textStyle();
    s->setBase(emojiStyle(list));
    s->setFontSize(bb::cascades::FontSize::PercentageValue);
    s->setFontSizeValue(percent);
    label->setTextFormat(bb::cascades::TextFormat::Plain);
}

// QML functions take and return a QVariant; up to three arguments.
inline QVariant call(bb::cascades::ListView *list, const char *fn, const QVariant &a = QVariant(),
                     const QVariant &b = QVariant(), const QVariant &c = QVariant())
{
    QVariant result;
    if (c.isValid())
        QMetaObject::invokeMethod(list, fn, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, a),
                                  Q_ARG(QVariant, b), Q_ARG(QVariant, c));
    else if (b.isValid())
        QMetaObject::invokeMethod(list, fn, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, a),
                                  Q_ARG(QVariant, b));
    else if (a.isValid())
        QMetaObject::invokeMethod(list, fn, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, a));
    else
        QMetaObject::invokeMethod(list, fn, Q_RETURN_ARG(QVariant, result));
    return result;
}

// Keeps the .ts entries of the QML file that had the qsTr.
inline QString tr(const char *context, const char *source)
{
    return QCoreApplication::translate(context, source);
}

inline QUrl url(const char *source)
{
    return QUrl(QString::fromLatin1(source));
}

inline void quota(bb::cascades::Control *control, float share)
{
    bb::cascades::StackLayoutProperties *p = new bb::cascades::StackLayoutProperties();
    p->setSpaceQuota(share);
    control->setLayoutProperties(p);
}

inline bb::cascades::StackLayout *across()
{
    bb::cascades::StackLayout *layout = new bb::cascades::StackLayout();
    layout->setOrientation(bb::cascades::LayoutOrientation::LeftToRight);
    return layout;
}

// ponytail: the width at start; a rotating phone would want the list's.
inline int screen()
{
    static const int width = bb::device::DisplayInfo().pixelSize().width();
    return width;
}

// 80 % of the screen.
inline float width(bb::cascades::UIConfig *) { return 0.8f * screen(); }

// Grows with the text size; wider in Round mode, where the corners crowd the text.
inline float side(bb::cascades::UIConfig *ui, float scale, bool round)
{
    return ui->du((round ? 2 : 1.5) * scale) + ui->px(2);
}

// The rounded box of a small chip on a picture (its time, a video's length), first in its DockLayout under the text. The chip is lower
// than pill.amd's own corners but on the Passport.
inline bb::cascades::ImageView *pill(const char *tint)
{
    bb::cascades::ImageView *view = new bb::cascades::ImageView();
    view->setHorizontalAlignment(bb::cascades::HorizontalAlignment::Fill);
    view->setVerticalAlignment(bb::cascades::VerticalAlignment::Fill);
    view->setScalingMethod(bb::cascades::ScalingMethod::Fill);
    view->setLoadEffect(bb::cascades::ImageViewLoadEffect::None);
    view->setImageSource(url(screen() >= 1440 ? "asset:///images/pill.amd" : "asset:///images/pill_s.amd"));
    view->setFilterColor(color(QString::fromLatin1(tint)));
    return view;
}

}

#endif
