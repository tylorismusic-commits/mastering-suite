# Mastering Suite

**Status: live alpha — 0.6.2.** This is a testing build, not a final release.
Please report crashes, host compatibility issues and anything that sounds or
meters wrong. Linux x86_64, CLAP and LV2.

A fixed-order stereo mastering chain with calibrated metering, built on
`hearth-dsp` and the Comp Suite/Patina visual language. Ships as CLAP and LV2
with a self-contained loudness analyser.

![Mastering Suite panel](docs/mastering-suite.png)

- **REAPER embedded UI** — optional TCP/MCP Master Channel strip showing the
  whole mastering chain in signal order with live values, a master-bus meter
  area and double-click to open the floating full editor.

## Chain

`Input → EQ → Bus Compressor → Patina Color → Density → Peak Limiter → Output stage`

- **EQ** — smooth low shelf, wide mid bell, high shelf, high-pass and a
  ±6 dB tilt. Broad, non-resonant shapes intended for mastering moves, with
  the combined curve drawn over the spectrum.
- **Bus Compressor** — stereo-linked feed-forward bus compressor with ratio,
  knee, side-chain high-pass, parallel mix and level-compensating auto gain.
- **Patina Color** — single-band extraction of Patina's colour engine: five
  models (Valve, Console, Bus, Tape, Transformer), drive, character, tone, mix,
  level and Off/Soft/Hard output clipping. Internal gain compensation keeps
  Drive level-neutral.
- **Density** — original harmonic-density stage built on the asymmetric ADAA
  shaper. Input, density and output, with no proprietary curve.
- **Peak Limiter** — input gain to drive into the ceiling, five-millisecond
  lookahead, true-peak safety and Off/2x/4x limiter oversampling. Latency is
  285 samples at 48 kHz and stays constant across oversampling modes and when
  the module is bypassed.
- **Output** — stereo width from 0 to 200%, a Stereo / M-S / Mid / Side
  monitor matrix, 16- or 24-bit TPDF dither with optional noise shaping, a
  latency-aligned delta audition, and streaming loudness targets of -9, -14,
  -16 or -23 LUFS with a live match offset.

![Mastering Suite output page](docs/mastering-output.png)

## REAPER embedded Master Channel strip

In REAPER, right-click Mastering Suite in the FX list (or its title bar) and
choose **Show embedded UI in MCP** to place a vertical Master Channel strip
inline in the mixer, or **Show embedded UI in TCP** for the track panel via
the CLAP `cockos.reaper_embedui` extension.  The strip requests a tall slot
and fills whatever height REAPER makes available.  At normal mixer-strip
width it uses a single-column list with knobs, labels and live values, plus
a right-hand scrollbar; wider embedded areas (140 px+) switch to the compact
3-column grid with labels below the knobs.  Headers carry the power button
and title (no BUS button, since Mastering Suite has no peer integration).

Sections are stacked in signal order: INPUT, EQ, COMP, COLOR, DENSITY,
LIMITER and OUTPUT.  Every control parameter is present: input gain; EQ on,
tilt, low/mid/high gain and frequency, mid Q and HPF; compressor on, auto
gain, threshold, ratio, attack, release, knee, side-chain HPF and mix; colour
on, five direct-choice models, drive, character, tone, mix, level and clip;
density on, input, density and output; limiter on, true peak, oversampling,
input, ceiling and release; output width, monitor matrix, dither bits, noise
shaping, cycling loudness target, delta and the output fader.  The two hidden
main-panel display selectors (`P_METER`, `P_MODULE`) are not shown in the
strip, and power is the header button.

The OUTPUT section carries a master-bus meter area: output L/R level bars
with peak-colour zones, compressor and limiter gain-reduction bars, and live
integrated LUFS and true-peak readouts from the shared meter atomics.  The
embedded strip shares the main panel's faceplate palette and `value_text.hpp`
formatting, and all labels/values are fitted against the bundled Jost font at
85/110/140/180/300 px widths.  Drag knobs/faders, wheel to scroll in list
mode (or over empty/scrollbar areas in grid mode) and to nudge knobs in grid
mode, click pills to toggle/cycle/select, and double-click anywhere to open
the full editor in a floating window.

