// The `messages` table. An update only queues an operation; flush() runs the queue in one transaction, then sends the
// `msgs` events and the replies that waited for the commit. A row is written only when its `sig` (a hash) differs.

#include "engine.h"

#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <variant>

namespace {

using td_api::object_ptr;

constexpr std::size_t kEventIds = 200;  // most ids in one `msgs` event

// One column's value: NULL, an integer, text or a blob.
struct Blob {
  std::string data;
};
using Val = std::variant<std::monostate, std::int64_t, std::string, Blob>;

// The columns that are written, in table order (`deleted`, `media` and `starred` keep their defaults, `sig` is last).
enum Col {
  kChat, kId, kTs, kOut, kState, kSender, kSenderName, kKind, kText, kQuoteId, kQuotePreview, kEdited, kDuration,
  kWaveform, kMediaState, kPlayed, kThumb, kWidth, kHeight, kSize, kPath, kExtra, kTopic, kCols
};

struct Row {
  std::int64_t chat = 0, id = 0;
  Val v[kCols];
};

void set_text(Row &r, Col c, const std::string &s) {  // "" is NULL
  if (!s.empty()) {
    r.v[c] = s;
  }
}

const std::string &caption(const object_ptr<td_api::formattedText> &t) {
  static const std::string none;
  return t ? t->text_ : none;
}

bool downloaded(const td_api::file *f) {
  return f && f->local_ && f->local_->is_downloading_completed_;
}

void set_file(Row &r, const td_api::file *f) {
  if (!f) {
    return;
  }
  if (f->expected_size_ > 0) {
    r.v[kSize] = f->expected_size_;
  }
  if (downloaded(f)) {
    r.v[kMediaState] = 2;
    r.v[kPath] = f->local_->path_;
  } else {
    r.v[kMediaState] = 1;
  }
}

void set_thumb(Row &r, const td_api::minithumbnail *t) {
  if (t && !t->data_.empty()) {
    r.v[kThumb] = Blob{t->data_};
  }
}

// extra: a JSON object with what `fill` puts in it, or NULL when that is nothing.
template <class F>
Val extra_of(F &&fill) {
  std::string s = td::json_encode<std::string>(td::json_object(std::forward<F>(fill)));
  return s == "{}" ? Val() : Val(std::move(s));
}

// The `extra.ent` code of an entity type and its argument, if any; false for a type left out.
bool entity_code(const td_api::TextEntityType &t, const char *&code, std::string &argument, bool &has_argument) {
  has_argument = false;
  switch (t.get_id()) {
    case td_api::textEntityTypeBold::ID:
      code = "b";
      return true;
    case td_api::textEntityTypeItalic::ID:
      code = "i";
      return true;
    case td_api::textEntityTypeUnderline::ID:
      code = "u";
      return true;
    case td_api::textEntityTypeStrikethrough::ID:
      code = "s";
      return true;
    case td_api::textEntityTypeSpoiler::ID:
      code = "sp";
      return true;
    case td_api::textEntityTypeCode::ID:
      code = "c";
      return true;
    case td_api::textEntityTypePre::ID:
      code = "p";
      return true;
    case td_api::textEntityTypePreCode::ID:
      code = "p";
      argument = static_cast<const td_api::textEntityTypePreCode &>(t).language_;
      has_argument = !argument.empty();
      return true;
    case td_api::textEntityTypeBlockQuote::ID:
    case td_api::textEntityTypeExpandableBlockQuote::ID:
      code = "q";
      return true;
    case td_api::textEntityTypeTextUrl::ID:
      code = "a";
      argument = static_cast<const td_api::textEntityTypeTextUrl &>(t).url_;
      has_argument = true;
      return true;
    case td_api::textEntityTypeUrl::ID:
      code = "a";
      return true;
    case td_api::textEntityTypeMention::ID:
      code = "m";
      return true;
    case td_api::textEntityTypeMentionName::ID:
      code = "m";
      argument = std::to_string(static_cast<const td_api::textEntityTypeMentionName &>(t).user_id_);
      has_argument = true;
      return true;
    case td_api::textEntityTypeHashtag::ID:
      code = "h";
      return true;
    case td_api::textEntityTypeBotCommand::ID:
      code = "cmd";
      return true;
    case td_api::textEntityTypeEmailAddress::ID:
      code = "e";
      return true;
    case td_api::textEntityTypePhoneNumber::ID:
      code = "t";
      return true;
    default:
      return false;
  }
}

// Adds one member (`"key":value`, already JSON) before extra's closing brace; extra is never "{}" (that is NULL).
void append_extra(Row &r, const std::string &member) {
  if (auto *old = std::get_if<std::string>(&r.v[kExtra])) {
    old->pop_back();
    *old += "," + member + "}";
  } else {
    r.v[kExtra] = "{" + member + "}";
  }
}

// The formatting of the text a row shows goes into extra as `ent`: [offset, length, code(, argument)] for each
// entity we keep, offsets and lengths as TDLib gives them (UTF-16 code units).
void add_entities(Row &r, const td_api::formattedText *text) {
  if (!text) {
    return;
  }
  bool any = false;
  const std::string list = td::json_encode<std::string>(td::json_array([&](auto &all) {
    for (const auto &e : text->entities_) {
      const char *code = nullptr;
      std::string argument;
      bool has_argument = false;
      if (e && e->type_ && entity_code(*e->type_, code, argument, has_argument)) {
        any = true;
        all(td::json_array([&](auto &one) {
          one(e->offset_);
          one(e->length_);
          one(code);
          if (has_argument) {
            one(argument);
          }
        }));
      }
    }
  }));
  if (any) {
    append_extra(r, "\"ent\":" + list);
  }
}

// The reactions under a message go into extra as `reactions`: [{e, n, me?}] in TDLib's order, one for each emoji
// (custom emoji and the paid reaction are left out). `reactors: true` when Telegram can list who reacted (msg.reactors).
void add_reactions(Row &r, const td_api::message &m) {
  if (!m.interaction_info_ || !m.interaction_info_->reactions_) {
    return;
  }
  bool any = false;
  const std::string list = td::json_encode<std::string>(td::json_array([&](auto &all) {
    for (const auto &re : m.interaction_info_->reactions_->reactions_) {
      if (!re || !re->type_ || re->type_->get_id() != td_api::reactionTypeEmoji::ID) {
        continue;
      }
      any = true;
      all(td::json_object([&](auto &one) {
        one("e", static_cast<const td_api::reactionTypeEmoji &>(*re->type_).emoji_);
        one("n", re->total_count_);
        if (re->is_chosen_) {
          one("me", td::JsonBool(true));
        }
      }));
    }
  }));
  if (any) {
    append_extra(r, "\"reactions\":" + list);
  }
  const auto &reactions = *m.interaction_info_->reactions_;
  if (reactions.can_get_added_reactions_ && !reactions.reactions_.empty()) {
    append_extra(r, "\"reactors\":true");
  }
}

// A channel post with a discussion group carries its comment count as `comments`, 0 too: the UI shows the button by
// the member. TDLib sends reply_info only then.
void add_comments(Row &r, const td_api::message &m) {
  if (m.is_channel_post_ && m.interaction_info_ && m.interaction_info_->reply_info_) {
    append_extra(r, "\"comments\":" + std::to_string(m.interaction_info_->reply_info_->reply_count_));
  }
}

// An inline button's kind in `extra.kb`. inline_rows has left out the hidden kinds (web app, buy, game).
const char *button_kind(const td_api::InlineKeyboardButtonType &t) {
  switch (t.get_id()) {
    case td_api::inlineKeyboardButtonTypeCallback::ID:
      return "c";
    case td_api::inlineKeyboardButtonTypeUrl::ID:
      return "u";
    case td_api::inlineKeyboardButtonTypeLoginUrl::ID:
      return "l";
    case td_api::inlineKeyboardButtonTypeSwitchInline::ID:
      return "s";
    case td_api::inlineKeyboardButtonTypeUser::ID:
      return "p";
    case td_api::inlineKeyboardButtonTypeCopyText::ID:
      return "y";
    case td_api::inlineKeyboardButtonTypeCallbackWithPassword::ID:
      return "pw";
    default:  // inlineKeyboardButtonTypeDisabled
      return "x";
  }
}

// A button's style in `extra.kb`; nullptr for the default one, which is left out.
const char *style_code(const td_api::ButtonStyle *s) {
  switch (s ? s->get_id() : 0) {
    case td_api::buttonStylePrimary::ID:
      return "p";
    case td_api::buttonStyleDanger::ID:
      return "d";
    case td_api::buttonStyleSuccess::ID:
      return "s";
    case td_api::buttonStyleLink::ID:
      return "l";
    default:
      return nullptr;
  }
}

// A bot's inline keyboard goes into extra as `kb`: rows of [text, kind(, style)] as inline_rows filters them, so the UI's
// (row, col) are what a press finds. No payloads: a press fetches the message again.
void add_keyboard(Row &r, const td_api::message &m) {
  if (!m.reply_markup_ || m.reply_markup_->get_id() != td_api::replyMarkupInlineKeyboard::ID) {
    return;
  }
  const auto rows = inline_rows(static_cast<const td_api::replyMarkupInlineKeyboard &>(*m.reply_markup_));
  if (rows.empty()) {
    return;
  }
  append_extra(r, "\"kb\":" + td::json_encode<std::string>(td::json_array([&](auto &all) {
                    for (const auto &row : rows) {
                      all(td::json_array([&](auto &cells) {
                        for (const td_api::inlineKeyboardButton *b : row) {
                          cells(td::json_array([&](auto &one) {
                            one(b->text_);
                            one(button_kind(*b->type_));
                            if (const char *style = style_code(b->style_.get())) {
                              one(style);
                            }
                          }));
                        }
                      }));
                    }
                  })));
}

}  // namespace

