#include "cards/MediaBubble.h"

#include <bb/cascades/ActivityIndicator>
#include <bb/cascades/Container>
#include <bb/cascades/DockLayout>
#include <bb/cascades/FontSize>
#include <bb/cascades/FontStyle>
#include <bb/cascades/FontWeight>
#include <bb/cascades/HorizontalAlignment>
#include <bb/cascades/Image>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/Label>
#include <bb/cascades/ListView>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/SystemDefaults>
#include <bb/cascades/TapHandler>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/UIConfig>
#include <bb/cascades/UIPalette>
#include <bb/cascades/VerticalAlignment>
#include <QStringList>

#include "core/CardStyle.h"
#include "chat/MessageModel.h"
#include "core/Prefs.h"
#include "media/StickerPlayer.h"

using namespace bb::cascades;

namespace {

// MediaBubble.qml's strings.
const char *const kContext = "MediaBubble";

Label *docked(HorizontalAlignment::Type horizontal, VerticalAlignment::Type vertical)
{
    Label *label = new Label();
    label->setHorizontalAlignment(horizontal);
    label->setVerticalAlignment(vertical);
    label->setTextFormat(TextFormat::Plain);
    return label;
}

Container *cover()
{
    Container *box = new Container();
    box->setHorizontalAlignment(HorizontalAlignment::Fill);
    box->setVerticalAlignment(VerticalAlignment::Fill);
    box->setLayout(new DockLayout());
    return box;
}

ActivityIndicator *spinner()
{
    ActivityIndicator *spin = new ActivityIndicator();
    spin->setHorizontalAlignment(HorizontalAlignment::Center);
    spin->setVerticalAlignment(VerticalAlignment::Center);
    return spin;
}

ImageView *ring(float size)
{
    ImageView *image = new ImageView();
    image->setHorizontalAlignment(HorizontalAlignment::Center);
    image->setVerticalAlignment(VerticalAlignment::Center);
    image->setPreferredSize(size, size);
    image->setVisible(false);
    return image;
}

}