## Typed values

Right-click any knob to open a value field. Type a value with its unit, such
as `-6 dB`, `120 Hz`, `50%`, `150%` for width, or `Soft`; Enter commits and
Escape cancels.
Double-click a knob to restore its value from the selected preset, or its
factory default when no preset is active.

## Metering

- Input and output sample peak, per channel
- Output true peak (dBTP) and true-peak max hold
- Sample-peak max hold, short-term max, PLR and PSR
- Integrated, short-term and momentary LUFS, plus LRA (EBU R128, vendored
  `libebur128` 1.2.6)
- Stereo correlation
- Compressor and limiter gain reduction
- 128-bin log FFT spectrum with the live EQ curve
- Meter reset button for the integrated/loudness and peak-hold history
- Reference spectrum overlay: **REF SET** stores the current spectrum and
  **CLR** clears it
- Streaming loudness target with a live match offset on the Loudness and
  Output pages, turning green within ±0.5 LU

The display switches between **Spectrum**, **Loudness**, **GR** and **Peaks**
with the tabs inside the bezel. The header shows integrated LUFS at all times.

## Build

Dependencies: CMake 3.16+, a C/C++17 compiler, Cairo, FreeType, X11 and the
LV2 headers. `lilv` is optional and only needed for the LV2 host test.
`hearth-dsp` is a submodule; `libebur128` is vendored.

```sh
git submodule update --init --recursive
cmake -S . -B build -DCLAP_DIR="$HOME/.clap" -DLV2_DIR="$HOME/.lv2"
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --install build
```

The install step writes `MasteringSuite.clap` with its resources into
`~/.clap`, and `mastering-suite.lv2` into `~/.lv2`.

## Release bundle

```sh
cmake --build build --target dist
```

This creates `build/dist/MasteringSuite-0.5.0-linux-x86_64.tar.gz` with:

- `MasteringSuite.clap` and `MasteringSuite.resources/`
- `mastering-suite.lv2/` (plugin, UI, TTL, presets, font)
- `LICENSE`, `THIRD_PARTY_NOTICES.md`, `README.md`

`dist-clap` and `dist-lv2` produce format-specific tarballs.

## Tests

- `mastering_dsp_test` — EQ unity/tilt, compressor auto gain, limiter ceiling,
  input drive and constant latency across oversampling, colour gain staging
  and clipping, density stability, EBU R128 calibration, peak holds/PLR/PSR,
  reset, no fade-in on fresh load, spectrum, latency.
- `mastering_embedded` — headless REAPER embedded Master Channel strip and
  CLAP extension test: list/grid layout bounds at multiple widths/heights,
  all key parameters present, Jost text-fit audit at 85/110/140/180/300 px,
  paint and optional repaint on every meter change, knob/fader drag, pill
  toggle/cycle/choice, wheel scroll/adjust, double-click open request, value
  formatting and `cockos.reaper_embedui` via `dlopen`.
- `mastering_clap_host_test` — bundle load, factory, parameter/state
  round-trip, host text, audio processing, X11 editor embedding, click and
  drag interaction. Runs under `xvfb-run` when available.
- `mastering_lv2_host` — lilv bundle discovery, port layout, range/default
  consistency, presets, audio processing, meters, spectrum, reset and
  latency.
- `mastering_lv2_ui_host` — direct UI load, embedding, preferred size,
  resize handshake, meter/spectrum port events, parameter writes and the
  meter-reset pulse.
- `mastering_ttl` — fails if the committed TTL files drift from the code.

## Notes

- Formats: CLAP and LV2/X11, built from one DSP and panel source.
- Factory and user presets: save, rename, duplicate, delete, export and
  drag-drop import.
- Limiter oversampling is limiter-only; the EQ, compressor and colour stages
  remain at the host rate.
- No Sonnox Inflator, FabFilter Pro-L 2 or Tokyo Dawn SlickEQ code, curves or
  product names are used. The colour and density stages are original shapes.
- See `THIRD_PARTY_NOTICES.md` for licences and attribution.

## Licence

GPL-3.0-or-later. See `LICENSE`.