// The text, of those kinds of content that show a formatted one (a document's is its caption), or nullptr.
const td_api::formattedText *shown_text(const td_api::MessageContent &c) {
  switch (c.get_id()) {
    case td_api::messageText::ID:
      return static_cast<const td_api::messageText &>(c).text_.get();
    case td_api::messagePhoto::ID:
      return static_cast<const td_api::messagePhoto &>(c).caption_.get();
    case td_api::messageVideo::ID:
      return static_cast<const td_api::messageVideo &>(c).caption_.get();
    case td_api::messageAnimation::ID:
      return static_cast<const td_api::messageAnimation &>(c).caption_.get();
    case td_api::messageVoiceNote::ID:
      return static_cast<const td_api::messageVoiceNote &>(c).caption_.get();
    case td_api::messageAudio::ID:
      return static_cast<const td_api::messageAudio &>(c).caption_.get();
    case td_api::messageDocument::ID:
      return static_cast<const td_api::messageDocument &>(c).caption_.get();
    default:
      return nullptr;
  }
}

namespace {

// A sticker message's sticker, or an animated emoji's (nullptr when it has none); nullptr for any other content.
const td_api::sticker *message_sticker(const td_api::MessageContent &c) {
  if (c.get_id() == td_api::messageSticker::ID) {
    return static_cast<const td_api::messageSticker &>(c).sticker_.get();
  }
  if (c.get_id() == td_api::messageAnimatedEmoji::ID) {
    const auto &a = static_cast<const td_api::messageAnimatedEmoji &>(c).animated_emoji_;
    return a ? a->sticker_.get() : nullptr;
  }
  return nullptr;
}

const td_api::photoSize *largest(const td_api::photo &p) {
  const td_api::photoSize *best = nullptr;
  for (const auto &s : p.sizes_) {
    if (s && (!best || std::int64_t{s->width_} * s->height_ > std::int64_t{best->width_} * best->height_)) {
      best = s.get();
    }
  }
  return best;
}

// The shorter side, in px, a photo's display size reaches at least: 400 lets a 16:9 photo's 800 px size (450 high)
// qualify, instead of the whole photo.
constexpr int kDisplaySide = 400;

// The size of a photo a bubble shows before the photo is opened: the smallest whose shorter side is at least
// kDisplaySide px, or the largest when none reaches that (a small photo).
const td_api::photoSize *display_size(const td_api::photo &p) {
  const td_api::photoSize *fit = nullptr;
  for (const auto &s : p.sizes_) {
    if (s && std::min(s->width_, s->height_) >= kDisplaySide &&
        (!fit || std::min(s->width_, s->height_) < std::min(fit->width_, fit->height_))) {
      fit = s.get();
    }
  }
  return fit ? fit : largest(p);
}

// TDLib's waveform is 5-bit samples packed least significant bit first (sample i is bits 5i to 5i+4 of the
// byte stream). The row has 64 bytes of 0 to 100: sample i*N/64 of the N there are, scaled. "" when empty.
std::string waveform64(const std::string &bits) {
  const std::size_t n = bits.size() * 8 / 5;
  if (n == 0) {
    return "";
  }
  std::string out(64, '\0');
  for (std::size_t i = 0; i < 64; ++i) {
    const std::size_t first = i * n / 64 * 5;
    int sample = 0;
    for (std::size_t bit = 0; bit < 5; ++bit) {
      const std::size_t k = first + bit;
      sample |= ((static_cast<unsigned char>(bits[k / 8]) >> (k % 8)) & 1) << bit;
    }
    out[i] = static_cast<char>(sample * 100 / 31);
  }
  return out;
}

std::string origin_name(const td_api::MessageOrigin &o);

void content(Row &r, const td_api::message &m) {
  r.v[kKind] = 7;
  r.v[kText] = std::string("Message");
  if (!m.content_) {
    return;
  }
  const td_api::MessageContent &c = *m.content_;
  bool has_point = false;  // a location, venue or live location with its point (for extra.preview below)
  double point_lat = 0, point_lon = 0;
  switch (c.get_id()) {
    case td_api::messageText::ID: {
      auto &t = static_cast<const td_api::messageText &>(c);
      r.v[kKind] = 0;
      r.v[kText] = caption(t.text_);
      if (const auto *p = t.link_preview_.get()) {
        r.v[kExtra] = extra_of([&](auto &o) {
          if (!p->title_.empty()) {
            o("title", p->title_);
          }
          if (!caption(p->description_).empty()) {
            o("desc", caption(p->description_));
          }
          if (!p->url_.empty()) {
            o("url", p->url_);
          }
        });
      }
      break;
    }
    case td_api::messagePhoto::ID: {
      auto &p = static_cast<const td_api::messagePhoto &>(c);
      r.v[kKind] = 1;
      r.v[kText] = Val();
      set_text(r, kText, caption(p.caption_));
      if (p.has_spoiler_) {
        append_extra(r, "\"spoiler\":true");  // Telegram covers it until it is tapped
      }
      if (p.photo_) {
        set_thumb(r, p.photo_->minithumbnail_.get());
        if (const auto *big = largest(*p.photo_)) {
          r.v[kWidth] = big->width_;
          r.v[kHeight] = big->height_;
        }
      }
      break;
    }
    case td_api::messageVideo::ID: {
      auto &p = static_cast<const td_api::messageVideo &>(c);
      r.v[kKind] = 2;
      r.v[kText] = Val();
      set_text(r, kText, caption(p.caption_));
      if (p.has_spoiler_) {
        append_extra(r, "\"spoiler\":true");
      }
      if (const auto *v = p.video_.get()) {
        r.v[kDuration] = v->duration_;
        r.v[kWidth] = v->width_;
        r.v[kHeight] = v->height_;
        set_thumb(r, v->minithumbnail_.get());
      }
      break;
    }
    case td_api::messageAnimation::ID: {
      auto &p = static_cast<const td_api::messageAnimation &>(c);
      r.v[kKind] = 2;
      r.v[kText] = Val();
      set_text(r, kText, caption(p.caption_));
      r.v[kExtra] = extra_of([](auto &o) { o("gif", td::JsonTrue()); });
      if (p.has_spoiler_) {
        append_extra(r, "\"spoiler\":true");
      }
      if (const auto *a = p.animation_.get()) {
        r.v[kDuration] = a->duration_;
        r.v[kWidth] = a->width_;
        r.v[kHeight] = a->height_;
        set_thumb(r, a->minithumbnail_.get());
      }
      break;
    }
    case td_api::messageVideoNote::ID: {
      auto &p = static_cast<const td_api::messageVideoNote &>(c);
      r.v[kKind] = 2;
      r.v[kText] = Val();
      r.v[kPlayed] = p.is_viewed_ ? 1 : 0;
      if (const auto *v = p.video_note_.get()) {
        r.v[kDuration] = v->duration_;
        r.v[kWidth] = v->length_;
        r.v[kHeight] = v->length_;
        set_thumb(r, v->minithumbnail_.get());
      }
      break;
    }
    case td_api::messageVoiceNote::ID: {
      auto &p = static_cast<const td_api::messageVoiceNote &>(c);
      r.v[kKind] = 3;
      r.v[kText] = Val();
      set_text(r, kText, caption(p.caption_));
      r.v[kPlayed] = p.is_listened_ ? 1 : 0;
      if (const auto *v = p.voice_note_.get()) {
        r.v[kDuration] = v->duration_;
        const std::string wave = waveform64(v->waveform_);
        if (!wave.empty()) {
          r.v[kWaveform] = Blob{wave};
        }
      }
      break;
    }
    case td_api::messageDocument::ID: {
      auto &p = static_cast<const td_api::messageDocument &>(c);
      r.v[kKind] = 4;
      r.v[kText] = Val();
      if (!caption(p.caption_).empty()) {
        r.v[kExtra] = extra_of([&](auto &o) { o("caption", caption(p.caption_)); });
      }
      if (const auto *d = p.document_.get()) {
        set_text(r, kText, d->file_name_);
        set_thumb(r, d->minithumbnail_.get());
      }
      break;
    }
    case td_api::messageSticker::ID:
    case td_api::messageAnimatedEmoji::ID: {
      // A text of one emoji comes as messageAnimatedEmoji (TDLib's option disable_animated_emoji is off): Telegram's
      // animated sticker of that emoji, a sticker row; without one (a custom emoji TDLib doesn't know yet), a text.
      const td_api::sticker *s = message_sticker(c);
      if (!s && c.get_id() == td_api::messageAnimatedEmoji::ID) {
        r.v[kKind] = 0;
        set_text(r, kText, static_cast<const td_api::messageAnimatedEmoji &>(c).emoji_);
        break;
      }
      r.v[kKind] = 5;
      r.v[kText] = Val();
      if (!s) {
        break;
      }
      r.v[kWidth] = s->width_;
      r.v[kHeight] = s->height_;
      const bool animated = s->format_ && s->format_->get_id() != td_api::stickerFormatWebp::ID;
      const std::string &emoji = c.get_id() == td_api::messageAnimatedEmoji::ID
                                     ? static_cast<const td_api::messageAnimatedEmoji &>(c).emoji_
                                     : s->emoji_;
      r.v[kExtra] = extra_of([&](auto &o) {
        if (!emoji.empty()) {
          o("emoji", emoji);
        }
        if (animated) {
          o("animated", td::JsonTrue());
        }
      });
      break;
    }
    case td_api::messageAudio::ID: {
      auto &p = static_cast<const td_api::messageAudio &>(c);
      r.v[kKind] = 8;
      r.v[kText] = Val();
      set_text(r, kText, caption(p.caption_));
      if (const auto *a = p.audio_.get()) {
        r.v[kDuration] = a->duration_;
        r.v[kExtra] = extra_of([&](auto &o) {
          if (!a->title_.empty()) {
            o("title", a->title_);
          }
          if (!a->performer_.empty()) {
            o("performer", a->performer_);
          }
          if (!a->file_name_.empty()) {
            o("name", a->file_name_);
          }
        });
      }
      break;
    }
    case td_api::messageLocation::ID:
    case td_api::messageVenue::ID:
    case td_api::messageLiveLocation::ID: {
      const td_api::location *where = nullptr;
      const td_api::liveLocation *live = nullptr;
      r.v[kKind] = 9;
      r.v[kText] = Val();
      if (c.get_id() == td_api::messageLocation::ID) {
        where = static_cast<const td_api::messageLocation &>(c).location_.get();
      } else if (c.get_id() == td_api::messageLiveLocation::ID) {
        live = static_cast<const td_api::messageLiveLocation &>(c).location_.get();
        where = live ? live->location_.get() : nullptr;
        r.v[kEdited] = 0;  // a live location is edited at every move: not "edited" (overrides row_of's)
      } else if (const auto *v = static_cast<const td_api::messageVenue &>(c).venue_.get()) {
        where = v->location_.get();
        r.v[kText] = v->title_ + "\n" + v->address_;
      }
      if (where) {
        has_point = true;
        point_lat = where->latitude_;
        point_lon = where->longitude_;
        r.v[kExtra] = extra_of([&](auto &o) {
          o("lat", where->latitude_);
          o("lon", where->longitude_);
          if (live) {
            o("live", td::JsonTrue());
            std::int64_t stopped_at = 0;  // a stop of ours not carried out yet: ended as of the tap
            o("until", location_stopping(m.chat_id_, m.id_, stopped_at) ? stopped_at
                       : live->live_period_ == INT32_MAX                ? std::int64_t{0}
                                                                        : std::int64_t{m.date_} + live->live_period_);
            o("at", m.edit_date_ > 0 ? m.edit_date_ : m.date_);  // when the position was last updated
            if (live->heading_ > 0) {
              o("heading", live->heading_);
            }
            if (live->proximity_alert_radius_ > 0) {
              o("alert", live->proximity_alert_radius_);
            }
          }
        });
      }
      break;
    }
    case td_api::messageContact::ID: {
      auto &p = static_cast<const td_api::messageContact &>(c);
      r.v[kKind] = 10;
      r.v[kText] = Val();
      if (const auto *k = p.contact_.get()) {
        const std::string name = k->first_name_ + (k->last_name_.empty() ? "" : " " + k->last_name_);
        set_text(r, kText, name);
        r.v[kExtra] = extra_of([&](auto &o) {
          o("contacts", td::json_array([&](auto &list) {
              list(td::json_object([&](auto &one) {
                one("name", name);
                one("tel", td::json_array([&](auto &tel) {
                      if (!k->phone_number_.empty()) {
                        tel(k->phone_number_);
                      }
                    }));
              }));
            }));
        });
      }
      break;
    }
    case td_api::messagePoll::ID: {
      auto &p = static_cast<const td_api::messagePoll &>(c);
      r.v[kKind] = 11;
      r.v[kText] = Val();
      if (const auto *poll = p.poll_.get()) {
        set_text(r, kText, caption(poll->question_));
        r.v[kExtra] = extra_of([&](auto &o) {
          o("options", td::json_array([&](auto &list) {
              for (const auto &option : poll->options_) {
                list(option ? caption(option->text_) : std::string());
              }
            }));
          o("max", poll->allows_multiple_answers_ ? 0 : 1);
          // TDLib's counts (0 in an open poll we have not voted in, unless ours), our answers as option positions,
          // and how many voted. No voters' names: polls are anonymous here.
          o("votes", td::json_array([&](auto &list) {
              for (const auto &option : poll->options_) {
                list(option ? option->voter_count_ : 0);
              }
            }));
          o("mine", td::json_array([&](auto &list) {
              for (std::size_t i = 0; i < poll->options_.size(); ++i) {
                // A vote TDLib is still sending counts: it shows at the tap, not a second later.
                if (poll->options_[i] && (poll->options_[i]->is_chosen_ || poll->options_[i]->is_being_chosen_)) {
                  list(static_cast<std::int32_t>(i));
                }
              }
            }));
          o("voted", poll->total_voter_count_);
          if (poll->is_closed_) {
            o("closed", td::JsonBool(true));
          }
          // A quiz, or a poll that doesn't allow changing a vote: TDLib refuses a second one ("Can't revote").
          if (!poll->allows_revoting_) {
            o("fixed", td::JsonBool(true));
          }
        });
      }
      break;
    }
    case td_api::messageCall::ID: {
      auto &p = static_cast<const td_api::messageCall &>(c);
      r.v[kKind] = 13;
      const char *what = call_missed(m) ? (p.is_video_ ? "missed_video_call" : "missed_call")
                                        : (p.is_video_ ? "video_call" : "call");
      r.v[kText] = std::string(what);
      if (p.duration_ > 0) {
        r.v[kExtra] = extra_of([&](auto &o) { o("secs", p.duration_); });
      }
      break;
    }
    // What TDLib leaves of a self-destructed message: opened (here or on another device) or out of time.
    case td_api::messageExpiredPhoto::ID:
      r.v[kKind] = 13;
      r.v[kText] = std::string("expired_photo");
      break;
    case td_api::messageExpiredVideo::ID:
      r.v[kKind] = 13;
      r.v[kText] = std::string("expired_video");
      break;
    case td_api::messageExpiredVideoNote::ID:
      r.v[kKind] = 13;
      r.v[kText] = std::string("expired_video_message");
      break;
    case td_api::messageExpiredVoiceNote::ID:
      r.v[kKind] = 13;
      r.v[kText] = std::string("expired_voice");
      break;
    default: {
      bool service = false;
      const std::string body = message_body(m, service);
      if (service) {
        r.v[kKind] = 6;
        r.v[kText] = body;
      }
      break;
    }
  }
  const td_api::file *full = message_file(m);
  set_file(r, full);
  // extra.once: nothing of the picture is in the row, not even the tiny thumbnail; the file is on the server until its one media.get.
  if (opens_once(m)) {
    r.v[kThumb] = Val();
    r.v[kPath] = Val();
    r.v[kMediaState] = 1;
    append_extra(r, "\"once\":true");
  }
  // extra.preview of a location: the map location_map fetched for this point; a moved live location has none until
  // the UI asks for the new point's.
  if (has_point) {
    const std::string map = map_path(point_lat, point_lon);
    if (access(map.c_str(), F_OK) == 0) {
      append_extra(r, "\"preview\":" + td::json_encode<std::string>(td::JsonString(map)));
    }
  }
  // extra.preview: the picture a bubble shows before its file is opened, when it is here. A photo's goes away once
  // the photo itself is here: the UI makes a sharper one from that.
  const td_api::file *preview = message_preview_file(m);
  if (downloaded(preview) && !(c.get_id() == td_api::messagePhoto::ID && downloaded(full))) {
    append_extra(r, "\"preview\":" + td::json_encode<std::string>(td::JsonString(preview->local_->path_)));
  }
  if (m.forward_info_) {
    append_extra(r, "\"forwarded\":true");
    const std::string name = m.forward_info_->origin_ ? origin_name(*m.forward_info_->origin_) : std::string();
    if (!name.empty()) {
      append_extra(r, "\"fwdName\":" + td::json_encode<std::string>(td::JsonString(name)));
    }
  }
  // extra.album: Telegram's album, its messages share it (a string: it exceeds 2^53). The UI groups by it.
  if (m.media_album_id_ != 0) {
    append_extra(r, "\"album\":\"" + std::to_string(m.media_album_id_) + "\"");
  }
  // A self-destruct timer, and when its running countdown ends in unix seconds so the UI counts down without rewrites.
  // Rounded up: TDLib never says 0 before the end.
  if (m.self_destruct_type_ && m.self_destruct_type_->get_id() == td_api::messageSelfDestructTypeTimer::ID) {
    const auto &timer = static_cast<const td_api::messageSelfDestructTypeTimer &>(*m.self_destruct_type_);
    append_extra(r, "\"ttl\":" + std::to_string(timer.self_destruct_time_));
  }
  if (m.self_destruct_in_ > 0) {
    append_extra(r, "\"expiresAt\":" + std::to_string(static_cast<std::int64_t>(std::time(nullptr)) +
                                                     static_cast<std::int64_t>(std::ceil(m.self_destruct_in_))));
  }
  add_reactions(r, m);
  add_comments(r, m);
  add_entities(r, shown_text(c));
}

// The forum topic a message belongs to: messageTopicForum's id; General (1) for a message of a forum chat that has no
// topic; 0 anywhere else.
std::int32_t topic_of(const td_api::message &m) {
  if (m.topic_id_ && m.topic_id_->get_id() == td_api::messageTopicForum::ID) {
    return static_cast<const td_api::messageTopicForum &>(*m.topic_id_).forum_topic_id_;
  }
  ChatBrief chat = {};
  return chat_brief(m.chat_id_, chat) && chat.forum ? 1 : 0;
}

// The topic column: the forum topic, or in a non-forum supergroup the comment thread's root id. A root with
// reply_info is its own thread even when its topic_id_ is null.
std::int64_t column_topic(const td_api::message &m) {
  if (const std::int32_t topic = topic_of(m)) {
    return topic;
  }
  if (m.topic_id_ && m.topic_id_->get_id() == td_api::messageTopicThread::ID) {
    return static_cast<const td_api::messageTopicThread &>(*m.topic_id_).message_thread_id_;
  }
  ChatBrief chat = {};
  if (m.interaction_info_ && m.interaction_info_->reply_info_ && chat_brief(m.chat_id_, chat) && chat.kind == 1 &&
      !chat.forum) {
    return m.id_;
  }
  return 0;
}

// The name a message's origin (a reply's or a forward's, TDLib's messageOrigin) goes by: "" when it has none.
std::string origin_name(const td_api::MessageOrigin &o) {
  switch (o.get_id()) {
    case td_api::messageOriginUser::ID:
      return user_name(static_cast<const td_api::messageOriginUser &>(o).sender_user_id_, true);
    case td_api::messageOriginHiddenUser::ID:
      return static_cast<const td_api::messageOriginHiddenUser &>(o).sender_name_;
    case td_api::messageOriginChat::ID:
      return chat_title(static_cast<const td_api::messageOriginChat &>(o).sender_chat_id_);
    case td_api::messageOriginChannel::ID:
      return chat_title(static_cast<const td_api::messageOriginChannel &>(o).chat_id_);
    default:
      return "";
  }
}

std::set<std::pair<std::int64_t, std::int64_t>> refresh;   // (chat, id) edited: fetched again at the next flush

// A reply to another chat's message (extra.qname, qkind), by the replying (chat, id). TDLib's reply carries the origin
// and any quote but not the message, so getRepliedMessage fetches it once and the row is written again from it.
// ponytail: never pruned, one small entry per cross-chat reply seen since the engine started.
struct Foreign {
  std::string name, text;
  std::int64_t kind = 7;
};
std::map<std::pair<std::int64_t, std::int64_t>, Foreign> foreign;

void foreign_quote(Row &r, const td_api::message &m, const td_api::messageReplyToMessage &q) {
  const std::pair<std::int64_t, std::int64_t> key{m.chat_id_, m.id_};
  auto found = foreign.find(key);
  if (found == foreign.end()) {
    Foreign f;
    f.name = q.origin_ ? origin_name(*q.origin_) : chat_title(q.chat_id_);
    const bool quoted = q.quote_ && q.quote_->text_;
    if (quoted) {
      f.text = q.quote_->text_->text_;
    }
    found = foreign.emplace(key, std::move(f)).first;
    tdlib.send(td_api::make_object<td_api::getRepliedMessage>(m.chat_id_, m.id_), [key, quoted](Obj o) {
      if (as_error(o)) {  // what the reply carried stays
        return;
      }
      const auto &rm = static_cast<const td_api::message &>(*o);
      Row t;
      content(t, rm);
      Foreign &f = foreign[key];
      // The full name, as a row's sender_name and the name the reply carried (origin_name).
      std::string name = rm.sender_id_ && rm.sender_id_->get_id() == td_api::messageSenderUser::ID
                             ? user_name(static_cast<const td_api::messageSenderUser &>(*rm.sender_id_).user_id_, true)
                             : sender_name(rm);
      if (name.empty()) {
        name = chat_title(rm.chat_id_);
      }
      if (!name.empty()) {
        f.name = name;
      }
      if (const auto *kind = std::get_if<std::int64_t>(&t.v[kKind])) {
        f.kind = *kind;
      }
      if (!quoted) {  // a part the user quoted is what Telegram shows
        const auto *text = std::get_if<std::string>(&t.v[kText]);
        f.text = text ? *text : "";
      }
      refresh.insert(key);
      mark_dirty();
    });
  }
  const Foreign &f = found->second;
  set_text(r, kQuotePreview, one_line(f.text));
  std::string member = "\"qkind\":" + std::to_string(f.kind);
  if (!f.name.empty()) {
    member = "\"qname\":" + td::json_encode<std::string>(td::JsonString(f.name)) + "," + member;
  }
  append_extra(r, member);
}

Row row_of(const td_api::message &m) {
  Row r;
  r.chat = m.chat_id_;
  r.id = m.id_;
  ChatBrief chat = {};  // a chat that is not mirrored: a person's, nothing read
  chat_brief(m.chat_id_, chat);

  r.v[kChat] = std::to_string(m.chat_id_);
  r.v[kId] = std::to_string(m.id_);
  r.v[kTs] = m.date_;
  r.v[kOut] = m.is_outgoing_ ? 1 : 0;
  r.v[kEdited] = m.edit_date_ > 0 ? 1 : 0;
  r.v[kTopic] = column_topic(m);
  r.v[kMediaState] = 0;
  r.v[kPlayed] = 0;

  int state = 0;
  if (m.is_outgoing_) {
    if (m.sending_state_ && m.sending_state_->get_id() == td_api::messageSendingStatePending::ID) {
      state = 0;
    } else if (m.sending_state_) {
      state = 4;
    } else {
      state = m.id_ <= chat.read_outbox ? 3 : 1;
    }
  }
  r.v[kState] = state;

  if (chat.kind == 1 && m.sender_id_) {  // groups only
    if (m.sender_id_->get_id() == td_api::messageSenderUser::ID) {
      const std::int64_t user = static_cast<const td_api::messageSenderUser &>(*m.sender_id_).user_id_;
      r.v[kSender] = std::to_string(user);
      set_text(r, kSenderName, user_name(user, true));
    } else {
      const std::int64_t from = static_cast<const td_api::messageSenderChat &>(*m.sender_id_).chat_id_;
      r.v[kSender] = std::to_string(from);
      set_text(r, kSenderName, chat_title(from));
    }
  }

  if (m.reply_to_ && m.reply_to_->get_id() == td_api::messageReplyToMessage::ID) {
    auto &q = static_cast<const td_api::messageReplyToMessage &>(*m.reply_to_);
    if (q.chat_id_ == m.chat_id_ && q.message_id_ != 0) {  // same chat only
      r.v[kQuoteId] = std::to_string(q.message_id_);
    } else if (q.chat_id_ != 0 && q.chat_id_ != m.chat_id_ && q.message_id_ != 0) {
      foreign_quote(r, m, q);
    }
  }

  content(r, m);
  // Telegram clears a mention only when viewMessages names this very message.
  if (m.contains_unread_mention_) {
    append_extra(r, "\"unreadMention\":true");
  }
  add_keyboard(r, m);
  // extra.via: the inline bot the message was sent through, by its username; left out when unknown.
  if (m.via_bot_user_id_ != 0 && !user_username(m.via_bot_user_id_).empty()) {
    append_extra(r, "\"via\":" + td::json_encode<std::string>(td::JsonString(user_username(m.via_bot_user_id_))));
  }
  // extra.bot: in a group, the username of a bot that sent the message, for its `/cmd@bot`; left out when unknown.
  if (chat.kind == 1 && m.sender_id_ && m.sender_id_->get_id() == td_api::messageSenderUser::ID) {
    const std::int64_t user = static_cast<const td_api::messageSenderUser &>(*m.sender_id_).user_id_;
    if (user_is_bot(user) && !user_username(user).empty()) {
      append_extra(r, "\"bot\":" + td::json_encode<std::string>(td::JsonString(user_username(user))));
    }
  }
  return r;
}

enum Stmt {
  kInsert, kSelSig, kSelText, kSelKind, kSelPlayed, kSelTopic, kDelete, kIdsInRange, kIdsRead, kSetRead, kSetPlayed,
  kSetTr, kChanges, kStmts
};

const char *const kSql[kStmts] = {
    "INSERT OR REPLACE INTO messages(chat, id, ts, out, state, sender, sender_name, kind, text, quote_id, "
    "quote_preview, edited, duration, waveform, media_state, played, thumb, width, height, size, path, extra, topic, "
    "sig, tr, tr_lang) VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21, ?22, "
    "?23, ?24, (SELECT tr FROM messages WHERE chat = ?1 AND id = ?2 AND text IS ?9), "
    "(SELECT tr_lang FROM messages WHERE chat = ?1 AND id = ?2 AND text IS ?9))",
    "SELECT sig, extra FROM messages WHERE chat = ?1 AND id = ?2",
    "SELECT text FROM messages WHERE chat = ?1 AND id = ?2",
    "SELECT kind FROM messages WHERE chat = ?1 AND id = ?2",
    "SELECT played FROM messages WHERE chat = ?1 AND id = ?2",
    "SELECT topic FROM messages WHERE chat = ?1 AND id = ?2",
    "DELETE FROM messages WHERE chat = ?1 AND id = ?2",
    "SELECT id FROM messages WHERE chat = ?1 AND CAST(id AS INTEGER) >= ?2 AND CAST(id AS INTEGER) < ?3 AND "
    "(?4 < 0 OR topic = ?4)",
    "SELECT id FROM messages WHERE chat = ?1 AND out = 1 AND state = 1 AND CAST(id AS INTEGER) <= ?2",
    "UPDATE messages SET state = 3, sig = NULL WHERE chat = ?1 AND out = 1 AND state = 1 AND CAST(id AS INTEGER) <= ?2",
    "UPDATE messages SET played = 1, sig = NULL WHERE chat = ?1 AND id = ?2",
    "UPDATE messages SET tr = ?3, tr_lang = ?4 WHERE chat = ?1 AND id = ?2 AND text = ?5 AND "
    "COALESCE((SELECT translate FROM chats WHERE jid = ?1), '') IN ('', ?4)",
    "SELECT changes()",
};

td::SqliteStatement stmts[kStmts];

bool prepare() {
  bool all = true;
  for (int i = 0; i < kStmts; ++i) {
    if (stmts[i].empty()) {
      stmts[i] = db.prepare(kSql[i]);
    }
    all = all && !stmts[i].empty();
  }
  return all;
}

std::vector<std::function<void()>> ops;                    // what flush() is to do, in order
std::map<std::int64_t, std::vector<std::int64_t>> changed;  // per chat: the ids written or deleted, event to come
struct Reply {
  std::uint64_t conn;
  std::string id, result;
};
std::vector<Reply> replies;

void note(std::int64_t chat, std::int64_t id) {
  changed[chat].push_back(id);
}

void check(const td::Status &s, const char *what) {
  if (s.is_error()) {
    say("chats.db: messages: %s: %s", what, s.message().c_str());
  }
}

// FNV-1a over the row's values, each with its type, so no two different rows differ only by where a boundary is.
std::int64_t sig_of(const Row &r) {
  std::uint64_t h = 14695981039346656037ull;
  auto byte = [&](unsigned char b) {
    h ^= b;
    h *= 1099511628211ull;
  };
  auto number = [&](std::uint64_t n) {
    for (int i = 0; i < 8; ++i) {
      byte(static_cast<unsigned char>(n >> (8 * i)));
    }
  };
  auto bytes = [&](const std::string &s) {
    number(s.size());
    for (char ch : s) {
      byte(static_cast<unsigned char>(ch));
    }
  };
  for (const Val &v : r.v) {
    byte(static_cast<unsigned char>(v.index()));
    if (const auto *n = std::get_if<std::int64_t>(&v)) {
      number(static_cast<std::uint64_t>(*n));
    } else if (const auto *s = std::get_if<std::string>(&v)) {
      bytes(*s);
    } else if (const auto *b = std::get_if<Blob>(&v)) {
      bytes(b->data);
    }
  }
  return static_cast<std::int64_t>(h);
}

td::Status bind_val(td::SqliteStatement &s, int i, const Val &v) {
  if (const auto *n = std::get_if<std::int64_t>(&v)) {
    return s.bind_int64(i, *n);
  }
  if (const auto *t = std::get_if<std::string>(&v)) {
    return s.bind_string(i, *t);
  }
  if (const auto *b = std::get_if<Blob>(&v)) {
    return s.bind_blob(i, b->data);
  }
  return s.bind_null(i);
}

// The chat and the id, bound as the text the columns hold. The strings outlive the step: bind_string does not copy.
struct Key {
  std::string chat, id;
  Key(std::int64_t c, std::int64_t i) : chat(std::to_string(c)), id(std::to_string(i)) {
  }
  td::Status bind(td::SqliteStatement &s) const {
    TRY_STATUS(s.bind_string(1, chat));
    return s.bind_string(2, id);
  }
};

// A statement that is stepped once and reset; `row` tells whether it produced a row.
td::Status step_once(Stmt which, const Key &key, bool &row) {
  auto &s = stmts[which];
  s.reset();
  TRY_STATUS(key.bind(s));
  auto status = s.step();
  row = s.has_row();
  return status;
}

// The one-line text of the message this one replies to, when the table has it.
Val quote_preview(const Row &r) {
  const auto *quoted = std::get_if<std::string>(&r.v[kQuoteId]);
  if (!quoted) {
    return Val();
  }
  const Key key(r.chat, std::stoll(*quoted));
  bool row = false;
  auto status = step_once(kSelText, key, row);
  Val out;
  if (status.is_ok() && row && stmts[kSelText].view_datatype(0) == td::SqliteStatement::Datatype::Text) {
    out = one_line(stmts[kSelText].view_string(0).str());
  }
  stmts[kSelText].reset();
  return out;
}

// The `"local":"local-n"` member of extra: msg.send's name for the UI's local row ([a-z0-9-]), "" for none. JSON
// escapes a quote inside a string, so the search can't match a text.
std::string local_member(const std::string &extra) {
  const std::string tag = "\"local\":\"";
  const auto at = extra.find(tag);
  const auto end = at == std::string::npos ? at : extra.find('"', at + tag.size());
  return end == std::string::npos ? std::string() : extra.substr(at, end + 1 - at);
}

// The local member of the stored row's extra, from kSelSig's second column; "" when there is no row or no member.
std::string stored_local(bool row) {
  auto &s = stmts[kSelSig];
  return row && s.view_datatype(1) == td::SqliteStatement::Datatype::Text ? local_member(s.view_string(1).str())
                                                                          : std::string();
}

// Our temporary ids swapped for their message's own id this run: a late answer naming one (a getMessage asked while
// sending) must not write its row back.
// ponytail: never pruned, one pair per message sent in a run.
std::set<std::pair<std::int64_t, std::int64_t>> swapped;

void put(Row r) {
  if (swapped.count({r.chat, r.id})) {
    return;
  }
  if (std::get_if<std::string>(&r.v[kQuoteId])) {  // a reply to another chat has none: row_of wrote the preview
    r.v[kQuotePreview] = quote_preview(r);
  }
  const Key key(r.chat, r.id);
  bool row = false;
  check(step_once(kSelSig, key, row), "sig");
  auto &old = stmts[kSelSig];
  // A row keeps extra.local through untagged rewrites of the same id (media.get, refresh, a history page): the UI
  // pairs it with its local row only by it.
  const std::string keep = stored_local(row);
  const auto *now = std::get_if<std::string>(&r.v[kExtra]);
  if (!keep.empty() && (!now || local_member(*now).empty())) {
    append_extra(r, keep);
  }
  const std::int64_t sig = sig_of(r);
  const bool same = row && old.view_datatype(0) == td::SqliteStatement::Datatype::Integer && old.view_int64(0) == sig;
  old.reset();
  if (same) {
    return;
  }
  auto &s = stmts[kInsert];
  s.reset();
  td::Status status;
  for (int i = 0; i < kCols && status.is_ok(); ++i) {
    status = bind_val(s, i + 1, r.v[i]);
  }
  if (status.is_ok()) {
    status = s.bind_int64(kCols + 1, sig);
  }
  if (status.is_ok()) {
    status = s.step();
  }
  s.reset();
  check(status, "insert");
  if (status.is_ok()) {
    note(r.chat, r.id);
  }
}

// AND text: an edit that landed meanwhile keeps its cleared columns. A chat with its own language keeps its rows in it;
// a translation to another language is only the reply.
void translated(std::int64_t chat, std::int64_t id, const std::string &source, const std::string &tr,
                const std::string &lang) {
  const Key key(chat, id);
  auto &s = stmts[kSetTr];
  s.reset();
  td::Status status = key.bind(s);
  if (status.is_ok()) {
    status = s.bind_string(3, tr);
  }
  if (status.is_ok()) {
    status = s.bind_string(4, lang);
  }
  if (status.is_ok()) {
    status = s.bind_string(5, source);
  }
  if (status.is_ok()) {
    status = s.step();
  }
  s.reset();
  check(status, "translation");
  auto &c = stmts[kChanges];
  c.reset();
  const bool did = c.step().is_ok() && c.has_row() && c.view_int32(0) > 0;
  c.reset();
  if (status.is_ok() && did) {
    note(chat, id);
  }
}

// Deletes the row. The id is named in the event when there was one, or when `always`. The row's topic is fetched again.
void erase(std::int64_t chat, std::int64_t id, bool always) {
  const Key key(chat, id);
  bool existed = false, unused = false;
  check(step_once(kSelTopic, key, existed), "exists");
  const std::int32_t topic = existed ? stmts[kSelTopic].view_int32(0) : 0;
  stmts[kSelTopic].reset();
  if (existed) {
    check(step_once(kDelete, key, unused), "delete");
    stmts[kDelete].reset();
    topics_note(chat, topic);
  }
  if (existed || always) {
    note(chat, id);
  }
}

// The ids in the first column of what the statement returns, once its parameters 2 and up are bound by `bind`.
template <class F>
std::vector<std::int64_t> ids_of(Stmt which, std::int64_t chat, F &&bind, const char *what) {
  std::vector<std::int64_t> ids;
  const std::string c = std::to_string(chat);
  auto &s = stmts[which];
  s.reset();
  td::Status status = s.bind_string(1, c);
  if (status.is_ok()) {
    status = bind(s);
  }
  if (status.is_ok()) {
    status = s.step();
  }
  while (status.is_ok() && s.has_row()) {
    ids.push_back(std::stoll(s.view_string(0).str()));
    status = s.step();
  }
  check(status, what);
  s.reset();
  return ids;
}

// The ids of the chat's rows from `oldest` up to, not including, `upper`; only those of `topic` unless it is -1.
std::vector<std::int64_t> ids_in_range(std::int64_t chat, std::int64_t topic, std::int64_t oldest,
                                       std::int64_t upper) {
  return ids_of(kIdsInRange, chat, [&](td::SqliteStatement &s) {
    TRY_STATUS(s.bind_int64(2, oldest));
    TRY_STATUS(s.bind_int64(3, upper));
    return s.bind_int64(4, topic);
  }, "range");
}

void reconcile(std::int64_t chat, std::int64_t topic, const std::vector<Row> &rows, std::int64_t oldest,
               std::int64_t upper) {
  std::set<std::int64_t> fetched;
  for (const Row &r : rows) {
    fetched.insert(r.id);
    put(r);
  }
  for (std::int64_t id : ids_in_range(chat, topic, oldest, upper)) {
    if (!fetched.count(id)) {
      erase(chat, id, false);
    }
  }
}

// Our sent messages (state 1) up to `upto` become read (state 3), with sig NULL so TDLib's next copy rewrites the row.
void read_outbox(std::int64_t chat, std::int64_t upto) {
  const std::vector<std::int64_t> ids =
      ids_of(kIdsRead, chat, [&](td::SqliteStatement &s) { return s.bind_int64(2, upto); }, "read");
  if (ids.empty()) {
    return;
  }
  ids_of(kSetRead, chat, [&](td::SqliteStatement &s) { return s.bind_int64(2, upto); }, "set read");
  for (std::int64_t id : ids) {
    note(chat, id);
  }
}

void opened(std::int64_t chat, std::int64_t id) {
  const Key key(chat, id);
  bool row = false;
  check(step_once(kSelPlayed, key, row), "played");
  const bool unplayed = row && stmts[kSelPlayed].view_int64(0) == 0;
  stmts[kSelPlayed].reset();
  if (unplayed) {
    check(step_once(kSetPlayed, key, row), "set played");  // sig NULL, as in read_outbox
    stmts[kSetPlayed].reset();
    note(chat, id);
  }
}

}  // namespace

