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

void MessageCard::makeJoin()
{
    m_join = new Button();
    m_join->setTopMargin(m_ui->du(1));
    m_join->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_join->setText(Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Join group")));
    connect(m_join, SIGNAL(clicked()), this, SLOT(onJoin()));
    place(m_join, m_poll);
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
