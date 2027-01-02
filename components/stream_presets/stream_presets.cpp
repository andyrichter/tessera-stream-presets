#include "stream_presets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace esphome::stream_presets {

using tessera::Font;
using tessera::Wish;
namespace ui = tessera::ui;

static constexpr int PER_PAGE = 6;  // keys of a page; a tile wide and high enough shows all twelve at once
static constexpr int VOLUME_STEP = 5;  // percent
static constexpr uint32_t ICON_PLAY = 0xF040A, ICON_PAUSE = 0xF03E4, ICON_STOP = 0xF04DB, ICON_POWER = 0xF0425,
                          ICON_DOWN = 0xF075E, ICON_UP = 0xF075D, ICON_RADIO = 0xF0439,
                          ICON_SWAP = 0xF0E73, ICON_RESET = 0xF17B3;

// How long a station that was tapped shows as starting while the player has not said yet that it plays.
static constexpr uint32_t PENDING_SECONDS = 15;

// Home Assistant's supported_features of a media player.
enum Feature : uint32_t {
  F_PAUSE = 1, F_VOLUME_SET = 4, F_TURN_ON = 128, F_TURN_OFF = 256, F_PLAY_MEDIA = 512, F_VOLUME_STEP = 1024,
  F_STOP = 4096, F_PLAY = 16384
};

// The keys of the row at the bottom. Only those the player can do are shown.
enum Control { C_POWER, C_DOWN, C_PLAY, C_UP, C_PAGE, CONTROLS };

static void copy(char *to, size_t room, const char *from) {
  strncpy(to, from ? from : "", room - 1);
  to[room - 1] = '\0';
}

// FNV-1a: an address as a number to compare, 0 for none.
static uint32_t hash_of(const char *text) {
  if (!text || !text[0]) return 0;
  uint32_t h = 2166136261u;
  for (; *text; ++text) h = (h ^ static_cast<uint8_t>(*text)) * 16777619u;
  return h ? h : 1;
}

// An address without its https:// or http://, as a player may report the one for the other.
static const char *bare(const char *url) {
  const char *p = strstr(url, "://");
  return p ? p + 3 : url;
}

static void trim(tessera::Text &t) {
  while (!t.empty() && t.back() == ' ') t.pop_back();
  size_t n = 0;
  while (n < t.size() && t[n] == ' ') ++n;
  t.erase(0, n);
}

// Whether an address starts here: its host has a dot or a port, and no space stands in it.
static bool host_at(const char *p) {
  while (*p == ' ') ++p;
  bool mark = false;
  for (; *p && *p != '/' && *p != '?'; ++p) {
    if (*p == ' ' || *p == '#' || *p == '%') return false;
    if (strncmp(p, "://", 3) == 0) return false;  // a whole address, found by itself
    mark |= *p == '.' || *p == ':';
  }
  return mark;
}

// A station as a person types it, name and address in one field of 64 characters. The sign between them stands for the
// start of the address: "Name#host/path" is https:// and "Name%host/path" is http://. A sign that belongs to the name
// ("100% Jazz") has no host behind it. A whole address after the name works too. Without an address `url` stays empty.
static void parse_station(const char *typed, tessera::Text &name, tessera::Text &url) {
  name = "";
  url = "";
  for (const char *p = typed; *p; ++p) {
    const bool sign = (*p == '#' || *p == '%') && host_at(p + 1);
    const bool whole = strncmp(p, "https://", 8) == 0 || strncmp(p, "http://", 7) == 0;
    if (!sign && !whole) continue;
    name.assign(typed, p - typed);
    if (sign) url = *p == '#' ? "https://" : "http://";
    tessera::Text rest(p + (sign ? 1 : 0));
    trim(rest);
    url += rest;
    // "Name # https://...": the sign before a whole address says nothing more.
    trim(name);
    if (whole && !name.empty() && (name.back() == '#' || name.back() == '%')) name.pop_back();
    trim(name);
    return;
  }
  name = typed;
  trim(name);
}

// The colours of the keys come from the look, as every colour of a tile: the screen's accent, the four colours of the
// Tessera mark and the red of an alert. "Each" gives the tab of every station a colour of its own, by its number.
enum Hue { H_ACCENT, H_GREEN, H_AMBER, H_BLUE, H_PURPLE, H_RED, H_EACH };
static constexpr int EACH[6] = {H_BLUE, H_GREEN, H_AMBER, H_RED, H_PURPLE, H_ACCENT};

static int hue_of(const char *name) {
  static const char *const names[] = {"accent", "green", "amber", "blue", "purple", "red", "each"};
  for (int i = 0; i < 7; ++i)
    if (name && strcmp(name, names[i]) == 0) return i;
  return H_ACCENT;
}

