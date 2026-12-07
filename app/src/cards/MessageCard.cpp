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

namespace {
const char *const kContext = "MessageItem";
}

MessageCard::MessageCard(ListView *list, bool rich, bool picture)
    : m_list(list)
    , m_ui(list->ui())
    , m_rich(rich)
    , m_pressed(false)
    , m_timePlace(-1)
    , m_timeTop(-1)
    , m_colMax(-1)
    , m_tick(-1)
    , m_timeTinted(false)
    , m_tickTinted(false)
    , m_shape(-1)
    , m_gap(-1)
    , m_holdTail(false)
    , m_sliding(false)
    , m_downX(0)
    , m_downY(0)
    , m_swipe(0)
    , m_styled(false)
    , m_restyledOut(false)
    , m_round(false)
    , m_scale(0)
    , m_body(0)
    , m_small(0)
    , m_ghostBox(0)
    , m_ghost(0)
    , m_row(0)
    , m_avatar(0)
    , m_photo(0)
    , m_disc(0)
    , m_initials(0)
    , m_nameLine(0)
    , m_names(0)
    , m_sender(0)
    , m_tagRoom(0)
    , m_tag(0)
    , m_fwd(0)
    , m_fwdIcon(0)
    , m_fwdText(0)
    , m_quote(0)
    , m_bar(0)
    , m_quoteBg(0)
    , m_quoteShape(-1)
    , m_quoteName(0)
    , m_quoteText(0)
    , m_quoteThumb(0)
    , m_label(0)
    , m_blocks(0)
    , m_join(0)
    , m_voice(0)
    , m_media(0)
    , m_album(0)
    , m_link(0)
    , m_poll(0)
    , m_timer(0)
    , m_barL(0)
    , m_barR(0)
    , m_bang(0)
    , m_chip(0)
    , m_chipSpare(0)
    , m_comments(0)
    , m_commentsLabel(0)
    , m_commentsSpin(0)
    , m_edited(Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "edited")) + " ")
    , m_starMark(QString::fromUtf8("\xE2\x98\x85 "))
    , m_trMark(QString::fromUtf8("\xE2\x87\x84 "))
    , m_reply(0)
    , m_react(0)
    , m_forward(0)
    , m_commentsItem(0)
    , m_votes(0)
    , m_download(0)
    , m_live(0)
    , m_copy(0)
    , m_translate(0)
    , m_edit(0)
    , m_revoke(0)
    , m_deleteMe(0)
{
    setHorizontalAlignment(HorizontalAlignment::Fill);
    m_root = new Container();
    m_root->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_root->setLeftPadding(m_ui->du(1.5));
    m_root->setRightPadding(m_ui->du(1.5));
    m_root->setImplicitLayoutAnimationsEnabled(false);

    // The time and ticks never get a row of their own. The labels set their margins: Cascades otherwise puts about 20 px between them.
    m_card = new Container();
    m_card->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_card->setLayout(Card::across());

    m_col = new Container();
    if (picture)
        Card::quota(m_col, 1);

    m_words = new Container();
    m_words->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_words->setTopMargin(0);
    m_words->setLayout(new DockLayout());
    m_text = new Label();
    m_text->setMultiline(true);
    // A mention's link is ours: the system can't open it, so the page does.
    ActiveTextHandler *links = new ActiveTextHandler(m_text);
    m_text->setActiveTextHandler(links);
    connect(links, SIGNAL(triggered(bb::cascades::ActiveTextTriggeredEvent *)), this,
            SLOT(onLink(bb::cascades::ActiveTextTriggeredEvent *)));
    m_words->add(m_text);
    m_col->add(m_words);

    m_timeBox = new Container();
    m_timeBox->setLayout(Card::across());

    m_time = new Label();
    m_time->setVerticalAlignment(VerticalAlignment::Center);
    m_time->setTextFormat(TextFormat::Plain);
    m_time->textStyle()->setBase(SystemDefaults::TextStyles::smallText());
    m_time->textStyle()->setFontSize(FontSize::PercentageValue);
    m_ticks = new ImageView();
    m_ticks->setVerticalAlignment(VerticalAlignment::Center);
    m_ticks->setScalingMethod(ScalingMethod::AspectFit);
    m_ticks->setLeftMargin(m_ui->du(1));
    m_timeBox->add(m_time);
    m_timeBox->add(m_ticks);

    m_card->add(m_col);

    // The foot: the accent bar under the tail, a triangle in the card's colour at its outer end; the bar's other end has the card's
    // rounded corner (bar_l/bar_r, nine-sliced).
    m_foot = new Container();
    m_foot->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_foot->setLayout(new DockLayout());
    m_tailL = makeTail("asset:///images/tail_l.png");
    m_tailL->setHorizontalAlignment(HorizontalAlignment::Left);
    m_tailR = makeTail("asset:///images/tail_r.png");
    m_tailR->setHorizontalAlignment(HorizontalAlignment::Right);
    m_foot->add(m_tailL);
    m_foot->add(m_tailR);

    Container *body = new Container();
    body->setHorizontalAlignment(HorizontalAlignment::Fill);
    body->setLayout(new DockLayout());
    m_bgBox = body;
    for (int i = 0; i < 9; ++i)
        m_bgs[i] = 0;
    m_bg = new ImageView();
    m_bg->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_bg->setVerticalAlignment(VerticalAlignment::Fill);
    body->add(m_bg);

    if (picture) {
        m_frame = new Container();
        m_frame->setHorizontalAlignment(HorizontalAlignment::Fill);
        m_head = new Container();
        m_head->setHorizontalAlignment(HorizontalAlignment::Fill);
        m_head->setBottomMargin(0);
        m_card->setTopMargin(0);
        m_frame->add(m_head);
        m_frame->add(m_card);
    } else {
        m_frame = m_card;
        m_head = 0;
    }
    body->add(m_frame);

    m_row = new Container();
    m_row->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_row->setLayout(Card::across());
    m_gapL = new Container();
    Card::quota(m_gapL, 1);
    m_gapR = new Container();
    Card::quota(m_gapR, 1);
    Container *box = new Container();
    box->setVerticalAlignment(VerticalAlignment::Bottom);
    if (picture)
        box->setMaxWidth(Card::width(m_ui));
    box->add(body);
    box->add(m_foot);
    m_row->add(m_gapL);
    m_row->add(box);
    m_row->add(m_gapR);
    m_root->add(m_row);
    m_shell = new Container();
    m_shell->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_shell->setLayout(new DockLayout());
    m_shell->add(m_root);
    setRoot(m_shell);
    m_laidHeight = 0;
    LayoutUpdateHandler *laid = new LayoutUpdateHandler(this);
    connect(laid, SIGNAL(layoutFrameChanged(QRectF)), this, SLOT(onLaidOut(QRectF)));

    // Made at the first populating; items are disabled, not left out (ActionItem has no visible, and rows are recycled).
    m_menu = new ActionSet();
    addActionSet(m_menu);
    ContextMenuHandler *handler = new ContextMenuHandler(this);
    setContextMenuHandler(handler);
    connect(handler, SIGNAL(populating(bb::cascades::ContextMenuShowingEvent *)), this,
            SLOT(onPopulating()));
    connect(handler, SIGNAL(visualStateChanged(bb::cascades::ContextMenuVisualState::Type)), this,
            SLOT(onMenuState(bb::cascades::ContextMenuVisualState::Type)));
    connect(this, SIGNAL(touch(bb::cascades::TouchEvent *)), this, SLOT(onTouch(bb::cascades::TouchEvent *)));

    if (!connect(list, SIGNAL(foundIdChanged()), this, SLOT(paintBackground())))
        qWarning("cards: the list has no foundIdChanged");
    if (!connect(list, SIGNAL(openingIdChanged()), this, SLOT(onOpening())))
        qWarning("cards: the list has no openingIdChanged");
    if (!connect(list, SIGNAL(slideIdChanged()), this, SLOT(onSlide())))
        qWarning("cards: the list has no slideIdChanged");
    if (!connect(list, SIGNAL(pageColorChanged()), this, SLOT(paintBackground())))
        qWarning("cards: the list has no pageColorChanged");
}

