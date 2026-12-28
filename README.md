# DINO

Six band dynamic EQ for Logic Pro (AU), also VST3 and Standalone. By Elijah Tenta.

## Build on the Mac
Run `./build-mac.sh`. It builds the AU, puts it in `~/Library/Audio/Plug-Ins/Components`, and runs Apple's `auval` check. Up to version 0.1.0 the plugin was called Dino EQ1; the script takes that copy out, and songs saved with it open with DINO.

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

Fonts: Oswald and Josefin Sans, under the SIL Open Font License (see `Assets`).