// The file of a message that has one: a photo's largest size, a video, animation, video note, voice note,
// document, audio file or sticker. nullptr for the rest.
const td_api::file *message_file(const td_api::message &m) {
  if (!m.content_) {
    return nullptr;
  }
  const td_api::MessageContent &c = *m.content_;
  switch (c.get_id()) {
    case td_api::messagePhoto::ID: {
      const auto &p = static_cast<const td_api::messagePhoto &>(c);
      const td_api::photoSize *big = p.photo_ ? largest(*p.photo_) : nullptr;
      return big ? big->photo_.get() : nullptr;
    }
    case td_api::messageVideo::ID: {
      const auto &v = static_cast<const td_api::messageVideo &>(c).video_;
      return v ? v->video_.get() : nullptr;
    }
    case td_api::messageAnimation::ID: {
      const auto &a = static_cast<const td_api::messageAnimation &>(c).animation_;
      return a ? a->animation_.get() : nullptr;
    }
    case td_api::messageVideoNote::ID: {
      const auto &v = static_cast<const td_api::messageVideoNote &>(c).video_note_;
      return v ? v->video_.get() : nullptr;
    }
    case td_api::messageVoiceNote::ID: {
      const auto &v = static_cast<const td_api::messageVoiceNote &>(c).voice_note_;
      return v ? v->voice_.get() : nullptr;
    }
    case td_api::messageDocument::ID: {
      const auto &d = static_cast<const td_api::messageDocument &>(c).document_;
      return d ? d->document_.get() : nullptr;
    }
    case td_api::messageAudio::ID: {
      const auto &a = static_cast<const td_api::messageAudio &>(c).audio_;
      return a ? a->audio_.get() : nullptr;
    }
    case td_api::messageSticker::ID:
    case td_api::messageAnimatedEmoji::ID: {
      const td_api::sticker *t = message_sticker(c);
      return t ? t->sticker_.get() : nullptr;
    }
    default:
      return nullptr;
  }
}