bool MessageCard::named() const
{
    return !str("sender").isEmpty() && flag(Card::isRound(m_list) ? "roundName" : "showName");
}

bool MessageCard::pictured() const
{
    return flag(Card::isRound(m_list) ? "roundTile" : "showTile");
}

ImageView *MessageCard::newBackground()
{
    ImageView *view = new ImageView();
    view->setHorizontalAlignment(HorizontalAlignment::Fill);
    view->setVerticalAlignment(VerticalAlignment::Fill);
    view->setVisible(false);
    m_bgBox->insert(0, view);
    return view;
}

ImageView *MessageCard::makeTail(const char *source)
{
    ImageView *tail = new ImageView();
    tail->setImageSource(Card::url(source));
    tail->setPreferredSize(m_ui->du(2), m_ui->du(2));
    tail->setScalingMethod(ScalingMethod::Fill);
    tail->setLeftMargin(0);
    tail->setRightMargin(0);
    return tail;
}

void MessageCard::show(const QVariantMap &msg)
{
    // Round mode: during the page's slide this card keeps the tail and foot of the message whose tail a new one of the run takes,
    // until onSlide. bare: nothing hangs under the card; `local`: our row as it takes its final id.
    const QString was = str("id");
    const bool same = !was.isEmpty() && (msg.value("id").toString() == was || msg.value("local").toString() == was);
    const bool losing = same && m_round && m_foot->isVisible() && m_msg.value("showTail", true).toBool()
                        && !msg.value("showTail", true).toBool();
    const bool held = same && (m_holdTail || losing) && !m_list->property("slideId").toString().isEmpty();
    if (held && !m_holdTail) {
        const bool bare = !(m_chip && m_chip->isVisible()) && !(m_comments && m_comments->isVisible());
        Card::call(m_list, "slideLost", m_ui->du(2), bare);
    }
    m_holdTail = held;
    m_msg = msg;
    reportSlide(m_list->property("slideId").toString());
    const bool out = flag("out");
    const bool deleted = flag("deleted");

    const bool tiled = !out && !str("senderId").isEmpty();

    if (named() && !m_sender)
        makeSender();
    if (tiled && !m_avatar)
        makeTile();
    if (m_msg.value("forwarded").toInt() > 0 && !m_fwd)
        makeForwarded();
    if (!str("quote").isEmpty() && !m_quote)
        makeQuote();
    if (m_rich && !str("label").isEmpty() && !m_label)
        makeLabel();
    if (m_rich && !str("invite").isEmpty() && !deleted && !m_join)
        makeJoin();
    if (m_rich)
        makeBubbles();
    if (out && m_msg.value("state").toInt() == 4 && !m_bang)
        makeBang();
    const int chips = m_msg.value("reactions").toList().size();
    if (chips > 0 && !m_chip)
        makeChip();
    if (chips > m_chipBoxes.size())
        growChips(chips);
    if (!str("commentsText").isEmpty() && !m_comments)
        makeComments();
    restyle(out);

    m_gapL->setVisible(out);
    m_gapR->setVisible(!out);
    fillTile(tiled);
    fillColumn();
    if (m_rich)
        fillBubbles();
    fillFoot();
    fillMenu();
    paintBackground();
}

