#include "cards/MessageCard.h"

#include <QtCore/qmath.h>

#include <bb/cascades/ActionSet>
#include <bb/cascades/ActivityIndicator>
#include <bb/cascades/ActiveTextHandler>
#include <bb/cascades/ActiveTextTriggeredEvent>
#include <bb/cascades/Button>
#include <bb/cascades/Container>
#include <bb/cascades/DockLayout>
#include <bb/cascades/ContextMenuHandler>
#include <bb/cascades/FadeTransition>
#include <bb/cascades/FontStyle>
#include <bb/cascades/FontWeight>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/Label>
#include <bb/cascades/LabelAutoSizeProperties>
#include <bb/cascades/LayoutUpdateHandler>
#include <bb/cascades/ListView>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/StockCurve>
#include <bb/cascades/SystemDefaults>
#include <bb/cascades/TapHandler>
#include <bb/cascades/TextContentFlag>
#include <bb/cascades/TextContentProperties>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/TranslateTransition>
#include <bb/cascades/UIConfig>
#include <bb/cascades/UIPalette>
#include <bb/cascades/VerticalAlignment>

#include "cards/AlbumBubble.h"
#include "core/CardStyle.h"
#include "cards/MediaBubble.h"
#include "cards/PollBubble.h"
#include "settings/Settings.h"
#include <bb/device/DisplayInfo>
#include "cards/VoiceBubble.h"
#include "media/RoundPicture.h"

using namespace bb::cascades;

QString MessageCard::timeLead() const
{
    const QString ttl = str("ttlText");
    return (ttl.isEmpty() ? QString() : ttl + QString::fromUtf8(" \xC2\xB7 ")) + (flag("starred") ? m_starMark : QString())
           + (flag("translated") ? m_trMark : QString()) + (flag("edited") ? m_edited : QString());
}

void MessageCard::makeBars()
{
    m_barL = new ImageView();
    m_barL->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_barL->setVerticalAlignment(VerticalAlignment::Top);
    m_barL->setPreferredHeight(m_ui->du(1));
    m_barL->setImageSource(Card::url("asset:///images/bar_l.amd"));
    m_barL->setFilterColor(m_ui->palette()->secondaryTextOnPlain());
    m_barR = new ImageView();
    m_barR->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_barR->setVerticalAlignment(VerticalAlignment::Top);
    m_barR->setPreferredHeight(m_ui->du(1));
    m_barR->setImageSource(Card::url("asset:///images/bar_r.amd"));
    m_barR->setFilterColor(Card::color("#1D81B2"));
    m_foot->insert(0, m_barL);
    m_foot->insert(1, m_barR);
}

void MessageCard::makeTimer()
{
    m_timer = new ImageView();
    m_timer->setVerticalAlignment(VerticalAlignment::Center);
    m_timer->setScalingMethod(ScalingMethod::AspectFit);
    m_timer->setLeftMargin(0);
    m_timer->setRightMargin(m_ui->du(0.5));
    m_timer->setImageSource(Card::url("asset:///images/clock.png"));
    m_timer->setPreferredSize(m_ui->du(2.2 * m_scale), m_ui->du(2.2 * m_scale));
    m_timer->setVisible(false);
    m_timeRow->insert(0, m_timer);
}

