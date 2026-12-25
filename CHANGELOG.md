# Changelog

## 0.6.2 — 2026-12-25

- Added the REAPER embedded TCP/MCP Master Channel strip UI (CLAP
  `cockos.reaper_embedui` extension): every key parameter in signal-chain
  sections (INPUT, EQ, COMP, COLOR, DENSITY, LIMITER, OUTPUT), list mode below
  140 px and compact 3-column grid at 140 px+, direct-choice pills for colour
  model/clip, limiter oversampling, monitor matrix and dither, a cycling
  loudness-target pill, live master-bus meters (output L/R, compressor and
  limiter GR, integrated LUFS, true peak), wheel scrolling/adjust, fader and
  knob drags, and double-click to open the floating full editor.
- Added the common editor popup lifecycle (`isOpen()`, `windowOpen_` atomic,
  `WM_DELETE_WINDOW` handling, reopen/join cleanup, root-window X11 popup and
  host `request_show` on macOS) and host `request_process` on embedded mouse
  edits.

## 0.6.0 — 2026-11-19

- New **Output** page with stereo width (0–200%) and a Stereo / M-S / Mid /
  Side monitor matrix.
- Dither at 16 or 24 bits with TPDF or noise-shaped output.
- Delta audition: subtracts the latency-aligned dry signal so processing
  differences can be heard in isolation.
- Streaming loudness targets (-9, -14, -16, -23 LUFS) with a live match
  offset on the Loudness and Output pages.
- Reference spectrum overlay on the Spectrum page with **REF SET** and
  **CLR**.

## 0.5.1 — 2026-11-19

- User preset bank: save, rename, duplicate, delete, export and drag-drop
  import, alongside the factory presets.
- Preset files live in `~/.config/MasteringSuite/presets` and export to
  `~/Documents/Mastering Suite Presets`.