void MessageCard::paintBackground()
{
    const QString found = Card::foundId(m_list);
    const bool match = !found.isEmpty() && found == str("id");
    const Color c = m_pressed ? Card::color(Card::pressColor(m_list))
                  : match ? Card::color("#3324a1de")
                  : flag("out") ? Card::color(Card::outColor(m_list)) : Card::color(Card::inColor(m_list));
    const bool shown = m_pressed || match || str("media") != "sticker";
    const QString key = (m_pressed ? "p" + Card::pressColor(m_list) : match ? QString::fromLatin1("m")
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

// The labels have no quota (in a card as wide as its content one takes the whole row), so a dock: name left, tag right, and the
// name's box ends in a transparent copy of the tag to keep them apart. The index counts below (`m_sender ? 1 : 0`) assume this.
void MessageCard::makeSender()
{
    m_nameLine = new Container();
    m_nameLine->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_nameLine->setLayout(new DockLayout());
    m_nameLine->setBottomMargin(m_ui->du(0.5) + m_ui->px(2));
    m_names = new Container();
    m_names->setHorizontalAlignment(HorizontalAlignment::Left);
    m_names->setLayout(Card::across());
    m_sender = new Label();
    m_sender->setBottomMargin(0);
    m_sender->setRightMargin(0);
    m_sender->textStyle()->setFontWeight(FontWeight::Bold);
    m_tagRoom = new Label();
    m_tagRoom->setTopMargin(0);
    m_tagRoom->setBottomMargin(0);
    m_tagRoom->setLeftMargin(m_ui->du(1));
    m_tagRoom->setRightMargin(0);
    m_tag = new Label();
    m_tag->setHorizontalAlignment(HorizontalAlignment::Right);
    m_tag->setTopMargin(0);
    m_tag->setBottomMargin(0);
    m_tag->setRightMargin(0);
    m_names->add(m_sender);
    m_names->add(m_tagRoom);
    m_nameLine->add(m_names);
    m_nameLine->add(m_tag);
    (m_head ? m_head : m_col)->insert(0, m_nameLine);
    m_styled = false;
}

void MessageCard::makeTile()
{
    m_avatar = new Container();
    m_avatar->setVerticalAlignment(VerticalAlignment::Bottom);
    m_avatar->setRightMargin(m_ui->du(1));
    m_avatar->setLayout(new DockLayout());
    m_disc = new ImageView();
    m_disc->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_disc->setVerticalAlignment(VerticalAlignment::Fill);
    m_disc->setScalingMethod(ScalingMethod::AspectFit);
    m_disc->setLoadEffect(ImageViewLoadEffect::None);
    m_disc->setImageSource(Card::url("asset:///images/circle.png"));
    m_photo = new ImageView();
    m_photo->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_photo->setVerticalAlignment(VerticalAlignment::Fill);
    m_photo->setScalingMethod(ScalingMethod::AspectFill);
    m_photo->setLoadEffect(ImageViewLoadEffect::None);
    m_initials = new Label();
    m_initials->setHorizontalAlignment(HorizontalAlignment::Center);
    m_initials->setVerticalAlignment(VerticalAlignment::Center);
    m_avatar->add(m_disc);
    m_avatar->add(m_photo);
    m_avatar->add(m_initials);
    TapHandler *tap = new TapHandler(m_avatar);
    m_avatar->addGestureHandler(tap);
    connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onTile()));
    m_row->insert(0, m_avatar);
    m_styled = false;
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

void MessageCard::makeForwarded()
{
    m_fwd = new Container();
    m_fwd->setLayout(Card::across());
    m_fwd->setTopMargin(0);
    m_fwd->setBottomMargin(m_ui->du(0.5));
    m_fwdIcon = new ImageView();
    m_fwdIcon->setVerticalAlignment(VerticalAlignment::Center);
    m_fwdIcon->setScalingMethod(ScalingMethod::AspectFit);
    m_fwdIcon->setLoadEffect(ImageViewLoadEffect::None);
    m_fwdIcon->setRightMargin(m_ui->du(0.5));
    m_fwdText = new Label();
    m_fwdText->setVerticalAlignment(VerticalAlignment::Center);
    m_fwd->add(m_fwdIcon);
    m_fwd->add(m_fwdText);
    (m_head ? m_head : m_col)->insert(m_sender ? 1 : 0, m_fwd);
    m_styled = false;
}

void MessageCard::makeQuote()
{
    m_quote = new Container();
    m_quote->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_quote->setTopMargin(0);
    m_quote->setBottomMargin(m_ui->du(0.5));
    m_quote->setLayout(new DockLayout());
    m_quoteBg = new ImageView();
    m_quoteBg->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_quoteBg->setVerticalAlignment(VerticalAlignment::Fill);
    m_quoteBg->setScalingMethod(ScalingMethod::Fill);
    m_quoteBg->setLoadEffect(ImageViewLoadEffect::None);
    Container *row = new Container();
    row->setHorizontalAlignment(HorizontalAlignment::Fill);
    row->setLayout(Card::across());

    // The bar image's slices (4 px of round corners and 1 of straight edge) meet exactly at 5 px.
    m_bar = new ImageView();
    m_bar->setVerticalAlignment(VerticalAlignment::Fill);
    m_bar->setScalingMethod(ScalingMethod::Fill);
    m_bar->setLoadEffect(ImageViewLoadEffect::None);
    m_bar->setMinWidth(m_ui->px(5));
    m_bar->setMaxWidth(m_ui->px(5));

    // No quota: it stretched the card to its widest. The bar's least width keeps a two-line quote from squeezing it to nothing.
    Container *words = new Container();
    words->setLeftMargin(m_ui->du(1));
    words->setRightPadding(m_ui->du(1));
    words->setTopPadding(m_ui->du(1));
    words->setBottomPadding(m_ui->du(1));

    m_quoteName = new Label();
    m_quoteName->setBottomMargin(0);
    m_quoteName->textStyle()->setFontWeight(FontWeight::Bold);
    m_quoteText = new Label();
    m_quoteText->setTopMargin(0);
    m_quoteText->setMultiline(true);
    m_quoteText->autoSize()->setMaxLineCount(2);

    words->add(m_quoteName);
    words->add(m_quoteText);
    row->add(m_bar);
    row->add(words);
    m_quoteThumb = new ImageView();
    m_quoteThumb->setVerticalAlignment(VerticalAlignment::Center);
    m_quoteThumb->setPreferredWidth(m_ui->du(8));
    m_quoteThumb->setPreferredHeight(m_ui->du(8));
    m_quoteThumb->setMinWidth(m_ui->du(8));
    m_quoteThumb->setScalingMethod(ScalingMethod::AspectFill);
    m_quoteThumb->setLoadEffect(ImageViewLoadEffect::None);
    m_quoteThumb->setVisible(false);
    row->add(m_quoteThumb);
    m_quote->add(m_quoteBg);
    m_quote->add(row);
    TapHandler *tap = new TapHandler(m_quote);
    m_quote->addGestureHandler(tap);
    connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onQuote()));
    (m_head ? m_head : m_col)->insert((m_sender ? 1 : 0) + (m_fwd ? 1 : 0), m_quote);
    m_styled = false;
}