bool opens_once(const td_api::message &m) {
  return m.self_destruct_type_ && m.self_destruct_type_->get_id() == td_api::messageSelfDestructTypeImmediately::ID &&
         m.content_ && m.content_->get_id() != td_api::messageVoiceNote::ID;
}

// The file a bubble shows before the message's own file is opened (`extra.preview`, `media.get` with `preview`): a
// photo's display size, a video's, animation's or video note's JPEG thumbnail; else nullptr, as for a view-once message.
const td_api::file *message_preview_file(const td_api::message &m) {
  if (!m.content_ || opens_once(m)) {
    return nullptr;
  }
  const td_api::MessageContent &c = *m.content_;
  const td_api::thumbnail *thumb = nullptr;
  switch (c.get_id()) {
    case td_api::messagePhoto::ID: {
      const auto &p = static_cast<const td_api::messagePhoto &>(c).photo_;
      const td_api::photoSize *size = p ? display_size(*p) : nullptr;
      return size ? size->photo_.get() : nullptr;
    }
    case td_api::messageVideo::ID: {
      const auto &v = static_cast<const td_api::messageVideo &>(c).video_;
      thumb = v ? v->thumbnail_.get() : nullptr;
      break;
    }
    case td_api::messageAnimation::ID: {
      const auto &a = static_cast<const td_api::messageAnimation &>(c).animation_;
      thumb = a ? a->thumbnail_.get() : nullptr;
      break;
    }
    case td_api::messageVideoNote::ID: {
      const auto &v = static_cast<const td_api::messageVideoNote &>(c).video_note_;
      thumb = v ? v->thumbnail_.get() : nullptr;
      break;
    }
    default:
      return nullptr;
  }
  // Only a JPEG is a picture the UI's Image reads; any other format is left to the minithumbnail.
  if (!thumb || !thumb->format_ || thumb->format_->get_id() != td_api::thumbnailFormatJpeg::ID) {
    return nullptr;
  }
  return thumb->file_.get();
}