MediaBubble::MediaBubble(ListView *list, bool wide)
    : m_list(list)
    , m_ui(list->ui())
    , m_picture(false)
    , m_sticker(false)
    , m_wide(0)
    , m_styled(false)
    , m_body(0)
    , m_small(0)
    , m_pinLive(-1)
{
    setTopMargin(0);
    m_root = new Container();
    TapHandler *tap = new TapHandler(m_root);
    m_root->addGestureHandler(tap);
    connect(tap, SIGNAL(tapped(bb::cascades::TapEvent *)), this, SLOT(onTap()));

    m_photo = new Container();
    m_photo->setLayout(new DockLayout());
    if (wide) {
        m_wide = Card::width(m_ui);
        m_photo->setHorizontalAlignment(HorizontalAlignment::Fill);
    }
    m_photo->setPreferredWidth(wide ? m_wide : m_ui->du(40));
    m_thumb = new ImageView();
    m_thumb->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_thumb->setVerticalAlignment(VerticalAlignment::Fill);
    m_thumb->setScalingMethod(ScalingMethod::AspectFill);
    m_thumb->setLoadEffect(ImageViewLoadEffect::None);

    m_none = cover();
    m_noneText = docked(HorizontalAlignment::Center, VerticalAlignment::Center);
    m_none->add(m_noneText);

    // The pin's tip is the image's centre, so it points at the map's centre.
    m_pin = new ImageView();
    m_pin->setHorizontalAlignment(HorizontalAlignment::Center);
    m_pin->setVerticalAlignment(VerticalAlignment::Center);
    m_pin->setPreferredSize(m_ui->du(12), m_ui->du(12));
    m_pin->setScalingMethod(ScalingMethod::AspectFit);
    m_pin->setLoadEffect(ImageViewLoadEffect::None);
    m_pin->setVisible(false);

    // The play mark of the Stories tiles (StoryTile.qml), not the U+25B6 glyph, which shows as an emoji.
    m_play = new ImageView();
    m_play->setHorizontalAlignment(HorizontalAlignment::Center);
    m_play->setVerticalAlignment(VerticalAlignment::Center);
    m_play->setPreferredSize(m_ui->du(12), m_ui->du(12)); // 2x the Stories tiles'
    m_play->setImageSource(Card::url("asset:///images/play.png"));
    m_play->setOpacity(0.85f);
    // A chip of black at 50 %, 1 du in from its corner (padding: a docked label's margins are ignored).
    m_lengthBox = new Container();
    m_lengthBox->setHorizontalAlignment(wide ? HorizontalAlignment::Left : HorizontalAlignment::Right);
    m_lengthBox->setVerticalAlignment(VerticalAlignment::Bottom);
    m_lengthBox->setLeftPadding(m_ui->du(1));
    m_lengthBox->setRightPadding(m_ui->du(1));
    m_lengthBox->setBottomPadding(m_ui->du(1));
    m_lengthChip = new Container();
    m_lengthChip->setLayout(new DockLayout());
    m_lengthPill = Card::pill("#80000000");
    m_lengthChip->add(m_lengthPill);
    Container *lengthChip = new Container();
    lengthChip->setLeftPadding(m_ui->du(1));
    lengthChip->setRightPadding(m_ui->du(1));
    lengthChip->setTopPadding(m_ui->du(0.5));
    lengthChip->setBottomPadding(m_ui->du(0.5));
    m_length = new Label();
    m_length->setTextFormat(TextFormat::Plain);
    m_length->textStyle()->setBase(SystemDefaults::TextStyles::smallText());
    m_length->textStyle()->setFontSize(FontSize::PercentageValue);
    m_length->textStyle()->setColor(Color::White);
    lengthChip->add(m_length);
    m_lengthChip->add(lengthChip);
    m_lengthBox->add(m_lengthChip);

    // A spoiler: the picture under this is blurred (MediaData) until a tap.
    m_cover = cover();
    m_cover->setBackground(Card::color("#66000000"));
    Label *spoiler = docked(HorizontalAlignment::Center, VerticalAlignment::Center);
    spoiler->setText(Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Spoiler")));
    spoiler->textStyle()->setFontWeight(FontWeight::Bold);
    spoiler->textStyle()->setColor(Color::White);
    m_cover->add(spoiler);
    // While fetching the preview is dimmed so the spinner shows, and the play mark gives way to it.
    m_dim = cover();
    m_dim->setBackground(Card::color("#99000000"));
    m_dim->setVisible(false);
    m_photoSpin = spinner();
    m_photoSpin->setPreferredSize(m_ui->du(9), m_ui->du(9));
    m_photoRing = ring(m_ui->du(9));

    m_photo->add(m_thumb);
    m_photo->add(m_none);
    m_photo->add(m_pin);
    m_photo->add(m_play);
    m_photo->add(m_cover);
    m_photo->add(m_dim);
    // The corners' masks (setCorner): the top left's image turned 90 degrees for each next corner; a turned square keeps its box, so
    // the dock still puts it.
    for (int i = 0; i < 4; i++) {
        m_corner[i] = new ImageView();
        m_corner[i]->setHorizontalAlignment(i == 0 || i == 3 ? HorizontalAlignment::Left : HorizontalAlignment::Right);
        m_corner[i]->setVerticalAlignment(i < 2 ? VerticalAlignment::Top : VerticalAlignment::Bottom);
        m_corner[i]->setScalingMethod(ScalingMethod::Fill);
        m_corner[i]->setLoadEffect(ImageViewLoadEffect::None);
        m_corner[i]->setImageSource(Card::url("asset:///images/corner.png"));
        m_corner[i]->setRotationZ(90 * i);
        m_corner[i]->setVisible(false);
        m_photo->add(m_corner[i]);
    }
    m_stamp = new Container();
    m_stamp->setHorizontalAlignment(HorizontalAlignment::Right);
    m_stamp->setVerticalAlignment(VerticalAlignment::Bottom);
    m_stamp->setRightPadding(m_ui->du(1));
    m_stamp->setBottomPadding(m_ui->du(1));
    m_photo->add(m_lengthBox); // over the corners' masks
    m_photo->add(m_stamp);
    m_photo->add(m_photoSpin);
    m_photo->add(m_photoRing);

    // Always an Image in thumb, an empty one without a picture, so a recycled card never keeps the previous row's.
    m_stickerBox = new Container();
    m_stickerBox->setTopMargin(0);
    m_stickerBox->setLayout(new DockLayout());
    m_stickerImage = new ImageView();
    m_stickerImage->setScalingMethod(ScalingMethod::AspectFit);
    m_stickerImage->setLoadEffect(ImageViewLoadEffect::None);
    m_stickerStamp = new Container();
    m_stickerStamp->setHorizontalAlignment(HorizontalAlignment::Right);
    m_stickerStamp->setVerticalAlignment(VerticalAlignment::Bottom);
    m_stickerSpin = spinner();
    m_stickerSpin->setPreferredSize(m_ui->du(9), m_ui->du(9));
    m_stickerBox->add(m_stickerImage);
    m_stickerBox->add(m_stickerSpin);
    m_stickerBox->add(m_stickerStamp);
    m_stickerText = new Label();
    m_stickerText->setTopMargin(0);
    m_stickerText->setBottomMargin(0);
    m_stickerText->setText(Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Sticker")));

    // An icon, the name over the size, and the spinner; it fills the card, so a long name is cut by the column.
    m_file = new Container();
    m_file->setHorizontalAlignment(HorizontalAlignment::Fill);
    m_file->setLayout(Card::across());
    m_icon = new ImageView();
    m_icon->setVerticalAlignment(VerticalAlignment::Center);
    m_icon->setPreferredWidth(m_ui->du(5));
    m_icon->setPreferredHeight(m_ui->du(5));
    m_icon->setScalingMethod(ScalingMethod::AspectFit);
    m_emoji = new Label();
    m_emoji->setVerticalAlignment(VerticalAlignment::Center);

    Container *words = new Container();
    words->setVerticalAlignment(VerticalAlignment::Center);
    words->setLeftMargin(m_ui->du(1));
    Card::quota(words, 1);
    m_name = new Label();
    m_name->setBottomMargin(0);
    m_name->setMultiline(false);
    m_info = new Label();
    m_info->setTopMargin(0);
    m_info->setBottomMargin(0);
    m_info->setMultiline(false);
    words->add(m_name);
    words->add(m_info);

    m_fileSpin = new ActivityIndicator();
    m_fileSpin->setVerticalAlignment(VerticalAlignment::Center);
    m_fileSpin->setLeftMargin(m_ui->du(1));
    m_fileRing = ring(m_ui->du(6));
    m_fileRing->setLeftMargin(m_ui->du(1));
    m_file->add(m_icon);
    m_file->add(m_emoji);
    m_file->add(words);
    m_file->add(m_fileSpin);
    m_file->add(m_fileRing);

    m_root->add(m_photo);
    m_root->add(m_stickerBox);
    m_root->add(m_stickerText);
    m_root->add(m_file);
    setRoot(m_root);

    if (!connect(list, SIGNAL(mediaLoadingIdChanged()), this, SLOT(refresh())))
        qWarning("cards: the list has no mediaLoadingIdChanged");
    if (!connect(list, SIGNAL(mediaProgressChanged()), this, SLOT(refresh()))
        || !connect(list, SIGNAL(mediaProgressTextChanged()), this, SLOT(refresh())))
        qWarning("cards: the list has no mediaProgressChanged");
    if (!connect(list, SIGNAL(mediaUploadsChanged()), this, SLOT(refresh())))
        qWarning("cards: the list has no mediaUploadsChanged");
}

void MediaBubble::setCorner(int corner, const Color &behind, int radius)
{
    ImageView *mask = m_corner[corner];
    mask->setVisible(radius > 0);
    if (radius > 0) {
        mask->setPreferredSize(m_ui->px(radius), m_ui->px(radius));
        mask->setFilterColor(behind);
    }
}

void MediaBubble::restyle()
{
    const int body = Card::bodySize(m_list);
    const int small = Card::smallSize(m_list);
    const Color plain = m_ui->palette()->plain();
    if (m_styled && body == m_body && small == m_small && plain == m_plain)
        return;
    m_styled = true;
    m_body = body;
    m_small = small;
    m_plain = plain;

    m_length->textStyle()->setFontSizeValue(qRound(72 * Card::textScale(m_list)));
    const Color quiet = m_ui->palette()->secondaryTextOnPlain();
    m_none->setBackground(Card::color(Card::pageColor(m_list)));
    Card::style(m_noneText, m_list, body);
    m_noneText->textStyle()->setFontStyle(FontStyle::Italic);
    m_noneText->textStyle()->setColor(quiet);
    Card::style(m_stickerText, m_list, body);
    m_stickerText->textStyle()->setFontStyle(FontStyle::Italic);
    m_stickerText->textStyle()->setColor(quiet);
    Card::style(m_emoji, m_list, 200);
    Card::style(m_name, m_list, body);
    Card::style(m_info, m_list, small);
    m_info->textStyle()->setColor(quiet);
    m_fileRing->setFilterColor(m_ui->palette()->textOnPlain()); // white would vanish on the light theme
}

void MediaBubble::show(const QVariantMap &msg)
{
    m_msg = msg;
    const QString media = str("media");
    const bool location = media == "location";
    const bool contact = media == "contact";
    const bool video = media == "video";
    const bool spoiler = flag("spoiler");
    const bool hasThumb = flag("hasThumb");
    m_picture = media == "photo" || video || location;
    m_sticker = media == "sticker";
    restyle();

    setBottomMargin(str("text").isEmpty() || m_wide ? 0 : m_ui->du(0.5));
    // Air above and below a picture so it doesn't touch the name line or caption; none in the picture card.
    const float air = (m_picture || m_sticker) && !m_wide ? m_ui->du(1) : 0;
    m_root->setTopPadding(air);
    m_root->setBottomPadding(air);

    m_photo->setVisible(m_picture);
    if (m_picture) {
        // A tall photo is cut at 50 du (AspectFill crops it); in the picture card it is square. A location's map is half as tall as wide.
        // A view-once photo or video: Telegram's flame over grey, half a picture's height (scripts/gen-once.py).
        const bool once = flag("once");
        m_photo->setPreferredHeight(once ? (m_wide ? m_wide : m_ui->du(40)) / 2
                                    : location ? (m_wide ? m_wide : m_ui->du(40)) / 2
                                    : m_wide ? m_wide
                                             : qMin(m_ui->du(50), m_ui->du(40) * float(m_msg.value("ratio").toDouble())));
        m_thumb->setVisible(hasThumb || once);
        m_thumb->setImage(once ? Image(Card::url("asset:///images/once.png")) : m_msg.value("thumb").value<Image>());
        m_none->setVisible(!hasThumb && !once);
        m_noneText->setText(video ? Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Video"))
                            : location ? Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Location"))
                                       : Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Photo")));
        // Red, or Tengram's blue while a live location runs; set only when that changes.
        m_pin->setVisible(location && hasThumb);
        const int pinLive = flag("liveOn") ? 1 : 0;
        if (location && hasThumb && pinLive != m_pinLive) {
            m_pinLive = pinLive;
            m_pin->setImageSource(Card::url(pinLive ? "asset:///images/map_pin_live.png" : "asset:///images/map_pin.png"));
        }
        m_play->setVisible(video && !spoiler && !once);
        m_cover->setVisible(spoiler);
    }

    // Picture on its way: the sticker's square, empty, with a spinner in the middle.
    const bool waiting = m_sticker && !hasThumb && !flag("stickerFailed");
    m_stickerBox->setVisible(m_sticker && (hasThumb || waiting));
    m_stickerSpin->setRunning(waiting);
    if (m_sticker) {
        // 30 du at Normal (Settings > Chats > Sticker size); set at each show, so the cards follow a change.
        // ponytail: drawn at 180 px (kStickerPx) and scaled, so Big is softer; draw at the view's size if it shows.
        const float side = m_ui->du(30 * Prefs::stickerScale());
        m_stickerImage->setPreferredSize(side, side);
        // The box too: an ImageView with no image takes no room, and the waiting square would shrink to its spinner.
        m_stickerBox->setPreferredSize(side, side);
    }
    m_stickerText->setVisible(m_sticker && !hasThumb && !waiting);
    const bool tgs = m_sticker && flag("tgs");
    // Played once its picture shows, so a sticker whose file comes after its row doesn't play unseen and then show its still.
    const QString stickerId = tgs && hasThumb ? str("id") : QString();
    StickerPlayer *player = StickerPlayer::instance();
    // A new row in this card: the other row's sticker stops first. A sent sticker under its own id names its temporary one (wasId):
    // the same message, which plays on.
    const bool newRow = stickerId != m_stickerId && (stickerId.isEmpty() || str("wasId") != m_stickerId);
    if (newRow)
        player->release(m_stickerImage);
    m_stickerId = stickerId;
    const Image still = m_msg.value("thumb").value<Image>();
    if (m_sticker && !player->playing(m_stickerImage))
        m_stickerImage->setImage(still);
    if (newRow && tgs && Prefs::stickerPlay() != 2)
        player->play(m_stickerImage, still, str("path"), Prefs::stickerPlay() == 0);

    const bool file = !m_picture && !m_sticker;
    m_file->setVisible(file);
    if (file) {
        m_icon->setVisible(contact);
        if (contact)
            m_icon->setImageSource(Card::url("file:///usr/share/icons/ic_add_contact.png"));
        m_emoji->setVisible(!contact);
        // A download arrow until the file is on the phone (set at each show: a recycled bubble, a row rewritten after the download).
        m_emoji->setText(QString::fromUtf8(m_msg.value("mediaState").toInt() != 2 ? "\xE2\xAC\x87\xEF\xB8\x8F"
                                           : media == "audio" ? "\xF0\x9F\x8E\xB5" : "\xF0\x9F\x93\x84"));

        const QString fileName = str("fileName");
        m_name->setText(contact ? str("summary")
                        : !fileName.isEmpty() ? fileName
                        : media == "audio" ? Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Audio file"))
                        : Card::tr(kContext, QT_TRANSLATE_NOOP("MediaBubble", "Document")));

        const QString contactInfo = str("contactInfo");
        m_info->setVisible(!contact || !contactInfo.isEmpty());
        QStringList parts;
        if (!str("sizeText").isEmpty())
            parts << str("sizeText");
        if (!str("durationText").isEmpty())
            parts << str("durationText");
        m_infoText = contact ? contactInfo : parts.join(QString::fromUtf8(" \xC2\xB7 "));
    }
    refresh();
}

// The spinner of whichever part is shown, the ring once bytes have arrived, and their count.
void MediaBubble::refresh()
{
    if (m_msg.isEmpty())
        return;
    // A send that failed (state 4) keeps its last entry: the ring is for state 0, sending, only.
    const QVariantMap up = m_msg.value("state").toInt() == 0
        ? m_list->property("mediaUploads").toMap().value(str("id")).toMap() : QVariantMap();
    const bool loading = !up.isEmpty() || m_list->property("mediaLoadingId").toString() == str("id");
    const qreal progress = !up.isEmpty() ? up.value("progress").toReal()
                           : loading ? m_list->property("mediaProgress").toReal() : 0;
    const bool filling = progress > 0;
    const QString words = !up.isEmpty() ? up.value("text").toString()
                          : loading ? m_list->property("mediaProgressText").toString() : QString();
    const bool video = str("media") == "video" && !flag("spoiler") && !flag("once");
    const bool file = !m_picture && !m_sticker;
    m_photoSpin->setRunning(loading && m_picture && !filling);
    m_photoRing->setVisible(loading && m_picture && filling);
    m_dim->setVisible(loading && m_picture);
    m_noneText->setVisible(!loading);
    m_play->setVisible(video && !loading);
    const QString length = words.isEmpty() ? str("durationText") : words;
    m_lengthBox->setVisible(video && !length.isEmpty());
    if (video) {
        const bool round = Card::isRound(m_list);
        m_lengthPill->setVisible(round);
        if (round)
            m_lengthChip->resetBackground();
        else
            m_lengthChip->setBackground(Card::color("#80000000"));
    }
    m_length->setText(length);
    m_fileSpin->setRunning(loading && file && !filling);
    m_fileSpin->setVisible(!(loading && file && filling));
    m_fileRing->setVisible(loading && file && filling);
    m_info->setText(words.isEmpty() ? m_infoText : words);
    if (filling) {
        const QString frame = QString("asset:///images/ring/ring_%1.png")
                                  .arg(qRound(progress * 24), 2, 10, QLatin1Char('0'));
        (m_picture ? m_photoRing : m_fileRing)->setImageSource(QUrl(frame));
    }
}

void MediaBubble::setPressed(bool on)
{
    if (on)
        m_file->setBackground(Card::color(Card::pressColor(m_list)));
    else
        m_file->resetBackground();
}

void MediaBubble::onTap()
{
    if (flag("spoiler")) {
        MessageModel *model = qobject_cast<MessageModel *>(m_list->dataModel());
        if (model)
            model->unspoil(str("id"));
    } else if (!m_sticker) {
        Card::call(m_list, "openMedia", m_msg);
    } else if (flag("tgs") && Prefs::stickerPlay() != 2) {
        StickerPlayer::instance()->play(m_stickerImage, m_msg.value("thumb").value<Image>(), str("path"),
                                        Prefs::stickerPlay() == 0);
    }
}
