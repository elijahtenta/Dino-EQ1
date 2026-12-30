# DINO

Six band dynamic EQ for Logic Pro (AU), also VST3 and Standalone. By Elijah Tenta.

## Build on the Mac
Run `./build-mac.sh`. It builds the AU, puts it in `~/Library/Audio/Plug-Ins/Components`, and runs Apple's `auval` check. Up to version 0.1.0 the plugin was called Dino EQ1; the script takes that copy out, and songs saved with it open with DINO. It runs on Apple silicon and Intel Macs with macOS 12 or later.

## Changes in 0.4.2

- The maker's name in Logic and other apps is Lighthouse Soundz. In the plugin menu, look under Audio Units > Lighthouse Soundz.
- The sound, window, controls and settings are the same, songs open as they were, and saved presets stay in the same folder.

## Changes in 0.4.1

- The maker's name in Logic and other apps is Feedem Music Inc. In the plugin menu, look under Audio Units > Feedem Music Inc.
- The sound, window, controls and settings are the same, songs open as they were, and saved presets stay in the same folder.

## Changes in 0.4.0
- A new, realistic window: a thick sheet of cream frosted glass over walnut, with glass keys, smoked glass frames and real light and shadow. The layout, controls and labels are where they were.
- The sound, settings and presets are the same, and songs saved with older versions open as they were.

## Controls
- **Freq, Gain, Width:** a normal EQ band. A higher Width number is narrower.
- **Threshold:** how loud that band's sound must get before the band moves.
- **Range:** how far it moves. Minus turns loud moments down, plus pushes them up. At 0 the band is a plain EQ.
- **Attack, Release:** how fast it moves and comes back.
- **Bell / Shelf:** bands 1 to 3 shelve the lows, 4 to 6 the highs.
- **Solo:** hear only what that band is listening to.

On the screen, drag a dot for frequency and gain, drag its bar (or Option-drag the dot) for range, scroll for width, and double-click for 0 dB. Click a number under a knob to type a value.

## Changing the name
Set `EQ_NAME` in `CMakeLists.txt`. Leave the plugin codes and bundle ID alone, or saved songs lose the plugin.

## Tests
`cmake -S . -B build -DDINOEQ_TESTS=ON`, then build and run `EngineTests` and `PluginTests <folder for pictures> [path to the .vst3]`.

Fonts: Oswald, and Josefin Sans in the pictures, both under the SIL Open Font License (see `Assets`).

The pictures of the window are original 3D renders made for DINO, at twice the size of the window. `background.jpg` is everything that stands still, `keys-lit.jpg` and `top-keys-lit.jpg` hold the lit keys, and `ribs.jpg` holds the knobs with their ribbed edges in eight positions.
