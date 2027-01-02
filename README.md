# Stream presets

Twelve radio stations of your own as keys on a Tessera screen, on any media player of Home Assistant that plays
addresses. You type in the name and the address of each station; a tap plays it, and the one that plays is lit.

![Stream presets on three screens](store.png)

*Made with Tessera's plugin bench: the real firmware draws the tile, with example data. It is not a photo.*

## Set up

1. Add the plugin to a screen in Tessera. The screen builds once.
2. In Layout, place the **Stream presets** tile from the library's Plugins group, once for each player.
3. In the inspector, choose the tile's entity: the media player.
4. Under **Stations 1-6** and **Stations 7-12**, enter the name and the address of each station
   in one field. Leave the rest empty.

## A station

Name and address stand in one field of 64 characters. The sign between them stands for the start of the address:

| You type | It plays |
|---|---|
| `Radio Brocken#stream.example.com/live.mp3` | `https://stream.example.com/live.mp3` |
| `Radio Brocken%stream.example.com/live.mp3` | `http://stream.example.com/live.mp3` |

A whole address after the name works too, as in `Radio Brocken https://stream.example.com/live.mp3`, but takes more of the
64 characters. A name with a sign of its own, such as `100% Jazz`, is fine. A station whose address is missing shows pale.

Use the address of the stream itself, not of the station's website.

## What is on the tile

- Over the keys: the station that plays, what it plays and the volume.
- The station keys, with their number in a tab in the corner. The key of the station that plays is lit.
- Under them: power, quieter, play or pause, louder, and a key that switches between stations 1-6 and 7-12. Only the keys
  the player can do are there: a player without power has no power key, one that cannot pause gets a stop key.
- The key for 7-12 is there only when a station is entered under 7-12.
- On a wide, high tile (a 10-inch screen) all twelve stations show at once.
- A smaller tile drops the two lines on top first, then the row at the bottom. The smallest shows the station that
  plays, and a tap on it plays or stops.

## Sort the stations

Tap the lines on top of the tile, where the double arrow is. All twelve places show: tap a station, then its new place.
The two change places, every other station keeps its number. The key in the top bar goes back to the order of the editor.

The screen keeps the order, for each player, so two screens can have an order of their own. In the editor the stations
stay where you entered them. A tile too small for the lines on top follows the order, but cannot open this.

## Colours

The number tabs and the key that plays each have a colour, for every tile on its own, in the tile's settings in the
inspector. The number tabs can also each have a colour of their own.

## Good to know

- **WiiM:** Home Assistant's WiiM integration has no power on and off, so the tile has no power key there.
- **Bose SoundTouch:** Home Assistant's own SoundTouch integration plays `http://` addresses only, so put `%` before them.
- Play after a pause starts the station anew, as a stream that stood still for a while often does not go on.
- Many players do not report the address they were given. Then the key last tapped on this screen stays lit until the
  player reports something else.
- A station that has not started after 15 seconds no longer shows as starting.
- Two tiles of the same player on one screen share one order.
- It needs a Tessera with plugin API 0.40 or newer.

## Credits

Written by [andyrichter](https://github.com/andyrichter) together with Claude, an AI assistant by Anthropic, which wrote
most of the code. The plugin says so in its manifest (`attributes: [ai-developed]`). The look and the paging come from
the [ST Reborn presets](https://github.com/andyrichter/tessera-str-presets) plugin.

## A hobby project

Made in spare time and shared free as open source under the MIT License, without warranty or promised support.
