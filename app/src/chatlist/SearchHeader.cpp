#include "chatlist/SearchHeader.h"

#include <bb/cascades/Container>
#include <bb/cascades/FocusPolicy>
#include <bb/cascades/FontSize>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/KeyEvent>
#include <bb/cascades/KeyListener>
#include <bb/cascades/Label>
#include <bb/cascades/ListView>
#include <bb/cascades/TapHandler>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/UIConfig>
#include <bb/cascades/UIPalette>
#include <bb/cascades/VerticalAlignment>

#include "core/CardStyle.h"

using namespace bb::cascades;

SearchHeader::SearchHeader(ListView *list)
    : m_list(list)
{
    UIConfig *ui = list->ui();
    setHorizontalAlignment(HorizontalAlignment::Fill);
    Container *root = new Container();
    root->setHorizontalAlignment(HorizontalAlignment::Fill);
    root->setLeftPadding(ui->du(1.5));
    root->setRightPadding(ui->du(1.5));
    root->setTopPadding(ui->du(1.5));
    root->setBottomPadding(ui->du(0.5));
    root->setLayout(Card::across());

    m_text = new Label();
    m_text->setVerticalAlignment(VerticalAlignment::Center);
    Card::quota(m_text, 1);
    m_text->setTextFormat(TextFormat::Plain);
    m_text->textStyle()->setFontSize(FontSize::PercentageValue);

    // FocusPolicy::Key: a touch leaves the search field's focus alone; dimmed with the focus, Enter taps.
    m_clear = new Label();
    m_clear->setVerticalAlignment(VerticalAlignment::Center);
    m_clear->setFocusPolicy(FocusPolicy::Key);
    m_clear->setTextFormat(TextFormat::Plain);
    m_clear->setText(Card::tr("SearchPage", QT_TRANSLATE_NOOP("SearchPage", "Clear all")));
    m_clear->textStyle()->setFontSize(FontSize::PercentageValue);
    connect(m_clear, SIGNAL(focusedChanged(bool)), this, SLOT(onFocus(bool)));
    TapHandler *tap = new TapHandler(m_clear);
    m_clear->addGestureHandler(tap);
    connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onTap()));
    KeyListener *keys = new KeyListener(m_clear);
    m_clear->addKeyListener(keys);
    connect(keys, SIGNAL(keyReleased(bb::cascades::KeyEvent *)), this, SLOT(onKey(bb::cascades::KeyEvent *)));

    root->add(m_text);
    root->add(m_clear);
    setRoot(root);
}

void SearchHeader::show(const QVariantMap &row)
{
    // Size and colours at each show: a text size or theme change updates the rows, it doesn't make them again.
    const int size = Card::smallSize(m_list);
    UIPalette *palette = m_list->ui()->palette();
    m_text->textStyle()->setFontSizeValue(size);
    m_text->textStyle()->setColor(palette->secondaryTextOnPlain());
    m_clear->textStyle()->setFontSizeValue(size);
    m_clear->textStyle()->setColor(palette->primary());
    m_text->setText(row.value("header").toString());
    m_clear->setVisible(row.value("clear").toBool());
}

void SearchHeader::onFocus(bool focused)
{
    m_clear->setOpacity(focused ? 0.5f : 1.0f);
}

void SearchHeader::onTap()
{
    Card::call(m_list, "clearRecent");
}

void SearchHeader::onKey(KeyEvent *event)
{
    if (event->key() == 13 || event->key() == 10)
        Card::call(m_list, "clearRecent");
}
