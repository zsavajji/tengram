#include "cards/KeyboardBubble.h"

#include <bb/cascades/ActivityIndicator>
#include <bb/cascades/Container>
#include <bb/cascades/DockLayout>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/Label>
#include <bb/cascades/ListView>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/SystemDefaults>
#include <bb/cascades/TapHandler>
#include <bb/cascades/TextAlign>
#include <bb/cascades/UIConfig>
#include <bb/cascades/UIPalette>
#include <bb/cascades/VerticalAlignment>

#include "core/CardStyle.h"

using namespace bb::cascades;

KeyboardBubble::KeyboardBubble(ListView *list)
    : m_list(list)
    , m_ui(list->ui())
    , m_built(false)
{
    setHorizontalAlignment(HorizontalAlignment::Fill);
    // As wide as a card may be: the card above stretches to it, so short buttons aren't cramped under a short text.
    setPreferredWidth(Card::width(m_ui));
    setBottomMargin(0);
    m_root = new Container();
    m_root->setHorizontalAlignment(HorizontalAlignment::Fill);
    setRoot(m_root);
    if (!connect(list, SIGNAL(pressingKeyChanged()), this, SLOT(onPressing())))
        qWarning("cards: the list has no pressingKeyChanged");
}

void KeyboardBubble::show(const QVariantMap &msg)
{
    const QVariantList kb = msg.value("kb").toList();
    const bool same = m_built && kb == m_kb;
    m_msg = msg;
    if (!same) {
        m_kb = kb;
        rebuild();
    }
    m_built = true;
    restyle();
}

// The corner mark of a kind: ↗ a link (url, login), a person, ↪ switch inline, a key (password); copy has the copy icon.
static QString markOf(const QString &kind)
{
    if (kind == "u" || kind == "l")
        return QString(QChar(0x2197));
    if (kind == "s")
        return QString(QChar(0x21AA));
    if (kind == "p")
        return QString::fromUtf8("\xF0\x9F\x91\xA4"); // U+1F464
    if (kind == "pw")
        return QString::fromUtf8("\xF0\x9F\x94\x91"); // U+1F511
    return QString();
}

void KeyboardBubble::rebuild()
{
    m_root->removeAll();
    m_keys.clear();
    for (int r = 0; r < m_kb.size(); ++r) {
        const QVariantList buttons = m_kb.at(r).toList();
        Container *line = new Container();
        line->setHorizontalAlignment(HorizontalAlignment::Fill);
        line->setLayout(Card::across());
        line->setTopMargin(r == 0 ? 0 : m_ui->du(0.5));
        line->setBottomMargin(0);
        for (int c = 0; c < buttons.size(); ++c) {
            const QVariantList b = buttons.at(c).toList();
            Key k;
            k.row = r;
            k.col = c;
            k.kind = b.value(1).toString();
            k.style = b.value(2).toString();
            k.box = new Container();
            k.box->setLayout(new DockLayout());
            k.box->setLeftMargin(c == 0 ? 0 : m_ui->du(0.5));
            k.box->setRightMargin(0);
            Card::quota(k.box, 1);

            k.pill = new ImageView();
            k.pill->setHorizontalAlignment(HorizontalAlignment::Fill);
            k.pill->setVerticalAlignment(VerticalAlignment::Fill);
            k.pill->setScalingMethod(ScalingMethod::Fill);
            k.pill->setLoadEffect(ImageViewLoadEffect::None);
            k.pill->setImageSource(Card::url("asset:///images/pill_s.amd"));
            k.box->add(k.pill);

            // The text's box is padded on both sides by the mark's room, so the text stays centred.
            Container *words = new Container();
            words->setHorizontalAlignment(HorizontalAlignment::Fill);
            words->setVerticalAlignment(VerticalAlignment::Center);
            words->setLeftPadding(m_ui->du(2.5));
            words->setRightPadding(m_ui->du(2.5));
            k.text = new Label();
            k.text->setHorizontalAlignment(HorizontalAlignment::Center);
            k.text->setTopMargin(0);
            k.text->setBottomMargin(0);
            k.text->setText(Card::noKeycaps(b.value(0).toString()));
            words->add(k.text);
            k.box->add(words);

            // A docked control's margins are ignored: the corner's room is a padded box's.
            Container *corner = new Container();
            corner->setHorizontalAlignment(HorizontalAlignment::Right);
            corner->setVerticalAlignment(VerticalAlignment::Top);
            corner->setRightPadding(m_ui->du(0.5));
            corner->setTopPadding(m_ui->du(0.2));
            k.mark = 0;
            const QString mark = markOf(k.kind);
            if (k.kind == "y") {
                ImageView *copy = new ImageView();
                copy->setImageSource(Card::url("asset:///images/copy.png"));
                copy->setScalingMethod(ScalingMethod::AspectFit);
                copy->setPreferredSize(m_ui->du(2), m_ui->du(2));
                copy->setFilterColor(m_ui->palette()->secondaryTextOnPlain());
                corner->add(copy);
            } else if (!mark.isEmpty()) {
                k.mark = new Label();
                k.mark->setTopMargin(0);
                k.mark->setBottomMargin(0);
                k.mark->setText(mark);
                corner->add(k.mark);
            }
            k.box->add(corner);

            Container *spinBox = new Container();
            spinBox->setHorizontalAlignment(HorizontalAlignment::Right);
            spinBox->setVerticalAlignment(VerticalAlignment::Center);
            spinBox->setRightPadding(m_ui->du(0.5));
            k.spin = new ActivityIndicator();
            k.spin->setPreferredSize(m_ui->du(3), m_ui->du(3));
            spinBox->add(k.spin);
            k.box->add(spinBox);

            if (k.kind != "x") {
                TapHandler *tap = new TapHandler(k.box);
                tap->setProperty("row", r);
                tap->setProperty("col", c);
                k.box->addGestureHandler(tap);
                connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onTap()));
            } else {
                k.box->setOpacity(0.5f);
            }
            line->add(k.box);
            m_keys.append(k);
        }
        m_root->add(line);
    }
}