void MessageCard::makeLabel()
{
    m_label = new Label();
    m_label->setTopMargin(0);
    m_label->setBottomMargin(0);
    m_label->setMultiline(true); // a live location's has two or three lines (MessageModel::liveLabel)
    m_label->textStyle()->setFontStyle(FontStyle::Italic);
    m_col->insert(m_col->indexOf(m_words), m_label);
    m_styled = false;
}

void MessageCard::makeJoin()
{
    m_join = new Button();
    m_join->setTopMargin(m_ui->du(1));
    m_join->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_join->setText(Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Join group")));
    connect(m_join, SIGNAL(clicked()), this, SLOT(onJoin()));
    place(m_join, m_poll);
}

void MessageCard::makeBang()
{
    m_bang = new Label();
    m_bang->setVerticalAlignment(VerticalAlignment::Center);
    m_bang->setText("!");
    m_bang->textStyle()->setBase(SystemDefaults::TextStyles::subtitleText());
    m_bang->textStyle()->setFontWeight(FontWeight::Bold);
    m_bang->textStyle()->setColor(Card::color("#FF3333"));
    m_timeBox->add(m_bang);
}

void MessageCard::makeChip()
{
    m_chip = new Container();
    m_chip->setHorizontalAlignment(HorizontalAlignment::Left);
    m_chip->setTopMargin(m_ui->du(0.5));
    m_chip->setRightPadding(m_ui->du(1));
    m_chipSpare = new Container();
    m_chipSpare->setVisible(false);
    m_chip->add(m_chipSpare);
    m_root->insert(m_comments ? m_root->indexOf(m_comments) : m_root->count(), m_chip);
    m_styled = false;
}

void MessageCard::makeComments()
{
    // Padded inside, so the tap area reaches past the line: with a run's cards 0.5 du apart a tap found the card.
    m_comments = new Container();
    m_comments->setHorizontalAlignment(HorizontalAlignment::Left);
    m_comments->setTopMargin(0);
    m_comments->setTopPadding(m_ui->du(1));
    m_comments->setBottomPadding(m_ui->du(1));
    m_comments->setRightPadding(m_ui->du(3));
    m_comments->setLayout(Card::across()); // the line, and the spinner after it (fillComments)
    m_commentsLabel = new Label();
    m_commentsLabel->setVerticalAlignment(VerticalAlignment::Center);
    m_commentsLabel->setTopMargin(0);
    m_commentsLabel->setBottomMargin(0);
    m_commentsLabel->setLeftMargin(0);
    m_commentsLabel->setRightMargin(0);
    m_comments->add(m_commentsLabel);
    TapHandler *tap = new TapHandler(m_comments);
    m_comments->addGestureHandler(tap);
    connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onComments()));
    m_root->add(m_comments);
    m_styled = false;
}

