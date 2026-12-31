#pragma once
#include <cstdint>
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/select/select.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::stream_presets {

// What a screen remembers of a player while its tile is off the glass (a tile lives only while its page shows): the
// station last started on it, the address the player reported for it, and the one it played before, which says that the
// station has not started yet. Addresses are kept as hashes.
struct Played {
  uint32_t player = 0, station = 0, reported = 0, before = 0;
};

static constexpr int STATIONS = 12;

// The order a person gave the stations on this screen: for each place of the tile, which station of the editor stands
// there (0-11). One order for each player, for up to eight of them, kept in the screen's flash.
struct Order {
  uint32_t player;
  uint8_t at[STATIONS];
};
struct Orders {
  Order of[8];
};

// The plugin: the tile "stations", twelve stations with an address of your own on any media player.
class StreamPresets : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_number_color(select::Select *s) { number_color_ = s; }
  void set_playing_color(select::Select *s) { playing_color_ = s; }
  // The place of the chosen colour in its list in plugin.yaml, which has the order of the enum Hue in the .cpp.
  int number_hue() const { return chosen(number_color_); }
  int playing_hue() const { return chosen(playing_color_); }

  Played &played(uint32_t player);

  // The order of a player's stations into `at`: the editor's own while nobody changed it.
  void order(uint32_t player, uint8_t (&at)[STATIONS]) const;
  void swap(uint32_t player, int a, int b);
  void reset_order(uint32_t player);
  bool reordered(uint32_t player) const;
  uint32_t order_version() const { return order_version_; }  // another number after every change

  // What the card that sorts shows: the stations of the tile it was opened from, in the editor's order. An empty name
  // is a station that is not filled in.
  struct Sheet {
    uint32_t player = 0;
    tessera::Text names[STATIONS];
  } sheet;

 protected:
  static int chosen(select::Select *s) {
    if (!s) return 0;
    const auto index = s->active_index();
    return index.has_value() ? static_cast<int>(*index) : 0;
  }
  select::Select *number_color_{}, *playing_color_{};
  Order *find(uint32_t player);
  void keep();
  Played played_[8];
  Orders orders_{};
  ESPPreferenceObject kept_;
  uint32_t order_version_ = 1;
  int next_ = 0;
};

}  // namespace esphome::stream_presets
