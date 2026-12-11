# Dek8

An 8-voice MPE synthesizer for the **TrimUI Brick Pro** (it also runs on a desktop for
development). Its oscillators follow Ian Fritz's **Double Deka** ultrasonic divide-down VCO, in the
Synthetic Sound Labs build. A fast core is divided down, and a counter steps through a row of
sliders, so the waveform is a staircase you draw with the sliders. Each voice has two slider banks
(A and B), each with its own octave selector, both locked to the shared core.

## What's in it

| Section | Details |
|---|---|
| **Oscillator** (per voice) | Banks A and B, **2–32 sliders each** (the hardware has 10). Each bank has its own octave selector (−3…+3) and smoothing. MIX A/B can be modulated, and so can every slider position (`A SLIDER n`, `B SLIDER n`). There are whole-bank TILT / ROTATE / DEPTH / OFFSET / STEPS destinations too. Bank B adds detune, phase and B→core FM. Steps are band-limited with polyBLEP. A marker beside each slider shows its live, modulated position. |
| **Noise** | Level and colour. The amount can be modulated, and noise is also a mod source. |
| **Oscillators as mod sources** | `OSC A`, `OSC B` and `NOISE` run at audio rate. Routed to pitch, mix, noise, cutoff or amp they modulate every sample (FM, AM, filter FM). Routed to OSC A → PITCH they act as self-FM. |
| **Filters** | One per voice, chosen per patch, 2× oversampled. The models are approximations of each filter's character:<br>**MOTM 440**: OTA cascade with 2/3/4-pole slope (continuous POLES control).<br>**MOTM 480**: state-variable filter, LP or HP.<br>**Megaohm Delta**: current-limited, LP or BP.<br>**Synthesizers.com Q150**: transistor ladder, LP.<br>Every filter has cutoff, resonance, drive, key tracking, an ENV 2 amount and velocity. |
| **Envelopes** | ENV 1 (amp), ENV 2 (filter/mod) and ENV 3 (mod), all ADSR. |
| **LFOs** | 8 per voice. Shapes: triangle, sine, ramp, saw, pulse (with PWM) and random. SHAPE morphs continuously and can be modulated. OUTPUT is SMOOTH or STEPPED. RATE runs from **0.01 Hz to 2 kHz** (audio range) and can be modulated, as can PW. Modes: RETRIG, FREE, GLOBAL. |
| **Sample & hold** | Input: any LFO, either oscillator bank, noise, or an envelope. Clock options: an internal rate (modulatable), key-on, MIDI clock with a division, or an LFO wrap. Has slew. The output is a mod source. |
| **Mod matrix** | 16 slots of source → destination with depth. Sources include the 8 LFOs, 3 envelopes, S&H, OSC A/B and noise. There are also velocity, key, **MPE pressure, slide (CC74) and per-note bend**, mod wheel, the sticks, per-note random, voice number and unison position. Slots running at audio rate are marked. |
| **Voices** | 8 voices: poly, mono or legato. **Unison** from 1 to 8 voices per note (poly count = 8 ÷ unison), with DETUNE and stereo SPREAD. **Per-voice pan** (PAN 1–8, limited to 70 % L/R), switchable with VOICE PAN. Also glide, drift and bend range. |
| **MPE** | Built for the Expressive E Osmose. Channel 1 is the master and channels 2–16 are per-note. Each note gets its own pitch bend (MPE BEND range, default 48 semitones), pressure and slide. Polyphonic aftertouch is accepted as well. Switch between MPE and single-channel mode on the PRESETS page. |
| **Crossfader** | Patches A and B are loaded at once. A DJ-style crossfader blends every voice parameter, slider and matrix routing between them. Different filter types are crossfaded as audio. It is smoothed and high-resolution: 14-bit over MIDI CC16/CC48. **The crossfade happens before the effects.** Effects settings come from whichever patch EFFECTS FROM selects, so they never change during a fade. |
| **FX** (stereo, reorderable) | **Tube preamp**: amount, character, tone, output.<br>**FL9-style flanger**: stereo, with **STARVE**, the dying-battery control: headroom loss, wobble, sputter and gating.<br>**Juno-style chorus**: I, II and I+II, with BBD hiss.<br>**Delay** (after Valhalla Delay): tape, BBD and digital modes.<br>**Reverb** (after Valhalla VintageVerb).<br>Each effect has a bypass. The FX CHAIN page sets the order: change a slot and the effects swap places; Y toggles bypass. |
| **Presets** | 20 factory presets and 20 user slots, stored as `presets/userNN.dek8`. |
| **Skins** | **SSL BLACK**: a photoreal black panel with green-LED slider caps, an amber LED on each octave selector and skirted knobs. **NEO-TOKYO**: neon magenta/cyan, a skyline, a perspective grid and scanlines. |

Synthetic Sound Labs, Ian Fritz / Double Deka, MOTM, Megaohm, Synthesizers.com, Ibanez,
Roland and Valhalla are named only to describe what these designs are modelled after. This
project isn't affiliated with or endorsed by any of them.

## Controls (Brick Pro)

**Edit mode** (default)

| Control | Action |
|---|---|
| D-pad | Move between controls |
| A | Grab or release the focused control (or press a button / load a preset into A) |
| While grabbed | Up/down = coarse, left/right = fine. On a slider, left/right moves to the next slider and keeps the grab, so you can "draw" across a bank. |
| Right stick | Sweep the focused control |
| B | Release the grab |
| X | Play a test note while held (on the preset list, X loads the preset into B) |
| Y | Reset to default. Context actions: on a matrix slot, clear it; on a chain slot, toggle bypass; on a user preset, save there (press twice) |
| L1 / R1 | Previous / next page |
| L2 / R2 | Previous / next preset into the patch being edited |
| START | Switch which patch you're editing (A or B) |
| SELECT | Switch to Keys mode |
| SELECT + START | Panic (all notes off) |
| Left stick | X = crossfader offset, Y = "mod wheel" source |
| L3 | Latch the current crossfader position |
| MENU (twice) | Quit |