void MessageCard::fillFoot()
{
    const bool out = flag("out");
    const int state = m_msg.value("state").toInt();
    const QString timeText = timeLead() + str("time");
    if (timeText != m_timeText) {
        m_timeText = timeText;
        m_time->setText(timeText);
    }
    const bool timed = !str("ttlText").isEmpty();
    if (timed && !m_timer)
        makeTimer();
    if (m_timer)
        m_timer->setVisible(timed);
    if (timed)
        m_time->setLeftMargin(0);
    else
        m_time->resetLeftMargin();
    // Where the time goes: on a picture with no caption, at the text's end, under a voice note's waveform, at a sticker's bottom
    // right, or else beside the column's first line. Top-aligned boxes put its baseline above the first line's, scaled with the text size.
    // ponytail: linear in the scale, not measured at 90-140 %.
    const bool small = !m_head && (nameLine() || (!flag("deleted") && m_msg.value("forwarded").toInt() > 0) || !str("quote").isEmpty());
    const bool onPicture = m_head && !m_card->isVisible();
    const bool onSticker = m_media && str("media") == "sticker" && (flag("hasThumb") || !flag("stickerFailed"));
    const bool onAlbum = m_album && !m_msg.value("album").toList().isEmpty() && !flag("albumFiles");
    const int place = onPicture ? 2 : onSticker ? 4 : m_words->isVisible() ? 1 : onAlbum ? 5 : m_voice && flag("voice") ? 3 : 0;
    placeTime(place);
    const bool chip = place == 2 || place == 4 || place == 5;
    const float top = chip ? m_ui->du(0.5) : place == 0 ? m_ui->px((small ? 11 : 16) * m_scale) : 0;
    if (top != m_timeTop) {
        m_timeTop = top;
        m_timeRow->setTopPadding(top);
    }
    const int look = !chip ? 0 : m_round ? 2 : 1;
    if (look != m_timeChip) {
        m_timeChip = look;
        if (look == 2 && !m_timePill) {
            m_timePill = Card::pill("#80000000");
            m_timeBox->insert(0, m_timePill);
        }
        if (m_timePill)
            m_timePill->setVisible(look == 2);
        if (look == 1)
            m_timeBox->setBackground(Card::color("#80000000"));
        else
            m_timeBox->resetBackground();
    }
    const Color quiet = chip ? Color::White
                      : out ? Card::color(Card::outMeta(m_list)) : m_ui->palette()->secondaryTextOnPlain();
    if (!m_timeTinted || quiet != m_timeTint) {
        m_timeTinted = true;
        m_timeTint = quiet;
        m_time->textStyle()->setColor(quiet);
    }
    if (m_timer && timed)
        m_timer->setFilterColor(quiet);

    const bool ticked = out && state < 4;
    m_ticks->setVisible(ticked);
    if (ticked) {
        const int tick = state == 0 ? 0 : state == 1 ? 1 : 2;
        if (tick != m_tick) {
            m_tick = tick;
            m_ticks->setPreferredSize(m_ui->du((tick == 2 ? 3.6 : 2.8) * m_scale), m_ui->du(2.8 * m_scale));
            m_ticks->setImageSource(Card::url(tick == 0 ? "asset:///images/clock.png"
                                        : tick == 1 ? "asset:///images/tick.png" : "asset:///images/ticks.png"));
        }
        if (!m_tickTinted || quiet != m_tickTint) {
            m_tickTinted = true;
            m_tickTint = quiet;
            m_ticks->setFilterColor(quiet);
        }
    }
    if (m_bang)
        m_bang->setVisible(out && state == 4);

    // Without a width cap a long text asks for the whole row and the stack takes the excess from both, so the time is cut.
    if (!m_head) {
        float most = Card::width(m_ui) - 2 * Card::side(m_ui, m_scale, m_round)
                     - (place == 0 ? m_ui->du(1) + timeWidth() : 0);
        if (place == 3)
            most = qMin(most, VoiceBubble::width(m_ui));
        if (most != m_colMax) {
            m_colMax = most;
            m_col->setMaxWidth(most);
        }
    }

    // Round mode: one person's consecutive cards share a tail: only the run's newest keeps it (showTail), and a card under an older
    // one (joined) sits close to it. Square mode has no runs: every card keeps its bar and tail.
    const bool joined = m_round && flag("joined");
    const bool tail = !m_round || tailed();
    static const char *const kRun[] = { "", "_first", "_last", "_mid" }; // by joined * 2 + !tail
    const int shape = !m_round ? 0 : 1 + (out ? 4 : 0) + (joined ? 2 : 0) + (tail ? 0 : 1);
    if (shape != m_shape) {
        ImageView *view = m_bgs[shape];
        if (!view) {
            view = m_shape < 0 ? m_bg : newBackground();
            const QString image = !m_round ? QString::fromLatin1("asset:///images/card.amd")
                                : QString::fromLatin1("asset:///images/card_round_%1%2.amd")
                                      .arg(QString::fromLatin1(out ? "r" : "l"),
                                           QString::fromLatin1(kRun[(shape - 1) & 3]));
            view->setImageSource(Card::url(image.toLatin1().constData()));
            m_bgs[shape] = view;
        }
        if (view != m_bg) {
            m_bg->setVisible(false);
            m_bg = view;
            m_bgKey.clear(); // paintBackground, which follows every fillFoot, shows it in the card's colour
        }
        m_shape = shape;
    }
    const float gap = m_ui->du((joined ? 0.5 : m_round ? 1 : 1.5) * m_scale);
    if (gap != m_gap) {
        m_gap = gap;
        m_root->setTopPadding(gap);
    }

    if (!m_round && !m_barL)
        makeBars();
    if (m_barL) {
        m_barL->setVisible(!out && !m_round);
        m_barR->setVisible(out && !m_round);
    }
    m_foot->setVisible(str("media") != "sticker" && tail);
    m_tailL->setVisible(!out);
    m_tailR->setVisible(out);

    if (m_chip)
        fillChips();
    if (m_comments)
        fillComments();
}

