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
    m_via = new Label();
    m_via->setTopMargin(0);
    m_via->setBottomMargin(0);
    m_via->setRightMargin(0);
    m_names->add(m_sender);
    m_names->add(m_via);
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
    m_fwdText->setTextFormat(TextFormat::Plain); // it carries a name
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
