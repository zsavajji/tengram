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

// Sender tile side in du before the text scale; 9 on the Passport (1440 px), where 7 is too small.
static float tileDu()
{
    static const float du = bb::device::DisplayInfo().pixelSize().width() >= 1440 ? 9 : 7;
    return du;
}

void MessageCard::paintBackground()
{
    const QString found = Card::foundId(m_list);
    const bool match = !found.isEmpty() && found == str("id");
    // A pressed file of an album is tinted alone.
    const bool pressed = m_pressed && !(m_album && flag("albumFiles") && m_album->lit());
    const Color c = pressed ? Card::color(Card::pressColor(m_list))
                  : match ? Card::color("#3324a1de")
                  : flag("out") ? Card::color(Card::outColor(m_list)) : Card::color(Card::inColor(m_list));
    const bool shown = pressed || match || str("media") != "sticker";
    const QString key = (pressed ? "p" + Card::pressColor(m_list) : match ? QString::fromLatin1("m")
                         : flag("out") ? "o" + Card::outColor(m_list) : "i" + Card::inColor(m_list))
                        + (shown ? "1" : "0");
    if (key != m_bgKey) {
        m_bgKey = key;
        m_bg->setVisible(shown);
        m_bg->setFilterColor(c);
        m_tailL->setFilterColor(c);
        m_tailR->setFilterColor(c);
    }
    if (m_media)
        paintCorners(c);
}

// The picture's rounded corners, as masks in what is behind each (MediaBubble::setCorner); `card` is the card's colour as painted.
// Not wide: all four in the card's colour. Wide (spans the card): a corner is in the page's colour where the head isn't above it
// (top) or the caption isn't under it (bottom), with the card's radius there; otherwise square. In a run the tail's side follows
// the card's image.
static const int kRoundCardR = 28;
static const int kJoinR = 8;

void MessageCard::paintCorners(const Color &card)
{
    int radii[4];
    if (!m_head) {
        radii[0] = radii[1] = radii[2] = radii[3] = m_round ? 12 : 4;
    } else {
        const int top = m_head->isVisible() ? 0 : m_round ? kRoundCardR : 7;
        const int bottom = m_card->isVisible() || !m_round ? 0 : kRoundCardR;
        const bool out = flag("out");
        // The tail's side: in a run the top corner is small under an older card, and the bottom one is square over the tail, small when a
        // newer card has it.
        const int topTail = top && m_round && flag("joined") ? kJoinR : top;
        const int bottomTail = bottom && !tailed() ? kJoinR : 0;
        radii[0] = out ? top : topTail;
        radii[1] = out ? topTail : top;
        radii[2] = out ? bottomTail : bottom;
        radii[3] = out ? bottom : bottomTail;
    }
    const Color behind = m_head ? Card::color(Card::pageColor(m_list)) : card;
    for (int i = 0; i < 4; i++)
        m_media->setCorner(i, behind, radii[i]);
}

void MessageCard::select(bool)
{
}

void MessageCard::activate(bool activated)
{
    m_pressed = activated;
    paintBackground();
}

void MessageCard::reset(bool, bool activated)
{
    m_pressed = activated;
    paintBackground();
}