// Square mode paints the box; Round mode its pill (Cascades has no corner radius). Default: the card's own colour.
void KeyboardBubble::restyle()
{
    const float scale = Card::textScale(m_list);
    const bool round = Card::isRound(m_list);
    const UIPalette *palette = m_ui->palette();
    const Color card = Card::color(m_msg.value("out").toBool() ? Card::outColor(m_list) : Card::inColor(m_list));
    const int small = Card::smallSize(m_list);
    for (int i = 0; i < m_keys.size(); ++i) {
        const Key &k = m_keys.at(i);
        const bool filled = k.style == "p" || k.style == "d" || k.style == "s";
        const Color fill = k.style == "p" ? palette->primary() : k.style == "d" ? Card::color("#E5484D")
                         : k.style == "s" ? Card::color("#3BA55C") : card;
        k.box->setMinHeight(m_ui->du(6 * scale));
        k.pill->setVisible(round);
        k.pill->setFilterColor(fill);
        if (round)
            k.box->resetBackground();
        else
            k.box->setBackground(fill);
        Card::style(k.text, m_list, small);
        k.text->textStyle()->setTextAlign(TextAlign::Center);
        k.text->textStyle()->setColor(filled ? Color::White : k.style == "l" ? palette->primary() : palette->textOnPlain());
        if (k.mark) {
            // The arrows from the phone's fallback font (DejaVu Sans): the emoji font has them as colour emoji. The person and
            // the key are emoji.
            TextStyleDefinition *s = k.mark->textStyle();
            if (k.kind == "p" || k.kind == "pw")
                s->setBase(Card::emojiStyle(m_list));
            else
                s->setBase(SystemDefaults::TextStyles::bodyText());
            s->setFontSize(FontSize::PercentageValue);
            s->setFontSizeValue(qRound(65 * scale));
            s->setColor(filled ? Color::White : palette->secondaryTextOnPlain());
            k.mark->setTextFormat(TextFormat::Plain);
        }
    }
    onPressing();
}

void KeyboardBubble::onPressing()
{
    const QString pressing = m_list->property("pressingKey").toString();
    const QString id = m_msg.value("id").toString();
    for (int i = 0; i < m_keys.size(); ++i) {
        const Key &k = m_keys.at(i);
        const bool on = !pressing.isEmpty() && pressing == id + ':' + QString::number(k.row) + ':' + QString::number(k.col);
        if (k.spin->isRunning() != on)
            k.spin->setRunning(on);
    }
}

void KeyboardBubble::onTap()
{
    QObject *tap = sender();
    if (!tap)
        return;
    Card::call(m_list, "pressButton", m_msg, tap->property("row"), tap->property("col"));
}
