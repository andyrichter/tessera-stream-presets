#pragma once
#include <cstdint>
#include "esphome/core/component.h"
#include "esphome/components/select/select.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::stream_presets {

// What a screen remembers of a player while its tile is off the glass (a tile lives only while its page shows): the
// station last started on it, the address the player reported for it, and the one it played before, which says that the
// station has not started yet. Addresses are kept as hashes.
struct Played {
  uint32_t player = 0, station = 0, reported = 0, before = 0;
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

 protected:
  static int chosen(select::Select *s) {
    if (!s) return 0;
    const auto index = s->active_index();
    return index.has_value() ? static_cast<int>(*index) : 0;
  }
  select::Select *number_color_{}, *playing_color_{};
  Played played_[8];
  int next_ = 0;
};

}  // namespace esphome::stream_presets