int message_kind(std::int64_t chat, std::int64_t id) {
  if (!prepare()) {
    return -1;
  }
  bool row = false;
  auto status = step_once(kSelKind, Key(chat, id), row);
  const int kind = status.is_ok() && row ? stmts[kSelKind].view_int32(0) : -1;
  stmts[kSelKind].reset();
  return kind;
}

void messages_queue(const td_api::message &m, const std::string &local) {
  Row row = row_of(m);
  if (!local.empty()) {
    append_extra(row, "\"local\":\"" + local + "\"");  // msg_send checked it is [a-z0-9-]
  }
  ops.push_back([row = std::move(row)] { put(row); });
  mark_dirty();
}

void messages_translated(std::int64_t chat, std::int64_t id, const std::string &source, const std::string &tr,
                         const std::string &lang) {
  ops.push_back([=] { translated(chat, id, source, tr, lang); });
  mark_dirty();
}

void messages_reconcile(std::int64_t chat, std::int64_t topic,
                        const std::vector<td_api::object_ptr<td_api::message>> &page, std::int64_t oldest,
                        std::int64_t upper) {
  auto rows = std::make_shared<std::vector<Row>>();
  for (const auto &m : page) {
    rows->push_back(row_of(*m));
  }
  ops.push_back([=] { reconcile(chat, topic, *rows, oldest, upper); });
  mark_dirty();
}