// The time and ticks' width, which can't be asked, reckoned a little over.
// ponytail: a reckoning; a time wider than it (a script with wide digits) touches the text's end.
float MessageCard::timeWidth() const
{
    const bool out = flag("out");
    const int state = m_msg.value("state").toInt();
    const int chars = str("time").size() + timeLead().size();
    return chars * m_ui->du(1.55 * m_scale) + (out && state < 4 ? m_ui->du(1 + 3.6 * m_scale) : 0)
           + (str("ttlText").isEmpty() ? 0 : m_ui->du(2.7 * m_scale))
           + (out && state == 4 ? m_ui->du(4) : 0);
}

void MessageCard::placeTime(int place)
{
    if (place == m_timePlace)
        return;
    Container *const homes[] = { m_card, m_words, m_media ? m_media->stamp() : 0, m_voice ? m_voice->stamp() : 0,
                                 m_media ? m_media->stickerStamp() : 0, m_album ? m_album->stamp() : 0 };
    if (m_timePlace >= 0)
        homes[m_timePlace]->remove(m_timeBox);
    homes[place]->add(m_timeBox);
    m_timePlace = place;

    const bool onPicture = place == 2 || place == 4 || place == 5; // a sticker's and an album's have the picture's chip
    const float chip = onPicture ? m_ui->du(1) : 0;
    m_timeBox->setHorizontalAlignment(place == 1 ? HorizontalAlignment::Right : HorizontalAlignment::Left);
    m_timeBox->setVerticalAlignment(place == 1 ? VerticalAlignment::Bottom : VerticalAlignment::Top);
    m_timeBox->setLeftMargin(place == 0 ? m_ui->du(1) : 0);
    m_timeRow->setLeftPadding(chip);
    m_timeRow->setRightPadding(chip);
    m_timeRow->setBottomPadding(onPicture ? m_ui->du(0.5) : 0);
}

// A new message at the bottom: the page names its row in slideId and the card showing it reports each height it is laid out at
// (slideMeasured); the page slides once the height has held (a text's first layout can come before its lines wrap).
void MessageCard::onLaidOut(const QRectF &frame)
{
    m_laidHeight = frame.height();
    reportSlide(m_list->property("slideId").toString());
}

// Also from show() and MessageCards::slideRow: a card reused at the same size and place isn't laid out again, so it reports its
// last height itself. A text of ours slides in as a local row and the engine's row can take its place before this card is
// measured: the row carries the local id as `local`.
void MessageCard::reportSlide(const QString &id)
{
    m_sliding = !id.isEmpty() && (id == str("id") || id == str("local"));
    if (!m_sliding || m_laidHeight <= 0)
        return;
    Card::call(m_list, "slideMeasured", m_laidHeight);
}

// The page's slide starts: it clears slideId, jumps the list to the bottom and moves it back by the row's height less what the
// cards said they lose (ChatPage's slideIn), in one turn. The card that held its tail drops it now.
void MessageCard::onSlide()
{
    if (!m_list->property("slideId").toString().isEmpty())
        return;
    if (m_holdTail) {
        m_holdTail = false;
        fillFoot();
        paintBackground();
    }
    if (m_sliding) {
        m_sliding = false;
        const float loss = m_list->property("slideLoss").toFloat();
        if (loss > 0)
            joinIn(loss, m_list->property("slideTail").toBool());
    }
}