// Set again only when the text size, the theme's colours or a part changed. The gap goes above each card (it also spaces the first
// card from its day's header in the bottom-to-top list).
void MessageCard::restyle(bool out)
{
    const float scale = Card::textScale(m_list);
    const int body = Card::bodySize(m_list);
    const int small = Card::smallSize(m_list);
    const Color plain = m_ui->palette()->plain();
    const bool round = Card::isRound(m_list);
    const bool same = m_styled && scale == m_scale && body == m_body && small == m_small && plain == m_plain
                      && round == m_round;
    if (same && out == m_restyledOut)
        return;
    m_restyledOut = out;
    if (same) {
        paintQuiet(out ? Card::color(Card::outMeta(m_list)) : m_ui->palette()->secondaryTextOnPlain());
        return;
    }
    m_styled = true;
    m_round = round;
    m_scale = scale;
    m_body = body;
    m_small = small;
    m_plain = plain;

    // Round mode: the accent bar goes, as a 1 du bar can't carry a 20 px corner.
    const Color quiet = out ? Card::color(Card::outMeta(m_list)) : m_ui->palette()->secondaryTextOnPlain();
    if (m_barL) // else makeBars() tints them
        m_barL->setFilterColor(m_ui->palette()->secondaryTextOnPlain());
    if (m_barR)
        m_barR->setFilterColor(Card::color("#1D81B2"));
    const float side = Card::side(m_ui, scale, round);
    m_card->setLeftPadding(side);
    m_card->setRightPadding(side);
    m_card->setTopPadding(m_ui->du(1 * scale));
    m_card->setBottomPadding(m_ui->du(1 * scale) + m_ui->px(2));
    if (m_head) {
        m_head->setLeftPadding(side);
        m_head->setRightPadding(side);
        m_head->setTopPadding(m_ui->du(1 * scale));
        m_head->setBottomPadding(m_ui->du(1 * scale) + m_ui->px(2));
    }
    Card::style(m_text, m_list, body);
    m_time->textStyle()->setFontSizeValue(qRound(72 * scale));
    if (m_timer)
        m_timer->setPreferredSize(m_ui->du(2.2 * scale), m_ui->du(2.2 * scale));
    m_tick = -1;
    if (m_sender)
        Card::style(m_sender, m_list, small);
    if (m_via)
        Card::style(m_via, m_list, small);
    if (m_tag) {
        Card::style(m_tag, m_list, small);
        Card::style(m_tagRoom, m_list, small);
        m_tagRoom->textStyle()->setColor(Color::Transparent);
    }
    if (m_avatar) {
        m_avatar->setPreferredWidth(m_ui->du(tileDu() * scale));
        Card::style(m_initials, m_list, qRound(118 * scale));
        m_initials->textStyle()->setColor(Color::White);
    }
    if (m_fwd) {
        Card::style(m_fwdText, m_list, small);
        m_fwdText->textStyle()->setFontStyle(FontStyle::Italic);
        m_fwdIcon->setPreferredSize(m_ui->du(2.2 * scale), m_ui->du(2.2 * scale));
    }
    if (m_quote) {
        m_bar->setFilterColor(m_ui->palette()->primary());
        Card::style(m_quoteName, m_list, small);
        Card::style(m_quoteText, m_list, small);
    }
    if (m_label)
        Card::style(m_label, m_list, body);
    if (m_chip) {
        foreach (Label *label, m_chipLabels)
            Card::style(label, m_list, body); // the text's size, not the small one
    }
    if (m_comments) {
        Card::style(m_commentsLabel, m_list, body);
        m_commentsLabel->textStyle()->setColor(m_ui->palette()->primary());
    }
    paintQuiet(quiet); // after the styles: a base set resets a colour
}

void MessageCard::paintQuiet(const Color &quiet)
{
    if (m_via)
        m_via->textStyle()->setColor(quiet);
    if (m_tag)
        m_tag->textStyle()->setColor(quiet);
    if (m_fwd) {
        m_fwdText->textStyle()->setColor(quiet);
        m_fwdIcon->setFilterColor(quiet);
    }
    if (m_quote)
        m_quoteText->textStyle()->setColor(quiet);
    if (m_label)
        m_label->textStyle()->setColor(quiet);
}

float MessageCard::tileSpace() const
{
    return m_ui->du(tileDu() * m_scale) + m_ui->du(1);
}

// on: the message has a tile at all (a group's incoming one); only the run's newest shows the picture or initials, the others
// an empty spacer. Everything is set on each call: cards are recycled.
void MessageCard::fillTile(bool on)
{
    if (!m_avatar)
        return;
    const bool tile = on && pictured();
    const QString photo = tile ? str("senderPhoto") : QString();
    // Round mode: a disc and the picture's round copy (roundPhotoSoon: made on a worker, "" until then; MessageModel::onPreviews
    // redraws the card). Decoding on the UI thread is too dear.
    const bool round = Card::isRound(m_list);
    const QString disc = round && !photo.isEmpty() ? roundPhotoSoon(photo) : QString();
    const QString shownPhoto = round ? disc : photo;
    const QString key = QString::fromLatin1(on ? "1" : "0") + (tile ? "1" : "0") + (round ? "1" : "0")
                        + QString::number(m_scale) + '|' + shownPhoto + '|'
                        + (tile ? str("senderInitials") + '|' + str("senderColor") : QString());
    if (key == m_tileKey)
        return;
    m_tileKey = key;
    m_avatar->setVisible(on);
    if (shownPhoto != m_photoPath) {
        m_photoPath = shownPhoto;
        m_photo->setImageSource(shownPhoto.isEmpty() ? QUrl() : QUrl(QString::fromLatin1("file://") + shownPhoto));
    }
    m_photo->setVisible(!shownPhoto.isEmpty());
    m_disc->setVisible(round && tile && shownPhoto.isEmpty());
    m_initials->setVisible(tile && shownPhoto.isEmpty());
    m_initials->setText(tile ? str("senderInitials") : QString());
    if (tile) {
        m_avatar->setPreferredHeight(m_ui->du(tileDu() * m_scale));
        if (round) {
            m_avatar->resetBackground();
            m_disc->setFilterColor(Card::color(str("senderColor")));
        } else {
            m_avatar->setBackground(Card::color(str("senderColor")));
        }
    } else {
        m_avatar->resetPreferredHeight(); // the spacer is only as tall as the card
        m_avatar->resetBackground();
    }
}