**Keys mode** (SELECT)

| Control | Action |
|---|---|
| D-pad ←↓→↑ and Y B A X | 8 scale degrees |
| L1 / R1 | Octave down / up |
| L2 | Latch (hold notes) |
| R2 | Chord mode (triads from the scale) |

Choose the scale and root on the PRESETS page.

## MIDI / Osmose

On Linux, any class-compliant USB-MIDI device on `/dev/snd/midiC*D*` is opened automatically.
On the Brick, first set **USB PORT** on the PRESETS page to **KEYBOARD**. That switches the USB-C
port to host mode and turns on its 5 V output to power the cable or keyboard. The Brick can't
charge in this mode. **COMPUTER** (the default) is the firmware's normal device mode, which the
Mac bridge needs. Dek8 switches the port back to COMPUTER when it quits. The status line on the
PRESETS page shows what was found.

Osmose setup:

1. Use a preset or MIDI mode on the Osmose that sends **MPE** with a pitch-bend range of
   **48 semitones**, or set Dek8's MPE BEND (VOICES page) to match the Osmose.
2. Set MIDI MODE to **MPE** on Dek8's PRESETS page.
3. Pressure, slide (CC74) and per-note bend each have their own mod sources. Pressure → cutoff and
   slide → bank A tilt are routed by default in a new patch.

Other MIDI messages:

- CC1 is the mod wheel; CC64 is sustain.
- CC16 (with CC48 as the low byte) moves the crossfader.
- MIDI clock syncs the S&H.

On Windows, the first WinMM input port is used for testing.

### Playing Dek8 from a Mac DAW over the USB-C cable

The Brick's kernel has no USB-MIDI gadget, so it can't show up as a MIDI device on a computer.
Instead, `tools/mac-bridge` creates a virtual MIDI port called **Dek8** on the Mac and sends its
MIDI to the Brick through ADB (which the stock firmware already runs over USB). Dek8 listens for
it on 127.0.0.1:7008, alongside any USB-MIDI device.

1. On the Mac, put the `mac-bridge` folder somewhere handy. Download Google's **SDK Platform-Tools
   for Mac**, unzip it, and put the `platform-tools` folder inside `mac-bridge`.
2. Connect the Brick to the Mac with the USB-C cable and open Dek8 on the Brick.
3. First time only: open Terminal, type `sh ` (with a space), drag `Start Dek8 Bridge.command`
   into the window and press Return. It builds the bridge (installing Apple's Command Line Tools
   if needed). After that, just double-click `Start Dek8 Bridge.command`.
4. When it says **CONNECTED**, choose **Dek8** as the MIDI output of a track in Reaper or Ableton.
   The PRESETS page on the Brick shows `MIDI IN: USB BRIDGE`.

Leave the bridge window open while playing. It reconnects by itself if the cable or Dek8 restarts.

**Desktop keys**: arrows = D-pad, X = A, Z = B, S = X, A = Y, Q/W = L1/R1, 1/2 = L2/R2,
Backspace = SELECT, Enter = START, Esc = MENU, L = L3. The mouse also works: click to focus, drag to
change a value, drag across sliders to draw a waveform, and use the wheel for fine steps.

## Building

### For the TrimUI Brick Pro (needs Docker, or use GitHub Actions)

```sh
docker build -t dek8-trimui platform/trimui
docker run --rm -v "$PWD":/src dek8-trimui sh platform/trimui/build.sh
```

Copy `dist/Dek8/` to `/mnt/SDCARD/Apps/Dek8/` on the SD card. Pushing the project to GitHub runs
`.github/workflows/trimui.yml`, which builds the same folder as a downloadable artifact, so you
don't need Docker locally. If you want a launcher icon, add a 128×128 `icon.png` to the app folder.

**Controller mapping**: if the buttons are wrong on the device, run `./dek8 --input-debug` over
SSH/ADB, or check `dek8.log`, to see the raw button numbers. Then copy `controller.ini.example` to
`controller.ini` and edit it (it uses SDL's mapping syntax). A `gamecontrollerdb.txt` placed in the
app folder is also loaded.

**CPU**: the engine was measured on a desktop PC. The Brick Pro's Cortex-A53 cores are much
slower. If the CPU readout in the header gets high:
- Use less unison.
- Use fewer audio-rate matrix routings.
- Use fewer LFOs per voice.

### Desktop (Windows / MSYS2)

```sh
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2
cmake -S . -B build -G Ninja && cmake --build build
```

`SDL2.dll` is copied next to `dek8.exe` automatically. On Linux and macOS, install SDL2 and CMake,
then run the same commands.

Useful flags:
- `--screenshot out.bmp --page N --skin S` renders one frame and exits.
- `cmake --build build --target render_test` builds the offline engine test, which renders every
  factory preset and reports CPU use.

## Files

- `src/dsp/deka_osc.h`: the divide-down stepped oscillator
- `src/dsp/filters.h`: the four filter models
- `src/dsp/modulators.h`: envelopes and LFOs
- `src/dsp/fx_*.h`: preamp, flanger, chorus, delay, reverb
- `src/synth.cpp`: voices, unison, MPE, mod matrix, S&H, crossfader and the FX chain
- `src/params.*`: the parameter table, mod sources and destinations, and patch morphing
- `src/presets.cpp`: factory presets and the user preset file format
- `src/midi.cpp`: USB-MIDI / MPE input
- `src/ui/`: font, procedural graphics, skins and pages
