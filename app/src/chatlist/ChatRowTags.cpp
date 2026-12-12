#include "chatlist/ChatRow.h"

#include <bb/cascades/Container>
#include <bb/cascades/DockLayout>
#include <bb/cascades/FontWeight>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/Label>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/UIConfig>
#include <bb/cascades/UIPalette>
#include <bb/cascades/VerticalAlignment>

#include "core/CardStyle.h"

using namespace bb::cascades;

// The most tags a row shows; the rest are "+N".
static const int kMostTags = 2;
// The tint behind a tag's name, as the alpha byte of its colour.
static const char *const kTagAlpha = "#33";

void ChatRow::makeTag()
{
    Tag tag;
    tag.box = new Container();
    tag.box->setVerticalAlignment(VerticalAlignment::Center);
    tag.box->setLeftMargin(m_ui->du(0.8));
    tag.box->setLayout(new DockLayout());
    tag.pill = new ImageView();
    tag.pill->setHorizontalAlignment(HorizontalAlignment::Fill);
    tag.pill->setVerticalAlignment(VerticalAlignment::Fill);
    tag.pill->setScalingMethod(ScalingMethod::Fill);
    tag.pill->setLoadEffect(ImageViewLoadEffect::None);
    tag.pill->setImageSource(Card::url("asset:///images/pill_s.amd"));
    tag.pill->setOpacity(0.2f);
    // The paddings are on an inner Container so the pill covers them.
    Container *padded = new Container();
    padded->setVerticalAlignment(VerticalAlignment::Center);
    padded->setLeftPadding(m_ui->du(0.8));
    padded->setRightPadding(m_ui->du(0.8));
    tag.name = new Label();
    tag.name->setTopMargin(0);
    tag.name->setBottomMargin(0);
    tag.name->setLeftMargin(0);
    tag.name->setRightMargin(0);
    tag.name->textStyle()->setFontWeight(FontWeight::Bold);
    padded->add(tag.name);
    tag.box->add(tag.pill);
    tag.box->add(padded);
    // After the preview, and the earlier tags.
    m_bottom->insert(m_bottom->indexOf(m_preview) + 1 + m_tags.size(), tag.box);
    m_tags.append(tag);
}

// tags: {name, color} of the chat's folders. Nothing is built for a row that has none.
void ChatRow::showTags(const QVariantList &tags, bool round)
{
    if (tags.isEmpty() && m_tags.isEmpty())
        return;
    const int shown = qMin(kMostTags, tags.size());
    while (m_tags.size() < shown)
        makeTag();
    for (int i = 0; i < m_tags.size(); ++i) {
        const Tag &tag = m_tags.at(i);
        tag.box->setVisible(i < shown);
        if (i >= shown)
            continue;
        const QVariantMap info = tags.at(i).toMap();
        const QString hex = info.value("color").toString();
        tag.name->setText(info.value("name").toString());
        Card::style(tag.name, m_list, qRound(70 * m_scale));
        tag.name->textStyle()->setFontWeight(FontWeight::Bold);
        tag.name->textStyle()->setColor(Card::color(hex));
        tag.pill->setVisible(round);
        tag.pill->setFilterColor(Card::color(hex));
        if (round)
            tag.box->resetBackground();
        else
            tag.box->setBackground(Card::color(kTagAlpha + hex.mid(1)));
    }
    if (tags.size() > kMostTags && !m_more) {
        m_more = new Label();
        m_more->setVerticalAlignment(VerticalAlignment::Center);
        m_more->setLeftMargin(m_ui->du(0.8));
        m_more->setRightMargin(0);
        m_bottom->insert(m_bottom->indexOf(m_preview) + 1 + m_tags.size(), m_more);
    }
    if (m_more) {
        m_more->setVisible(tags.size() > kMostTags);
        if (tags.size() > kMostTags) {
            Card::style(m_more, m_list, qRound(75 * m_scale));
            m_more->setText("+" + QString::number(tags.size() - kMostTags));
            m_more->textStyle()->setColor(m_ui->palette()->secondaryTextOnPlain());
        }
    }
}