void MessageCard::fillComments()
{
    const QString text = str("commentsText");
    m_comments->setVisible(!text.isEmpty());
    if (text.isEmpty())
        return;
    const bool tile = m_avatar && m_avatar->isVisible();
    m_comments->setHorizontalAlignment(flag("out") ? HorizontalAlignment::Right : HorizontalAlignment::Left);
    m_comments->setLeftPadding(Card::side(m_ui, m_scale, m_round) + (tile ? tileSpace() : 0));
    m_commentsLabel->setText(QString::fromUtf8("\xF0\x9F\x92\xAC ") + text); // U+1F4AC, a speech balloon
    const bool opening = m_list->property("openingId").toString() == str("id");
    if (opening && !m_commentsSpin) {
        m_commentsSpin = new ActivityIndicator();
        m_commentsSpin->setVerticalAlignment(VerticalAlignment::Center);
        m_commentsSpin->setPreferredSize(m_ui->du(3), m_ui->du(3));
        m_commentsSpin->setLeftMargin(m_ui->du(1));
        m_comments->add(m_commentsSpin);
    }
    if (m_commentsSpin) {
        m_commentsSpin->setVisible(opening);
        m_commentsSpin->setRunning(opening);
    }
}

void MessageCard::onOpening()
{
    if (m_comments)
        fillComments();
}