void queue_reply(std::uint64_t conn, const std::string &id, const std::string &result_json) {
  replies.push_back({conn, id, result_json});
  mark_dirty();
}

void messages_update(td_api::Object &update) {
  switch (update.get_id()) {
    case td_api::updateNewMessage::ID: {
      auto &u = static_cast<td_api::updateNewMessage &>(update);
      if (u.message_) {
        if (!u.message_->sending_state_) {  // ours, still sending: the topic is fetched when it is sent
          messages_queue(*u.message_);
          topics_note(u.message_->chat_id_, topic_of(*u.message_));
        } else {
          // The request's answer, right after this update, writes the row tagged with extra.local. An untagged row
          // reaching the UI first can't be paired with the local row (a one-emoji text becomes a sticker).
          upload_watch(*u.message_);  // media.progress while its file goes up
        }
      }
      break;
    }
    case td_api::updateMessageSendSucceeded::ID:
    case td_api::updateMessageSendFailed::ID: {  // the temporary id's row goes, the message's own is written
      const bool failed = update.get_id() == td_api::updateMessageSendFailed::ID;
      auto &sent = failed ? static_cast<td_api::updateMessageSendFailed &>(update).message_
                          : static_cast<td_api::updateMessageSendSucceeded &>(update).message_;
      const std::int64_t old_id = failed ? static_cast<td_api::updateMessageSendFailed &>(update).old_message_id_
                                         : static_cast<td_api::updateMessageSendSucceeded &>(update).old_message_id_;
      if (!sent) {
        break;
      }
      upload_forget(sent->chat_id_, old_id);
      // extra.was: the temporary id this row replaces, so the UI swaps exactly that row (order alone mixes up a burst).
      Row row = row_of(*sent);
      append_extra(row, "\"was\":\"" + std::to_string(old_id) + "\"");
      ops.push_back([chat = sent->chat_id_, old_id, row = std::move(row)]() mutable {
        // And the temporary row's extra.local: the UI may read this row before the temporary one, and the name is
        // all that pairs it with the local row.
        bool had = false;
        check(step_once(kSelSig, Key(chat, old_id), had), "local");
        const std::string keep = stored_local(had);
        stmts[kSelSig].reset();
        if (!keep.empty()) {
          append_extra(row, keep);
        }
        swapped.insert({chat, old_id});
        erase(chat, old_id, true);
        put(row);
      });
      mark_dirty();
      break;
    }
    case td_api::updateMessageContent::ID: {
      auto &u = static_cast<td_api::updateMessageContent &>(update);
      refresh.insert({u.chat_id_, u.message_id_});
      mark_dirty();
      break;
    }
    case td_api::updateMessageInteractionInfo::ID: {  // the reactions (and the views, which we do not keep)
      auto &u = static_cast<td_api::updateMessageInteractionInfo &>(update);
      refresh.insert({u.chat_id_, u.message_id_});
      mark_dirty();
      break;
    }
    case td_api::updateMessageEdited::ID: {
      auto &u = static_cast<td_api::updateMessageEdited &>(update);
      refresh.insert({u.chat_id_, u.message_id_});
      mark_dirty();
      break;
    }
    case td_api::updateDeleteMessages::ID: {
      auto &u = static_cast<td_api::updateDeleteMessages &>(update);
      if (u.is_permanent_) {  // not permanent: TDLib is only unloading its cache
        ops.push_back([chat = u.chat_id_, ids = u.message_ids_] {
          for (std::int64_t id : ids) {
            erase(chat, id, false);
          }
        });
        mark_dirty();
      }
      break;
    }
    case td_api::updateChatReadOutbox::ID: {
      auto &u = static_cast<td_api::updateChatReadOutbox &>(update);
      ops.push_back([chat = u.chat_id_, upto = u.last_read_outbox_message_id_] { read_outbox(chat, upto); });
      mark_dirty();
      break;
    }
    case td_api::updateMessageContentOpened::ID: {
      auto &u = static_cast<td_api::updateMessageContentOpened &>(update);
      ops.push_back([chat = u.chat_id_, id = u.message_id_] { opened(chat, id); });
      refresh.insert({u.chat_id_, u.message_id_});  // opening starts a self-destruct countdown: extra.expiresAt
      mark_dirty();
      break;
    }
    default:
      break;
  }
}

