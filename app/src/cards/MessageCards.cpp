#include "cards/MessageCards.h"

#include <bb/cascades/ActivityIndicator>
#include <bb/cascades/Container>
#include <bb/cascades/DockLayout>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/Label>
#include <bb/cascades/LayoutUpdateHandler>
#include <bb/cascades/ListView>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/TextAlign>
#include <bb/cascades/UIConfig>
#include <bb/cascades/UIPalette>
#include <bb/cascades/VerticalAlignment>

#include "core/CardStyle.h"
#include "cards/MessageCard.h"
#include "chat/MessageModel.h"

using namespace bb::cascades;

MessageCards::MessageCards(QObject *parent)
    : ListItemProvider(parent)
{
}

VisualNode *MessageCards::createItem(ListView *list, const QString &type)
{
    // A text size or Shape change refills every card: its paddings, sizes and corners were set from the old one.
    if (m_list != list) {
        m_list = list;
        if (!connect(list, SIGNAL(textScaleChanged()), this, SIGNAL(itemUpdatesNeeded())))
            qWarning("cards: the list has no textScaleChanged");
        if (!connect(list, SIGNAL(roundChanged()), this, SIGNAL(itemUpdatesNeeded())))
            qWarning("cards: the list has no roundChanged");
    }
    if (type == "loading")
        return new LoadingCard(list);
    VisualNode *item;
    LayoutUpdateHandler *measurement;
    if (type == "header" || type == "service") {
        ServiceCard *card = new ServiceCard(list);
        measurement = new LayoutUpdateHandler(card);
        item = card;
    } else {
        MessageCard *card = new MessageCard(list, type != "text", type == "picture");
        m_cards << card;
        measurement = card->measurement();
        item = card;
    }
    m_rows[item].measurement = measurement;
    connect(measurement, SIGNAL(layoutFrameChanged(QRectF)), this, SIGNAL(rowsChanged()));
    return item;
}

void MessageCards::checkMentions(const QVariantList &first, float height, bool atEnd)
{
    MessageModel *model = m_list ? qobject_cast<MessageModel *>(m_list->dataModel()) : 0;
    if (!model || first.isEmpty())
        return;
    QHash<QString, float> heights;
    QMutableHashIterator<VisualNode *, Row> it(m_rows);
    while (it.hasNext()) {
        const Row &row = it.next().value();
        if (row.measurement)
            heights.insert(row.key, row.measurement->layoutFrame().height());
        else
            it.remove();
    }
    foreach (const QString &id, model->visibleMentions(first.first().toInt(), height, atEnd, heights))
        emit mentionVisible(id);
}

void MessageCards::slideRow(const QString &id)
{
    for (int i = m_cards.size() - 1; i >= 0; --i) {
        MessageCard *card = m_cards.at(i);
        if (!card)
            m_cards.removeAt(i); // gone with the page
        else
            card->reportSlide(id);
    }
}

void MessageCards::updateItem(ListView *list, VisualNode *listItem, const QString &type,
                              const QVariantList &indexPath, const QVariant &data)
{
    if (type == "header")
        static_cast<ServiceCard *>(listItem)->showText(data.toString());
    else if (type == "service")
        static_cast<ServiceCard *>(listItem)->show(data.toMap());
    else if (type == "loading")
        return; // a LoadingCard has nothing to fill (and is not a MessageCard: the cast below would crash)
    else
        static_cast<MessageCard *>(listItem)->show(data.toMap());
    if (MessageModel *model = qobject_cast<MessageModel *>(list->dataModel())) {
        m_rows[listItem].key = model->entryKey(indexPath.value(0).toInt());
        emit rowsChanged();
    }
}

// A list item is as wide as its content, so Center alone left it on the left: the spacers' spaceQuota stretches the row across the
// list. The colour is set in show() so a theme change shows. In Round mode Cascades has no corner radius, so the colour is
// pill.amd stretched under the text (m_pill, tinted) and the Container's own background is off; the paddings are on an inner
// Container, so the pill covers them too.
ServiceCard::ServiceCard(ListView *list)
    : m_list(list)
{
    UIConfig *ui = list->ui();
    setHorizontalAlignment(HorizontalAlignment::Fill);

    Container *root = new Container();
    root->setHorizontalAlignment(HorizontalAlignment::Fill);
    root->setTopPadding(ui->du(1.5));
    root->setBottomPadding(0);
    root->setLayout(Card::across());

    Container *left = new Container();
    Card::quota(left, 1);

    m_chip = new Container();
    m_chip->setLayout(new DockLayout());
    m_pill = new ImageView();
    m_pill->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_pill->setVerticalAlignment(VerticalAlignment::Fill);
    m_pill->setScalingMethod(ScalingMethod::Fill);
    m_pill->setLoadEffect(ImageViewLoadEffect::None);
    m_pill->setImageSource(Card::url("asset:///images/pill.amd"));
    m_pill->setVisible(false);
    Container *padded = new Container();
    padded->setLeftPadding(ui->du(2));
    padded->setRightPadding(ui->du(2));
    padded->setTopPadding(ui->du(1));
    padded->setBottomPadding(ui->du(1));

    m_text = new Label();
    m_text->setHorizontalAlignment(HorizontalAlignment::Center);
    m_text->setMultiline(true);
    m_text->textStyle()->setTextAlign(TextAlign::Center);

    Container *right = new Container();
    Card::quota(right, 1);

    padded->add(m_text);
    m_chip->add(m_pill);
    m_chip->add(padded);
    root->add(left);
    root->add(m_chip);
    root->add(right);
    setRoot(root);
}

void ServiceCard::show(const QVariantMap &msg)
{
    showText(msg.value("text").toString());
}

void ServiceCard::showText(const QString &text)
{
    const Color service = Card::color(Card::serviceColor(m_list));
    const bool round = Card::isRound(m_list);
    m_pill->setVisible(round);
    m_pill->setFilterColor(service);
    if (round)
        m_chip->resetBackground();
    else
        m_chip->setBackground(service);
    Card::style(m_text, m_list, Card::smallSize(m_list));
    m_text->textStyle()->setColor(Color::White); // after the base, as the message card does
    m_text->setText(text);
}

// A list item is as wide as its content: Fill alone leaves the row the spinner's width, at the screen's left edge, so the spinner
// is between two spacers whose quotas stretch the row. The spinner runs as long as the row exists (the model drops it when the
// wait ends).
LoadingCard::LoadingCard(ListView *list)
{
    UIConfig *ui = list->ui();
    setHorizontalAlignment(HorizontalAlignment::Fill);

    Container *root = new Container();
    root->setHorizontalAlignment(HorizontalAlignment::Fill);
    root->setTopPadding(ui->du(2));
    root->setBottomPadding(ui->du(2));
    root->setLayout(Card::across());

    Container *left = new Container();
    Card::quota(left, 1);
    ActivityIndicator *spin = new ActivityIndicator();
    spin->setVerticalAlignment(VerticalAlignment::Center);
    spin->setPreferredWidth(ui->du(6));
    spin->setPreferredHeight(ui->du(6));
    spin->setRunning(true);
    Container *right = new Container();
    Card::quota(right, 1);

    root->add(left);
    root->add(spin);
    root->add(right);
    setRoot(root);
}