void MessageCard::growChips(int n)
{
    while (m_chipBoxes.size() < n) {
        // In Round mode a pill (pill.amd stretched under the label, tinted); the paddings are on an inner Container so the pill covers them.
        Container *box = new Container();
        box->setLayout(new DockLayout());
        box->setRightMargin(m_ui->du(0.5));
        ImageView *pill = new ImageView();
        pill->setHorizontalAlignment(HorizontalAlignment::Fill);
        pill->setVerticalAlignment(VerticalAlignment::Fill);
        pill->setScalingMethod(ScalingMethod::Fill);
        pill->setLoadEffect(ImageViewLoadEffect::None);
        pill->setImageSource(Card::url("asset:///images/pill.amd"));
        pill->setVisible(false);
        Container *padded = new Container();
        padded->setLeftPadding(m_ui->du(1));
        padded->setRightPadding(m_ui->du(1));
        padded->setTopPadding(m_ui->du(0.5));
        padded->setBottomPadding(m_ui->du(0.5));
        Label *label = new Label();
        label->setTopMargin(0);
        label->setBottomMargin(0);
        label->setLeftMargin(0);
        label->setRightMargin(0);
        padded->add(label);
        box->add(pill);
        box->add(padded);
        TapHandler *tap = new TapHandler(box);
        box->addGestureHandler(tap);
        connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onChip()));
        m_chipSpare->add(box);
        m_chipBoxes << box;
        m_chipLabels << label;
        m_chipPills << pill;
        m_chipAt << -1;
    }
    m_styled = false;
}

// A chip's width, reckoned a little over: the emoji, the count's digits, the padding and the margin.
// ponytail: not measured; a wider chip runs past the column's end, a narrower one leaves a gap. Measuring takes a layout pass per chip.
float MessageCard::chipWidth(int count) const
{
    return m_ui->du((2.6 + 1 + 1.55 * QString::number(count).size()) * m_scale) + m_ui->du(2.5);
}

void MessageCard::fillChips()
{
    const QVariantList chips = m_msg.value("reactions").toList();
    const int n = chips.size();
    const bool tile = m_avatar && m_avatar->isVisible();
    m_chip->setVisible(n > 0);
    m_chip->setHorizontalAlignment(flag("out") ? HorizontalAlignment::Right : HorizontalAlignment::Left);
    // In padding: a top-to-bottom stack ignores a child's left margin.
    m_chip->setLeftPadding(Card::side(m_ui, m_scale, m_round) + (tile ? tileSpace() : 0));
    if (n == 0)
        return;

    const float most = Card::width(m_ui) - 2 * Card::side(m_ui, m_scale, m_round) - (tile ? tileSpace() : 0);
    QList<int> at;
    float used = 0;
    int row = 0;
    for (int i = 0; i < n; ++i) {
        const float width = chipWidth(chips.at(i).toMap().value("n").toInt());
        if (used > 0 && used + width > most) {
            ++row;
            used = 0;
        }
        used += width;
        at << row;
    }
    for (int i = n; i < m_chipBoxes.size(); ++i)
        at << -1;
    while (m_chipRows.size() <= row) {
        Container *line = new Container();
        line->setLayout(Card::across());
        if (!m_chipRows.isEmpty())
            line->setTopMargin(m_ui->du(0.5));
        m_chip->add(line);
        m_chipRows << line;
    }
    for (int r = 0; r < m_chipRows.size(); ++r)
        m_chipRows.at(r)->setVisible(r <= row);
    if (at != m_chipAt) {
        for (int i = 0; i < m_chipBoxes.size(); ++i)
            (m_chipAt.at(i) < 0 ? m_chipSpare : m_chipRows.at(m_chipAt.at(i)))->remove(m_chipBoxes.at(i));
        for (int i = 0; i < m_chipBoxes.size(); ++i)
            (at.at(i) < 0 ? m_chipSpare : m_chipRows.at(at.at(i)))->add(m_chipBoxes.at(i));
        m_chipAt = at;
    }

    const bool round = Card::isRound(m_list);
    for (int i = 0; i < n; ++i) {
        const QVariantMap chip = chips.at(i).toMap();
        const bool mine = chip.value("me").toBool();
        Container *box = m_chipBoxes.at(i);
        box->setProperty("emoji", chip.value("e"));
        box->setProperty("mine", mine);
        const Color fill = mine ? m_ui->palette()->primary() : m_plain;
        m_chipPills.at(i)->setVisible(round);
        m_chipPills.at(i)->setFilterColor(fill);
        if (round)
            box->resetBackground();
        else
            box->setBackground(fill);
        m_chipLabels.at(i)->setText(chip.value("e").toString() + " " + QString::number(chip.value("n").toInt()));
        if (mine)
            m_chipLabels.at(i)->textStyle()->setColor(Color::White);
        else
            m_chipLabels.at(i)->textStyle()->resetColor();
    }
}