static int tab_hue_at(int hue, int index) { return hue == H_EACH ? EACH[index % 6] : hue; }

static lv_color_t hue_color(int hue) {
  switch (hue) {
    case H_GREEN: return ui::color(theme::MARK_GREEN);
    case H_AMBER: return ui::color(theme::MARK_AMBER);
    case H_BLUE: return ui::color(theme::MARK_BLUE);
    case H_PURPLE: return ui::color(theme::MARK_PURPLE);
    case H_RED: return ui::tone_color(tessera::Tone::ALERT, theme::ACCENT);
    default: return ui::color(theme::ACCENT);
  }
}

// The role of what stands on such a colour: amber is a light colour, so its text is dark.
static theme::Role on_role(int hue) { return hue == H_AMBER ? theme::INSTRUMENT : theme::ON_ACCENT; }

struct Key {
  int x = 0, y = 0, w = 0, h = 0;
  int badge_w = 0, badge_h = 0, text_x = 0, text_w = 0, area_top = 0, area_h = 0, lines_max = 1;
  lv_obj_t *back{}, *badge{}, *num{}, *text{};
};

static void place_text(const Key &k, const char *name);

// A station key: its number in a tab in the top left corner (the key clips it to its own rounded corner), and its name
// in up to two lines. On a key high enough the name stands under the tab over the whole width; on a lower one beside
// the tab, and on the lowest in one line.
static void make_station_key(lv_obj_t *parent, Key &k, int x, int y, int w, int h) {
  k.x = x, k.y = y, k.w = w, k.h = h;
  k.back = ui::block(parent, theme::ACCENT);
  lv_obj_set_size(k.back, w, h);
  lv_obj_set_pos(k.back, x, y);
  lv_obj_set_style_clip_corner(k.back, true, 0);

  const int pad = ui::px(10), line = ui::line_height(Font::BODY_LARGE);
  const int num_line = ui::line_height(Font::BODY);
  k.badge_h = num_line + ui::px(8);
  k.badge_w = std::max(k.badge_h + ui::px(6), ui::text_width("12", Font::BODY) + ui::px(18));
  k.badge = ui::block(k.back, theme::ACCENT);
  lv_obj_set_size(k.badge, k.badge_w, k.badge_h);
  lv_obj_set_pos(k.badge, 0, 0);
  lv_obj_set_style_radius(k.badge, ui::px(9), 0);
  k.num = ui::label(k.badge, Font::BODY, theme::ON_ACCENT);
  lv_obj_set_size(k.num, k.badge_w, num_line);
  lv_obj_set_style_text_align(k.num, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(k.num, LV_ALIGN_CENTER, 0, 0);

  k.text = ui::text(k.back, Font::BODY_LARGE, theme::INK);
  if (h >= k.badge_h + 2 * line + ui::px(8)) {          // high: under the tab, the whole width
    k.text_x = pad, k.text_w = std::max(1, w - 2 * pad);
    k.area_top = k.badge_h, k.area_h = h - k.badge_h;
  } else {                                               // lower: beside the tab
    k.text_x = k.badge_w + ui::px(8), k.text_w = std::max(1, w - k.text_x - pad);
    k.area_top = 0, k.area_h = h;
  }
  k.lines_max = k.area_h >= 2 * line + ui::px(6) ? 2 : 1;
  lv_obj_set_width(k.text, k.text_w);
  place_text(k, "");
}

// The name in one line or two, in the middle of its room; one too long for two lines in the smaller font.
static void place_text(const Key &k, const char *name) {
  const int wide = ui::text_width(name, Font::BODY_LARGE);
  int lines = k.lines_max > 1 && wide > k.text_w ? 2 : 1;
  // Lines break between words, so two of them hold less than twice the width.
  const Font font = wide > k.text_w * (lines == 2 ? 3 : 2) / 2 ? Font::BODY : Font::BODY_LARGE;
  const int line = ui::line_height(font);
  // A key too low for two lines of the large font may have the room for two of the small one.
  if (lines == 1 && font == Font::BODY && ui::text_width(name, font) > k.text_w && k.area_h >= 2 * line + ui::px(4)) lines = 2;
  ui::set_font(k.text, font);
  lv_obj_set_size(k.text, k.text_w, lines * line);
  lv_obj_set_pos(k.text, k.text_x, k.area_top + (k.area_h - lines * line) / 2);
}

// A key of the row at the bottom: an icon or a few characters in the middle.
static void make_control_key(lv_obj_t *parent, Key &k, int x, int y, int w, int h, Font font) {
  k.x = x, k.y = y, k.w = w, k.h = h;
  k.back = ui::block(parent, theme::ACCENT);
  lv_obj_set_size(k.back, w, h);
  lv_obj_set_pos(k.back, x, y);
  k.text = ui::label(k.back, font, theme::INK);
  lv_obj_set_size(k.text, std::max(1, w - 2 * ui::px(4)), ui::line_height(font));
  lv_obj_set_style_text_align(k.text, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(k.text, LV_ALIGN_CENTER, 0, 0);
}

// A finger counts for a key with a bit of room around it, as the keys stand close.
static bool inside(const Key &k, const tessera::Point &p) {
  if (!k.back || p.x < 0) return false;
  const int slack = ui::px(4);
  return p.x >= k.x - slack && p.x < k.x + k.w + slack && p.y >= k.y - slack && p.y < k.y + k.h + slack;
}

// A key in its colour while it is lit, else a soft key in the card's own colour, as Tessera's own keys. The tab with the
// number turns the colours round on a key that is lit, so that it still stands out.
static void paint_key(const Key &k, bool lit, bool dim, int tab_hue, int lit_hue) {
  if (!k.back) return;
  if (lit) {
    const lv_color_t fill = hue_color(lit_hue);
    lv_obj_set_style_bg_color(k.back, fill, 0);
    ui::set_color(k.text, on_role(lit_hue));
    if (k.badge) {
      lv_obj_set_style_bg_color(k.badge, ui::color(on_role(lit_hue)), 0);
      lv_obj_set_style_text_color(k.num, fill, 0);
    }
  } else {
    lv_obj_set_style_bg_color(k.back, lv_color_mix(ui::color(theme::INK), ui::card_color(), 26), 0);
    ui::set_color(k.text, dim ? theme::MUTED : theme::INK);
    if (k.badge) {
      lv_obj_set_style_bg_color(
          k.badge, dim ? lv_color_mix(ui::color(theme::INK), ui::card_color(), 40) : hue_color(tab_hue), 0);
      ui::set_color(k.num, dim ? theme::INK : on_role(tab_hue));
    }
  }
}

static void show(lv_obj_t *obj, bool visible) {
  if (!obj) return;
  if (visible) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

class StationsTile : public tessera::Tile {
 public:
  explicit StationsTile(StreamPresets *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    tile_ = c.tile;
    copy(entity_, sizeof(entity_), c.entity);
    for (int i = 0; i < STATIONS; ++i) {
      char key[12];
      snprintf(key, sizeof(key), "station_%d", i + 1);
      parse_station(c.options[key] | "", slots_[i].name, slots_[i].url);
      if (slots_[i].url.empty()) continue;
      if (slots_[i].name.empty()) slots_[i].name = bare(slots_[i].url.c_str());
      ++count_;
    }
    tab_hue_ = hue_of(c.options["tab_color"] | "accent");
    lit_hue_ = hue_of(c.options["lit_color"] | "accent");
    if (lit_hue_ == H_EACH) lit_hue_ = H_ACCENT;
    fill_sheet();
    arrange();

    // From the top: the station that plays and what it plays (two lines), the six keys of a page in two columns, and at
    // the bottom the row of controls. A tile too low for all that drops the two lines first, then the row, and shows as
    // many keys as fit.
    const int gap = gap_ = ui::px(ui::large() ? 10 : 6);
    const int title_h = ui::line_height(Font::TITLE), sub_h = ui::line_height(Font::BODY);
    const int min_h = std::max(ui::line_height(Font::BODY_LARGE) + ui::px(16), ui::mm(8));
    const int head_h = title_h + sub_h;

    // A wide, high tile (the 10-inch screens) shows all twelve stations at once, in 3 or 4 columns, and has no key for
    // the other page. Everything else shows six, in 1 to 3 columns, and a key that switches the page.
    int columns = width_ >= ui::px(260) ? 2 : 1;
    if (width_ >= ui::px(620)) columns = 3;
    const int columns12 = width_ >= ui::px(800) ? 4 : 3;
    const int rows12 = STATIONS / columns12;
    const int keys12_min = rows12 * min_h + (rows12 - 1) * gap;
    all_ = second_ && width_ >= ui::px(520) && height_ >= head_h + gap + keys12_min + gap + min_h;
    if (all_) columns = columns12;
    per_page_ = all_ ? STATIONS : PER_PAGE;
    const int rows_wanted = per_page_ / columns;
    const int keys_min = rows_wanted * min_h + (rows_wanted - 1) * gap;

    has_head_ = height_ >= head_h + gap + keys_min + gap + min_h;
    has_controls_ = height_ >= keys_min + gap + min_h;
    const int top = has_head_ ? head_h + gap : 0;
    const int controls_h = has_controls_ ? min_h : 0;
    const int region = height_ - top - (has_controls_ ? controls_h + gap : 0);
    const int rows_fit = std::max(1, (region + gap) / (min_h + gap));
    const int rows = std::min(rows_wanted, rows_fit);
    shown_ = std::min(per_page_, rows * columns);

    // Room for one key, or for one narrow column without all six: the tile is one key, with the station on it. A tap
    // plays or stops.
    mini_ = shown_ < 2 || (columns == 1 && shown_ < PER_PAGE);
    if (mini_) {
      shown_ = 0;
      const int icon_h = ui::line_height(Font::ICON);
      const int name_h = ui::line_height(Font::BODY_LARGE);
      if (height_ >= icon_h + name_h + sub_h) {
        icon_ = ui::label(c.parent, Font::ICON, theme::INK);
        lv_obj_set_pos(icon_, 0, 0);
      }
      const int lines = height_ >= name_h + sub_h ? name_h + sub_h : name_h;
      const int y = icon_ ? height_ - lines : (height_ - lines) / 2;
      make_line(c.parent, name_, Font::BODY_LARGE, theme::INK, y);
      if (lines > name_h) make_line(c.parent, sub_, Font::BODY, theme::MUTED, y + name_h);
      paint();
      return;
    }

    const int key_h = (region - (rows - 1) * gap) / rows;
    const int key_w = (width_ - (columns - 1) * gap) / columns;
    if (has_head_) {
      make_line(c.parent, name_, Font::TITLE, theme::INK, 0);
      make_line(c.parent, sub_, Font::BODY, theme::MUTED, title_h);
      // At their right the sign that a tap on these lines sorts the stations.
      const int icon_h = ui::line_height(Font::ICON_SMALL), icon_w = icon_h + ui::px(4);
      lv_obj_set_width(name_, width_ - icon_w - gap);
      lv_obj_set_width(sub_, width_ - icon_w - gap);
      sort_ = ui::label(c.parent, Font::ICON_SMALL, theme::MUTED);
      lv_obj_set_size(sort_, icon_w, icon_h);
      lv_obj_set_pos(sort_, width_ - icon_w, std::max(0, (head_h - icon_h) / 2));
      lv_obj_set_style_text_align(sort_, LV_TEXT_ALIGN_RIGHT, 0);
      ui::set_text(sort_, ui::icon(ICON_SWAP));
      head_h_ = head_h;
    }
    for (int i = 0; i < shown_; ++i) {
      const int row = i / columns, column = i % columns;
      make_station_key(c.parent, keys_[i], column * (key_w + gap), top + row * (key_h + gap), key_w, key_h);
      ui::takes_taps(keys_[i].back);  // the key lights under the finger by itself, the tile around it does not
    }
    if (has_controls_) {
      for (int i = 0; i < CONTROLS; ++i) {
        make_control_key(c.parent, controls_[i], 0, height_ - controls_h, width_ / CONTROLS, controls_h,
                         i == C_PAGE ? Font::BODY_LARGE : Font::ICON_SMALL);
        ui::takes_taps(controls_[i].back);
      }
      ui::set_text(controls_[C_POWER].text, ui::icon(ICON_POWER));
      ui::set_text(controls_[C_DOWN].text, ui::icon(ICON_DOWN));
      ui::set_text(controls_[C_UP].text, ui::icon(ICON_UP));
    }

    // The word that stands in for everything until there is something to press: made last, so it is drawn on top.
    note_ = ui::text(c.parent, Font::BODY_LARGE, theme::MUTED);
    lv_obj_set_width(note_, width_);
    lv_obj_set_style_text_align(note_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(note_, LV_ALIGN_CENTER, 0, 0);
    paint();
  }

  void on_state(JsonObjectConst data) override {
    copy(state_, sizeof(state_), data["state"] | "");
    JsonObjectConst attributes = data["attributes"];
    content_ = attributes["media_content_id"] | "";
    title_ = attributes["media_title"] | "";
    volume_ = attributes["volume_level"].is<float>() ? attributes["volume_level"].as<float>() : NAN;
    // Some players name fewer features while they are off, so what one could do once stays: the row does not jump.
    if (attributes["supported_features"].is<uint32_t>()) {
      now_features_ = attributes["supported_features"].as<uint32_t>();
      features_ |= now_features_;
      know_features_ = true;
    }

    if (order_ != plugin_->order_version()) arrange();
    settle();
    // The page that has the station which plays, once: after that the finger decides.
    if (!paged_ && !all_ && current() >= 0) page_ = current() / PER_PAGE;
    if (real_on()) paged_ = true;
    paint();
  }

  void on_theme() override {
    // These keep the colour they were made with, so they get the new look's here.
    if (name_) ui::set_color(name_, theme::INK);
    if (sub_) ui::set_color(sub_, theme::MUTED);
    if (note_) ui::set_color(note_, theme::MUTED);
    if (sort_) ui::set_color(sort_, theme::MUTED);
    paint();
  }

  // Once a second: a station that did not start stops showing as starting, and a colour changed in the settings shows.
  void on_tick(uint32_t epoch) override {
    ++seconds_;
    bool changed = false;
    if (pending_ >= 0 && seconds_ >= pending_until_) {
      // The player goes on with what it played before: the station was not taken.
      if (active() && content_at_tap_ && hash_of(bare(content_.c_str())) == content_at_tap_) memory() = before_;
      pending_ = -1;
      changed = true;
    }
    if (order_ != plugin_->order_version()) arrange(), changed = true;
    if (changed) paint();
  }

  // Taps on the volume keys count however fast they come.
  bool tap_repeats() override {
    const tessera::Point p = tessera::tap_point();
    return has_controls_ && std::isfinite(volume_) && (hit(C_DOWN, p) || hit(C_UP, p));
  }

  void on_tap() override {
    if (!entity_[0] || !count_) return;
    if (mini_) return play_or_pause();
    const tessera::Point p = tessera::tap_point();
    if (has_head_ && p.y >= 0 && p.y < head_h_) {
      fill_sheet();
      tessera::open_card(plugin_->plugin_id(), "sort", entity_, tile_, plugin_->text("sort"));
      return;
    }
    for (int i = 0; i < shown_; ++i)
      if (inside(keys_[i], p)) return play(page_ * per_page_ + i);
    if (hit(C_POWER, p)) {
      pending_ = -1;
      tessera::wish(entity_, Wish::ON_OFF, real_on() ? "off" : "on");
    } else if (hit(C_DOWN, p)) louder(-VOLUME_STEP);
    else if (hit(C_UP, p)) louder(VOLUME_STEP);
    else if (hit(C_PLAY, p)) play_or_pause();
    else if (hit(C_PAGE, p)) {
      page_ = 1 - page_;
      paged_ = true;
      paint();
    }
  }

 private:
  struct Station {
    tessera::Text name, url;
  };
  // The station at a place of the tile, 0 to 11.
  const Station &station(int place) const { return slots_[at_[place]]; }

  // The stations in the order kept on this screen.
  void arrange() {
    order_ = plugin_->order_version();
    if (pending_ >= 0) pending_ = -1;
    plugin_->order(hash_of(entity_), at_);
    second_ = false;
    for (int i = PER_PAGE; i < STATIONS; ++i) second_ |= !station(i).url.empty();
    if (!second_) page_ = 0;
  }

  void fill_sheet() {
    plugin_->sheet.player = hash_of(entity_);
    plugin_->sheet.tab_hue = tab_hue_;
    plugin_->sheet.lit_hue = lit_hue_;
    for (int i = 0; i < STATIONS; ++i) plugin_->sheet.names[i] = slots_[i].url.empty() ? "" : slots_[i].name.c_str();
  }

  bool hit(int control, const tessera::Point &p) const { return has_controls_ && (row_ >> control & 1) && inside(controls_[control], p); }

  // A line over the whole width that rolls when its text is longer.
  void make_line(lv_obj_t *parent, lv_obj_t *&line, Font font, theme::Role role, int y) {
    line = ui::label(parent, font, role);
    lv_obj_set_size(line, width_, ui::line_height(font));
    lv_obj_set_pos(line, 0, y);
    ui::marquee(line);
  }

  bool is(const char *state) const { return strcmp(state_, state) == 0; }
  bool gone() const { return is("unavailable") || is("unknown"); }
  bool real_on() const { return state_[0] && !gone() && !is("off") && !is("standby"); }
  bool playing() const { return is("playing") || is("buffering"); }
  bool active() const { return playing() || is("paused"); }
  bool can(uint32_t feature) const { return !know_features_ || (features_ & feature); }
  bool can_pause() const { return can(F_PAUSE) && can(F_PLAY); }

  Played &memory() { return plugin_->played(hash_of(entity_)); }

  // The station with the address the player reports.
  int reported() const {
    if (content_.empty()) return -1;
    for (int i = 0; i < STATIONS; ++i)
      if (!station(i).url.empty() && strcmp(bare(station(i).url.c_str()), bare(content_.c_str())) == 0) return i;
    return -1;
  }
  // The station last started from this screen.
  int last() {
    const uint32_t want = memory().station;
    if (!want) return -1;
    for (int i = 0; i < STATIONS; ++i)
      if (hash_of(station(i).url.c_str()) == want) return i;
    return -1;
  }
  // The station the tile shows: the one just tapped, else the one the player reports. Many players report another
  // address than the one they were given, or none: then the last one tapped, until the player reports something new.
  int current() {
    if (pending_ >= 0) return pending_;
    if (!active()) return -1;
    const int r = reported();
    return r >= 0 ? r : waiting(hash_of(bare(content_.c_str()))) ? -1 : last();
  }

  // The player still plays what it played before the last station was started, as far as this address says.
  bool waiting(uint32_t now) {
    const Played &m = memory();
    return !m.reported && m.before && m.before == now;
  }

  // The player's word after a tap, and what it plays later without one.
  void settle() {
    const uint32_t now = hash_of(bare(content_.c_str()));
    if (pending_ >= 0) {
      if (!playing()) return;
      if (reported() != pending_ && was_playing_ && now == content_at_tap_) return;  // still the one before
      pending_ = -1;
      memory().reported = now;
      return;
    }
    if (!active() || !now) return;
    Played &m = memory();
    if (!m.station || waiting(now)) return;
    if (!m.reported) m.reported = now;
    else if (m.reported != now) {  // something else was started, elsewhere: one of the stations, or none
      const int r = reported();
      m.station = r >= 0 ? hash_of(station(r).url.c_str()) : 0;
      m.reported = r >= 0 ? now : 0;
    }
  }

  void play(int index) {
    if (station(index).url.empty()) return;
    JsonDocument d;
    d["media_content_id"] = station(index).url.c_str();
    d["media_content_type"] = "music";
    if (!tessera::action("media_player.play_media", entity_, d.as<JsonVariantConst>())) return;
    const bool same = active() && current() == index;  // started anew: the player goes on reporting the same address
    Played &m = memory();
    before_ = m;
    was_playing_ = playing() && !same;
    content_at_tap_ = hash_of(bare(content_.c_str()));
    m.station = hash_of(station(index).url.c_str());
    m.before = was_playing_ ? content_at_tap_ : 0;
    if (!same) m.reported = 0;
    pending_ = index;
    pending_until_ = seconds_ + PENDING_SECONDS;
    paint();
  }

  // Pause, or stop where the player cannot pause. Then again: a station starts anew, as a stream that stood still for a
  // while often does not go on; anything else goes on where it was. With nothing to go on with, the first station.
  void play_or_pause() {
    if (playing() || pending_ >= 0) {
      pending_ = -1;
      if (can_pause() && playing()) tessera::wish(entity_, Wish::PLAYING, "0");
      else tessera::action("media_player.media_stop", entity_);
      paint();
      return;
    }
    const int again = active() ? current() : last();
    if (again >= 0) return play(again);
    if (is("paused") && can_pause()) {
      tessera::wish(entity_, Wish::PLAYING, "1");
      return;
    }
    for (int i = 0; i < STATIONS; ++i)
      if (!station(i).url.empty()) return play(i);
  }

  void louder(int step) {
    if (can(F_VOLUME_SET) && std::isfinite(volume_)) {
      const int to = std::clamp(static_cast<int>(std::lround(volume_ * 100.0f)) + step, 0, 100);
      tessera::wish(entity_, Wish::VOLUME, std::to_string(to));
    } else {
      tessera::action(step > 0 ? "media_player.volume_up" : "media_player.volume_down", entity_);
    }
  }

  // The row at the bottom has the keys this player can do, side by side over the whole width.
  void lay_row(uint32_t row) {
    if (row == row_) return;
    row_ = row;
    int n = 0, at = 0;
    for (int i = 0; i < CONTROLS; ++i) n += row >> i & 1;
    for (int i = 0; i < CONTROLS; ++i) {
      Key &k = controls_[i];
      show(k.back, row >> i & 1);
      if (!(row >> i & 1)) continue;
      k.w = (width_ - (n - 1) * gap_) / n;
      k.x = at++ * (k.w + gap_);
      lv_obj_set_width(k.back, k.w);
      lv_obj_set_x(k.back, k.x);
      lv_obj_set_width(k.text, std::max(1, k.w - 2 * ui::px(4)));
    }
  }

  void paint_words(int now) {
    const char *title = plugin_->text("ready");
    std::string what;
    if (now >= 0) title = station(now).name.c_str();
    else if (gone()) title = plugin_->text("offline");
    else if (!real_on()) title = plugin_->text("off");
    else if (active() && !title_.empty()) title = title_.c_str();

    if (pending_ >= 0) what = plugin_->text("starting");
    else if (know_features_ && real_on() && !(now_features_ & F_PLAY_MEDIA)) what = plugin_->text("no_streams");
    else if (is("paused")) what = plugin_->text("paused");
    else if (playing() && now >= 0 && strcmp(title_.c_str(), title) != 0) what = title_.c_str();
    if (real_on() && std::isfinite(volume_)) {
      if (!what.empty()) what += "  ·  ";
      what += std::to_string(std::lround(volume_ * 100.0f)) + " %";
    }
    ui::set_text(name_, title);
    if (sub_) ui::set_text(sub_, what);
  }

  void paint() {
    const bool ready = entity_[0] && count_;
    const char *missing = !entity_[0] ? plugin_->text("no_player") : plugin_->text("no_stations");
    const int now = current();

    if (mini_) {
      if (ready) paint_words(now);
      else {
        ui::set_text(name_, missing);
        if (sub_) ui::set_text(sub_, "");
      }
      if (icon_) {
        const bool on = playing() || pending_ >= 0;
        ui::set_text(icon_, ui::icon(!ready ? ICON_RADIO : !on ? ICON_PLAY : can_pause() ? ICON_PAUSE : ICON_STOP));
        if (on) lv_obj_set_style_text_color(icon_, hue_color(lit_hue_), 0);
        else ui::set_color(icon_, theme::INK);
      }
      return;
    }

    ui::set_text(note_, ready ? "" : missing);
    show(name_, ready);
    show(sub_, ready);
    show(sort_, ready);
    if (ready && name_) paint_words(now);

    for (int i = 0; i < shown_; ++i) {
      const int index = page_ * per_page_ + i;
      Key &k = keys_[i];
      show(k.back, ready);
      if (!ready) continue;
      ui::set_text(k.num, std::to_string(index + 1));
      const bool set = !station(index).url.empty();
      // A name without an address stays pale: there is nothing to play yet.
      const char *name = station(index).name.empty() ? plugin_->text("empty") : station(index).name.c_str();
      ui::set_text(k.text, name);
      place_text(k, name);
      paint_key(k, index == now, !set, tab_hue_at(tab_hue_, index), lit_hue_);
    }

    if (!has_controls_) return;
    uint32_t row = 0;
    if (ready) {
      if (can(F_TURN_ON | F_TURN_OFF)) row |= 1u << C_POWER;
      if (can(F_VOLUME_SET | F_VOLUME_STEP)) row |= 1u << C_DOWN | 1u << C_UP;
      row |= 1u << C_PLAY;
      if (second_ && !all_) row |= 1u << C_PAGE;
    }
    lay_row(row);
    for (int i = 0; i < CONTROLS; ++i) paint_key(controls_[i], i == C_POWER && real_on(), false, H_ACCENT, lit_hue_);
    const bool on = playing() || pending_ >= 0;
    ui::set_text(controls_[C_PLAY].text, ui::icon(!on ? ICON_PLAY : can_pause() ? ICON_PAUSE : ICON_STOP));
    ui::set_text(controls_[C_PAGE].text, page_ == 0 ? "7-12" : "1-6");
  }


  StreamPresets *plugin_;
  int width_ = 0, height_ = 0, gap_ = 0, shown_ = 0, count_ = 0, page_ = 0, per_page_ = PER_PAGE;
  bool all_ = false, second_ = false, mini_ = false, has_head_ = false, has_controls_ = false, paged_ = false;
  int tab_hue_ = H_ACCENT, lit_hue_ = H_ACCENT;
  uint32_t row_ = UINT32_MAX;  // the controls shown, a bit each
  // The station tapped that the player has not started yet, and how things stood at the tap.
  int pending_ = -1;
  uint32_t seconds_ = 0, pending_until_ = 0, content_at_tap_ = 0;
  bool was_playing_ = false;
  Played before_;
  uint32_t features_ = 0, now_features_ = 0;
  bool know_features_ = false;
  float volume_ = NAN;
  char entity_[128] = "";
  char state_[24] = "";
  tessera::Text content_, title_;
  Station slots_[STATIONS];  // as the editor has them
  uint8_t at_[STATIONS] = {};
  uint32_t order_ = 0;
  int tile_ = -1, head_h_ = 0;
  Key keys_[STATIONS], controls_[CONTROLS];
  lv_obj_t *name_{}, *sub_{}, *note_{}, *icon_{}, *sort_{};
};

// The card that sorts: all twelve places. A tap picks a station up, a tap on another place puts it there; what stood
// there goes to the place that became free. Every other station keeps its number.
class SortCard : public tessera::Card {
 public:
  explicit SortCard(StreamPresets *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    const int gap = ui::px(ui::large() ? 10 : 6);
    const int hint_h = ui::line_height(Font::BODY);
    hint_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_size(hint_, c.width, hint_h);
    lv_obj_set_pos(hint_, 0, 0);

    const int columns = c.width >= ui::px(800) ? 4 : c.width >= ui::px(520) ? 3 : 2;
    const int rows = STATIONS / columns;
    const int y = hint_h + gap;
    const int w = (c.width - (columns - 1) * gap) / columns, h = (c.height - y - (rows - 1) * gap) / rows;
    for (int i = 0; i < STATIONS; ++i)
      make_station_key(c.parent, keys_[i], i % columns * (w + gap), y + i / columns * (h + gap), w, h);
    paint();
  }

  void on_theme() override {
    ui::set_color(hint_, theme::MUTED);
    paint();
  }

  // The key in the top bar: back to the order of the editor.
  void on_bar_key(int) override {
    picked_ = -1;
    plugin_->reset_order(plugin_->sheet.player);
    paint();
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    const uint32_t player = plugin_->sheet.player;
    if (!player) return;
    for (int i = 0; i < STATIONS; ++i) {
      if (!inside(keys_[i], p)) continue;
      if (picked_ == i) picked_ = -1;                      // the same again: put it back
      else if (picked_ >= 0) plugin_->swap(player, picked_, i), picked_ = -1;
      else if (!name_at(i).empty()) picked_ = i;
      return paint();
    }
  }

 private:
  const tessera::Text &name_at(int place) const { return plugin_->sheet.names[at_[place]]; }

  void paint() {
    plugin_->order(plugin_->sheet.player, at_);
    ui::set_text(hint_, plugin_->text(picked_ < 0 ? "sort_pick" : "sort_place"));
    tessera::set_bar_key(0, plugin_->reordered(plugin_->sheet.player) ? ICON_RESET : 0);
    for (int i = 0; i < STATIONS; ++i) {
      const bool set = !name_at(i).empty();
      const char *name = set ? name_at(i).c_str() : plugin_->text("empty");
      ui::set_text(keys_[i].num, std::to_string(i + 1));
      ui::set_text(keys_[i].text, name);
      place_text(keys_[i], name);
      paint_key(keys_[i], i == picked_, !set, tab_hue_at(plugin_->sheet.tab_hue, i), plugin_->sheet.lit_hue);
      // The keys lie on the page itself here, so they take the colour of the tiles on it.
      if (i != picked_) lv_obj_set_style_bg_color(keys_[i].back, ui::color(theme::CARD), 0);
    }
  }

  StreamPresets *plugin_;
  int picked_ = -1;
  uint8_t at_[STATIONS] = {};
  Key keys_[STATIONS];
  lv_obj_t *hint_{};
};

Played &StreamPresets::played(uint32_t player) {
  for (auto &p : played_)
    if (p.player == player) return p;
  Played &p = played_[next_];
  next_ = (next_ + 1) % 8;
  p = Played{};
  p.player = player;
  return p;
}

Order *StreamPresets::find(uint32_t player) {
  for (auto &o : orders_.of)
    if (player && o.player == player) return &o;
  return nullptr;
}

static void straight(uint8_t (&at)[STATIONS]) {
  for (int i = 0; i < STATIONS; ++i) at[i] = i;
}

void StreamPresets::order(uint32_t player, uint8_t (&at)[STATIONS]) const {
  const Order *o = const_cast<StreamPresets *>(this)->find(player);
  if (o) memcpy(at, o->at, sizeof(at));
  else straight(at);
}

bool StreamPresets::reordered(uint32_t player) const { return const_cast<StreamPresets *>(this)->find(player) != nullptr; }

void StreamPresets::swap(uint32_t player, int a, int b) {
  Order *o = find(player);
  if (!o) {
    o = &orders_.of[7];  // with eight players sorted the last one makes room
    for (auto &free : orders_.of)
      if (!free.player) {
        o = &free;
        break;
      }
    o->player = player;
    straight(o->at);
  }
  std::swap(o->at[a], o->at[b]);
  bool same = true;
  for (int i = 0; i < STATIONS; ++i) same &= o->at[i] == i;
  if (same) *o = Order{};  // back in the editor's order: nothing to keep
  keep();
}

void StreamPresets::reset_order(uint32_t player) {
  if (Order *o = find(player)) *o = Order{};
  keep();
}

// Only when a finger changed the order, so the flash is written rarely.
void StreamPresets::keep() {
  ++order_version_;
  kept_.save(&orders_);
  global_preferences->sync();
}

void StreamPresets::setup() {
  kept_ = global_preferences->make_preference<Orders>(fnv1_hash("stream_presets_order_1"), true);
  if (!kept_.load(&orders_)) orders_ = Orders{};
  for (auto &o : orders_.of) {  // an order names every station once, or it is none
    uint32_t seen = 0;
    for (const uint8_t slot : o.at) seen |= slot < STATIONS ? 1u << slot : 0;
    if (seen != (1u << STATIONS) - 1) o = Order{};
  }
  add_card("sort", [this]() { return new SortCard(this); }, true);
  add_tile("stations", [this]() { return new StationsTile(this); });
}

}  // namespace esphome::stream_presets