void messages_write() {
  if (ops.empty() && refresh.empty()) {
    return;
  }
  if (!prepare()) {
    ops.clear();
    refresh.clear();
    return;
  }
  // ponytail: nothing prunes old rows, chats.db grows with all history; prune the oldest per chat here if size matters.
  auto todo = std::move(ops);
  ops.clear();
  for (auto &op : todo) {
    op();
  }
  // An edited message is fetched again, once for the content update and the edit date together, if we have it.
  for (const auto &[chat, id] : std::exchange(refresh, {})) {
    bool row = false;
    check(step_once(kSelSig, Key(chat, id), row), "exists");
    stmts[kSelSig].reset();
    if (row) {
      tdlib.send(td_api::make_object<td_api::getMessage>(chat, id), [](Obj o) {
        if (as_error(o)) {  // gone in the meantime
          return;
        }
        auto &m = static_cast<td_api::message &>(*o);
        ChatBrief brief = {};
        if (chat_brief(m.chat_id_, brief) && brief.has_last && brief.last_id == m.id_) {
          chats_last_message(m);
        }
        messages_queue(m);
        topics_note(m.chat_id_, topic_of(m));
      });
    }
  }
}

void messages_events() {
  for (auto &[chat, ids] : changed) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    for (std::size_t i = 0; i < ids.size(); i += kEventIds) {
      const auto last = static_cast<std::ptrdiff_t>(std::min(i + kEventIds, ids.size()));
      const std::vector<std::int64_t> part(ids.begin() + static_cast<std::ptrdiff_t>(i), ids.begin() + last);
      server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) {
        o("ev", "msgs");
        o("chat", std::to_string(chat));
        o("ids", td::json_array(part, [](std::int64_t id) { return std::to_string(id); }));
      })));
    }
  }
  changed.clear();
}

void messages_replies() {
  for (const Reply &r : std::exchange(replies, {})) {
    server.reply_ok(r.conn, r.id, r.result);
  }
}

void messages_reset() {
  ops.clear();
  refresh.clear();
  changed.clear();
}

void messages_close() {
  for (auto &s : stmts) {
    s = td::SqliteStatement();
  }
}