void MessageCard::fillColumn()
{
    const bool deleted = flag("deleted");
    const QString sender = str("sender");
    const bool hasName = named();
    if (m_nameLine) {
        m_nameLine->setVisible(hasName);
        if (hasName) {
            const QString tint = str("senderColor");
            m_sender->setText(sender);
            m_sender->textStyle()->setColor(Card::color(tint.isEmpty() ? QString("#FFFFFF") : tint));
            const QString tag = str("senderTag");
            m_tag->setVisible(!tag.isEmpty());
            m_tagRoom->setVisible(!tag.isEmpty());
            m_tag->setText(tag);
            m_tagRoom->setText(tag);
        }
    }

    const int fwd = deleted ? 0 : m_msg.value("forwarded").toInt();
    if (m_fwd) {
        m_fwd->setVisible(fwd > 0);
        if (fwd > 0) {
            m_fwdText->setText(fwd >= 5 ? Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Forwarded many times")) : Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Forwarded")));
            m_fwdIcon->setImageSource(Card::url(fwd >= 5 ? "asset:///images/forward_many.png" : "asset:///images/forward.png"));
        }
    }

    const QString quote = str("quote");
    if (m_quote) {
        m_quote->setVisible(!quote.isEmpty());
        if (!quote.isEmpty()) {
            const QString name = str("quoteName");
            const QString tint = str("quoteColor");
            const QString box = Card::quoteTint(m_list);
            bool ok = false;
            const int alpha = box.length() == 9 ? box.mid(1, 2).toInt(&ok, 16) : 255;
            m_quoteBg->setFilterColor(Card::color(box.length() == 9 ? "#" + box.mid(3) : box));
            m_quoteBg->setOpacity(ok ? alpha / 255.0f : 1.0f);
            const int shape = m_round ? 1 : 0;
            if (shape != m_quoteShape) {
                m_quoteShape = shape;
                m_quoteBg->setImageSource(Card::url(m_round ? "asset:///images/quote.amd" : "asset:///images/quote_sq.amd"));
                m_bar->setImageSource(Card::url(m_round ? "asset:///images/quote_bar.amd" : "asset:///images/quote_bar_sq.amd"));
            }
            const bool story = flag("quoteStory");
            m_quoteName->setVisible(story || !name.isEmpty());
            m_quoteName->setText(story ? Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Story")) : name);
            m_quoteName->textStyle()->setColor(tint.isEmpty() || story ? m_ui->palette()->primary() : Card::color(tint));
            m_quoteText->setText(Card::noKeycaps(quote));
            const bool thumb = story && flag("hasQuoteThumb");
            m_quoteThumb->setVisible(thumb);
            if (thumb)
                m_quoteThumb->setImage(m_msg.value("quoteThumb").value<Image>());
        }
    }

    if (m_label) {
        const QString label = str("label");
        m_label->setVisible(!label.isEmpty());
        if (!label.isEmpty())
            m_label->setText(label);
    }

    // With Telegram's formatting the html has it styled and linked (Markup::html); else the plain text. Not tappable on a deleted
    // message's note.
    const QVariantList parts = m_msg.value("parts").toList();
    fillBlocks(parts);
    const QString html = str("html");
    const QString text = parts.isEmpty() ? str("text") : str("tailText");
    if (m_rich)
        m_words->setVisible(!text.isEmpty());
    // Room for the time at the last line's end: U+2800, the blank Braille cell (only the fallback font DejaVu Sans has it); not a
    // space, so the line keeps it. Right-to-left text ends at the left, so the blanks take a line of their own. bigEmoji (1 to 3
    // emoji alone) is drawn big, and the blanks grow with it.
    const int big = m_msg.value("bigEmoji").toInt();
    const float grow = big > 0 ? 3.5f - 0.5f * big : 1;
    m_text->textStyle()->setFontSizeValue(qRound(m_body * grow));
    QString room = text.section('\n', -1).isRightToLeft() ? QString(html.isEmpty() ? "\n" : "<br/>") : QString(" ");
    room += QString(qCeil((timeWidth() + m_ui->du(0.5)) / m_ui->du(3.1 * m_scale * grow)), QChar(0x2800));
    m_text->setTextFormat(html.isEmpty() ? TextFormat::Plain : TextFormat::Html);
    m_text->setText((html.isEmpty() ? Card::noKeycaps(text) : html) + room);
    m_text->content()->setFlags(deleted ? TextContentFlag::Default : TextContentFlag::ActiveText);
    m_text->textStyle()->setFontStyle(deleted ? FontStyle::Italic : FontStyle::Default);
    m_text->textStyle()->setColor(deleted ? m_ui->palette()->secondaryTextOnPlain()
                                          : m_ui->palette()->textOnPlain());

    if (m_join)
        m_join->setVisible(!str("invite").isEmpty() && !deleted);

    if (m_head) {
        m_head->setVisible(hasName || fwd > 0 || !quote.isEmpty());
        m_card->setVisible(!text.isEmpty() || !str("label").isEmpty() || str("media").isEmpty());
    }
}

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
    m_timeBox->insert(0, m_timer);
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
    const bool small = !m_head && (named() || (!flag("deleted") && m_msg.value("forwarded").toInt() > 0) || !str("quote").isEmpty());
    const bool onPicture = m_head && !m_card->isVisible();
    const bool onSticker = m_media && str("media") == "sticker" && (flag("hasThumb") || !flag("stickerFailed"));
    const bool onAlbum = m_album && !m_msg.value("album").toList().isEmpty() && !flag("albumFiles");
    const int place = onPicture ? 2 : onSticker ? 4 : m_words->isVisible() ? 1 : onAlbum ? 5 : m_voice && flag("voice") ? 3 : 0;
    placeTime(place);
    const bool chip = place == 2 || place == 4 || place == 5;
    const float top = chip ? m_ui->du(0.5) : place == 0 ? m_ui->px((small ? 11 : 16) * m_scale) : 0;
    if (top != m_timeTop) {
        m_timeTop = top;
        m_timeBox->setTopPadding(top);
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
        const float most = Card::width(m_ui) - 2 * Card::side(m_ui, m_scale, m_round)
                           - (place == 0 ? m_ui->du(1) + timeWidth() : 0);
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
    m_timeBox->setLeftPadding(chip);
    m_timeBox->setRightPadding(chip);
    m_timeBox->setBottomPadding(onPicture ? m_ui->du(0.5) : 0);
    if (onPicture)
        m_timeBox->setBackground(Card::color("#80000000"));
    else
        m_timeBox->resetBackground();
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

void MessageCard::makeGhost()
{
    m_ghostBox = new Container();
    m_ghostBox->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_ghostBox->setVerticalAlignment(VerticalAlignment::Top);
    m_ghostBox->setLayout(new DockLayout());
    m_ghostBox->setImplicitLayoutAnimationsEnabled(false);
    m_ghost = makeTail("asset:///images/tail_l.png");
    m_ghost->setImplicitLayoutAnimationsEnabled(false);
    m_ghost->setOpacity(0);
    m_ghostBox->add(m_ghost);
    m_shell->insert(0, m_ghostBox);
}

// The card above dropped its tail's foot as this one went in under it, so this card has `loss` more to rise than the list slides:
// it starts that much lower (ChatPage's slideAnim). tail: that tail hung where this card's top now is; its copy stays and fades.
void MessageCard::joinIn(float loss, bool tail)
{
    TranslateTransition *rise = TranslateTransition::create(m_root).toY(0).duration(110)
                                    .easingCurve(StockCurve::CubicOut).autoDeleted(true);
    rise->setFromY(loss);
    rise->play();
    if (!tail)
        return;
    if (!m_ghost)
        makeGhost();
    const bool out = flag("out");
    m_ghost->setImageSource(Card::url(out ? "asset:///images/tail_r.png" : "asset:///images/tail_l.png"));
    m_ghost->setHorizontalAlignment(out ? HorizontalAlignment::Right : HorizontalAlignment::Left);
    m_ghost->setFilterColor(Card::color(out ? Card::outColor(m_list) : Card::inColor(m_list)));
    m_ghostBox->setLeftPadding(m_ui->du(1.5) + (m_avatar && m_avatar->isVisible() ? tileSpace() : 0));
    m_ghostBox->setRightPadding(m_ui->du(1.5));
    FadeTransition *fade = FadeTransition::create(m_ghost).duration(110).easingCurve(StockCurve::CubicOut)
                               .autoDeleted(true);
    fade->setFromOpacity(1);
    fade->setToOpacity(0);
    fade->play();
}
