// Mastering Suite — REAPER TCP/MCP embedded layout
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Master Channel strip: a single vertical column in signal-chain order
// (INPUT, EQ, COMP, COLOR, DENSITY, LIMITER, OUTPUT).  Below 140 px the
// strip is a scrollable single-column list; from 140 px up it uses a compact
// 3-column grid.  Power lives in the header, and the OUTPUT section carries
// the output fader and the master-bus meter area.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "params.hpp"

namespace mastering {
namespace embed {

enum class Kind { Knob, Pill, Fader, Readout };
constexpr double kListThreshold = 140.0;

struct Cell {
  Kind kind = Kind::Knob;
  uint32_t param = 0;
  // Direct-choice pills carry the choice index (>= 0).  Toggle and cycling
  // pills use -1.
  int value = -1;
  const char* label = "";
  double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};
struct Section {
  const char* title = "";
  double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};
struct Rect {
  double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};
struct Layout {
  double width = 0.0, height = 0.0;
  double pad = 0.0, headY = 0.0, headH = 0.0, innerX = 0.0, innerW = 0.0;
  double boxX = 0.0, boxW = 0.0, secHeadH = 0.0, pillH = 0.0, rowGap = 0.0;
  double boxPad = 0.0, knobH = 0.0, faderH = 0.0, meterH = 0.0;
  bool listMode = false;
  Rect powerRect, busRect, meterRect;
  std::vector<Cell> cells;
  std::vector<Section> sections;
};

inline double clampd(double v, double lo, double hi) {
  return std::max(lo, std::min(v, hi));
}

// Mastering Suite has no peer/bus integration extension, so the header does
// not carry a BUS button.
inline bool hasBus() { return false; }

struct RowItem {
  Kind kind = Kind::Knob;
  uint32_t param = 0;
  const char* label = "";
  int value = -1;
};

enum class RowType { Knobs, Pills, Choices, Readout, Fader, Meter };

struct PlannedRow {
  RowType type = RowType::Knobs;
  std::vector<RowItem> items;
  uint32_t param = 0;
  int count = 0;
};

struct PlannedSection {
  const char* title = "";
  std::vector<PlannedRow> rows;
};

using Items = std::initializer_list<RowItem>;

inline PlannedRow knobRow(Items items) {
  PlannedRow r;
  r.type = RowType::Knobs;
  r.items = items;
  return r;
}
inline PlannedRow pillRow(Items items) {
  PlannedRow r;
  r.type = RowType::Pills;
  r.items = items;
  return r;
}
inline PlannedRow choiceRow(uint32_t param, int count) {
  PlannedRow r;
  r.type = RowType::Choices;
  r.param = param;
  r.count = count;
  return r;
}
inline PlannedRow meterRow() {
  PlannedRow r;
  r.type = RowType::Meter;
  return r;
}
inline PlannedRow faderRow(uint32_t param, const char* label) {
  PlannedRow r;
  r.type = RowType::Fader;
  r.items.push_back({Kind::Fader, param, label, -1});
  return r;
}

// Every control in signal order: INPUT, EQ, COMP, COLOR, DENSITY, LIMITER and
// OUTPUT.  Power lives in the header.  P_METER and P_MODULE are hidden
// main-panel display selectors (tab/page) and are intentionally omitted from
// the strip.
inline std::vector<PlannedSection> sectionPlan() {
  std::vector<PlannedSection> secs;
  auto add = [&](const char* title, std::initializer_list<PlannedRow> rows) {
    PlannedSection s;
    s.title = title;
    s.rows.assign(rows.begin(), rows.end());
    secs.push_back(std::move(s));
  };

  add("INPUT", {
      knobRow({{Kind::Knob, P_INPUT, "INPUT", -1}}),
  });

  add("EQ", {
      pillRow({{Kind::Pill, P_EQ_ON, "EQ", -1}}),
      knobRow({{Kind::Knob, P_EQ_TILT, "TILT", -1},
               {Kind::Knob, P_EQ_LOW_GAIN, "LOW", -1},
               {Kind::Knob, P_EQ_LOW_FREQ, "LOW FREQ", -1}}),
      knobRow({{Kind::Knob, P_EQ_MID_GAIN, "MID", -1},
               {Kind::Knob, P_EQ_MID_FREQ, "MID FREQ", -1},
               {Kind::Knob, P_EQ_MID_Q, "MID Q", -1}}),
      knobRow({{Kind::Knob, P_EQ_HIGH_GAIN, "HIGH", -1},
               {Kind::Knob, P_EQ_HIGH_FREQ, "HIGH FREQ", -1},
               {Kind::Knob, P_EQ_HPF, "HPF", -1}}),
  });

  add("COMP", {
      pillRow({{Kind::Pill, P_COMP_ON, "COMP", -1},
               {Kind::Pill, P_COMP_AUTO, "AUTO", -1}}),
      knobRow({{Kind::Knob, P_COMP_THRESHOLD, "THRESH", -1},
               {Kind::Knob, P_COMP_RATIO, "RATIO", -1},
               {Kind::Knob, P_COMP_ATTACK, "ATTACK", -1}}),
      knobRow({{Kind::Knob, P_COMP_RELEASE, "RELEASE", -1},
               {Kind::Knob, P_COMP_KNEE, "KNEE", -1},
               {Kind::Knob, P_COMP_SC_HPF, "SC HPF", -1}}),
      knobRow({{Kind::Knob, P_COMP_MIX, "MIX", -1}}),
  });

  add("COLOR", {
      pillRow({{Kind::Pill, P_COLOR_ON, "COLOR", -1}}),
      choiceRow(P_COLOR_MODEL, 5),
      knobRow({{Kind::Knob, P_COLOR_DRIVE, "DRIVE", -1},
               {Kind::Knob, P_COLOR_CHARACTER, "CHAR", -1},
               {Kind::Knob, P_COLOR_TONE, "TONE", -1}}),
      knobRow({{Kind::Knob, P_COLOR_MIX, "MIX", -1},
               {Kind::Knob, P_COLOR_LEVEL, "LEVEL", -1}}),
      choiceRow(P_COLOR_CLIP, 3),
  });

  add("DENSITY", {
      pillRow({{Kind::Pill, P_DENS_ON, "DENSITY", -1}}),
      knobRow({{Kind::Knob, P_DENS_INPUT, "INPUT", -1},
               {Kind::Knob, P_DENS_EFFECT, "DENSITY", -1},
               {Kind::Knob, P_DENS_OUTPUT, "OUTPUT", -1}}),
  });

  add("LIMITER", {
      pillRow({{Kind::Pill, P_LIMIT_ON, "LIMIT", -1},
               {Kind::Pill, P_LIMIT_TRUE_PEAK, "TRUE PK", -1}}),
      choiceRow(P_LIMIT_OS, 3),
      knobRow({{Kind::Knob, P_LIMIT_INPUT, "INPUT", -1},
               {Kind::Knob, P_LIMIT_CEILING, "CEILING", -1},
               {Kind::Knob, P_LIMIT_RELEASE, "RELEASE", -1}}),
  });

  add("OUTPUT", {
      knobRow({{Kind::Knob, P_WIDTH, "WIDTH", -1}}),
      choiceRow(P_MS_MODE, 4),
      choiceRow(P_DITHER_BITS, 3),
      choiceRow(P_DITHER_SHAPE, 2),
      pillRow({{Kind::Pill, P_TARGET, "TGT", -1},
               {Kind::Pill, P_DELTA, "DELTA", -1}}),
      faderRow(P_OUTPUT, "OUTPUT"),
      meterRow(),
  });
  return secs;
}

struct LaidRow {
  RowType type = RowType::Knobs;
  std::vector<RowItem> items;
  uint32_t param = 0;
  int count = 0;
};

inline void appendWrapped(std::vector<LaidRow>& out,
                          const std::vector<RowItem>& items, double cw,
                          double gap, double minPillW) {
  const int n = static_cast<int>(items.size());
  if (n <= 0) return;
  int cols = static_cast<int>(std::floor((cw + gap) / std::max(1.0, minPillW)));
  cols = std::clamp(cols, 1, n);
  const int chunks = (n + cols - 1) / cols;
  const int per = (n + chunks - 1) / chunks;
  int idx = 0;
  while (idx < n) {
    LaidRow r;
    r.type = RowType::Pills;
    const int end = std::min(n, idx + per);
    for (; idx < end; ++idx) r.items.push_back(items[static_cast<size_t>(idx)]);
    out.push_back(std::move(r));
  }
}

// Expand the section plan into concrete rows for the chosen width/mode.
inline std::vector<std::vector<LaidRow>> layOutRows(
    const std::vector<PlannedSection>& secs, bool listMode, double cw,
    double pillGap) {
  std::vector<std::vector<LaidRow>> result;
  result.reserve(secs.size());
  const double minPillW = listMode ? 30.0 : 24.0;
  for (const PlannedSection& s : secs) {
    std::vector<LaidRow> rows;
    for (const PlannedRow& pr : s.rows) {
      switch (pr.type) {
        case RowType::Knobs:
          if (listMode) {
            for (const RowItem& it : pr.items) {
              LaidRow r;
              r.type = RowType::Knobs;
              r.items.push_back(it);
              rows.push_back(std::move(r));
            }
          } else {
            LaidRow r;
            r.type = RowType::Knobs;
            r.items = pr.items;
            rows.push_back(std::move(r));
          }
          break;
        case RowType::Pills:
          appendWrapped(rows, pr.items, cw, pillGap, minPillW);
          break;
        case RowType::Choices: {
          std::vector<RowItem> items;
          const ParamSpec& spec = kParamSpecs[pr.param];
          const int n = std::min(pr.count, spec.labels.count);
          static constexpr const char* kShortModel[] = {"VALVE", "CONSL", "BUS",
                                                        "TAPE", "XFMR"};
          static constexpr const char* kShortClip[] = {"OFF", "SOFT", "HARD"};
          static constexpr const char* kShortOs[] = {"OS OFF", "OS 2x", "OS 4x"};
          static constexpr const char* kShortMs[] = {"STEREO", "M/S", "MID",
                                                     "SIDE"};
          static constexpr const char* kShortBits[] = {"OFF", "16 BIT",
                                                       "24 BIT"};
          static constexpr const char* kShortShape[] = {"TPDF", "SHAPE"};
          for (int i = 0; i < n; ++i) {
            const char* text = spec.labels.names[i];
            if (pr.param == P_COLOR_MODEL && i < 5) {
              text = kShortModel[i];
            } else if (pr.param == P_COLOR_CLIP && i < 3) {
              text = kShortClip[i];
            } else if (pr.param == P_LIMIT_OS && i < 3) {
              text = kShortOs[i];
            } else if (pr.param == P_MS_MODE && i < 4) {
              text = kShortMs[i];
            } else if (pr.param == P_DITHER_BITS && i < 3) {
              text = kShortBits[i];
            } else if (pr.param == P_DITHER_SHAPE && i < 2) {
              text = kShortShape[i];
            }
            items.push_back({Kind::Pill, pr.param, text, i});
          }
          appendWrapped(rows, items, cw, pillGap, minPillW);
          break;
        }
        case RowType::Readout: {
          LaidRow r;
          r.type = RowType::Readout;
          r.items.push_back({Kind::Readout, 0, "", -1});
          rows.push_back(std::move(r));
          break;
        }
        case RowType::Fader: {
          LaidRow r;
          r.type = RowType::Fader;
          r.items = pr.items;
          rows.push_back(std::move(r));
          break;
        }
        case RowType::Meter: {
          LaidRow r;
          r.type = RowType::Meter;
          rows.push_back(std::move(r));
          break;
        }
      }
    }
    result.push_back(std::move(rows));
  }
  return result;
}

inline void fillHeader(Layout& L, double W, double H) {
  L.width = W;
  L.pad = clampd(W * 0.035, 3.0, 9.0);
  L.innerX = L.pad;
  L.innerW = std::max(10.0, W - 2.0 * L.pad - 9.0);
  L.headY = L.pad * 0.6;
  L.headH = clampd(H * 0.040, 22.0, 30.0);
  L.powerRect = {L.innerX, L.headY, L.headH, L.headH};
}

inline void placeRows(Layout& L, const std::vector<PlannedSection>& secs,
                      const std::vector<std::vector<LaidRow>>& rowsBySec,
                      double cx, double cw, double bodyTop, double knobH,
                      double pillH, double statusH, double faderH,
                      double meterH, double rowGap, double sectionGap,
                      double boxPad, double secHeadH, double pillGap,
                      bool listMode) {
  double y = bodyTop;
  for (size_t si = 0; si < secs.size(); ++si) {
    const PlannedSection& ps = secs[si];
    const auto& rows = rowsBySec[si];
    double contentH = 0.0;
    for (size_t ri = 0; ri < rows.size(); ++ri) {
      const RowType t = rows[ri].type;
      contentH += t == RowType::Knobs ? knobH
                  : t == RowType::Pills ? pillH
                  : t == RowType::Readout ? statusH
                  : t == RowType::Fader ? faderH
                  : t == RowType::Meter ? meterH
                  : 0.0;
      if (ri > 0) contentH += rowGap;
    }
    const double sectionH = secHeadH + 2.0 * boxPad + contentH;
    Section s;
    s.title = ps.title;
    s.x = L.boxX;
    s.y = y;
    s.w = L.boxW;
    s.h = sectionH;
    L.sections.push_back(s);
    double ry = y + secHeadH + boxPad;
    for (const LaidRow& row : rows) {
      const double rh = row.type == RowType::Knobs ? knobH
                          : row.type == RowType::Pills ? pillH
                          : row.type == RowType::Readout ? statusH
                          : row.type == RowType::Fader ? faderH
                          : row.type == RowType::Meter ? meterH
                          : 0.0;
      if (row.type == RowType::Knobs) {
        const int n = static_cast<int>(row.items.size());
        for (int i = 0; i < n; ++i) {
          const RowItem& it = row.items[static_cast<size_t>(i)];
          if (listMode) {
            L.cells.push_back({Kind::Knob, it.param, -1, it.label, cx, ry,
                               cw, rh});
          } else {
            const double cellW = cw / 3.0;
            L.cells.push_back({Kind::Knob, it.param, -1, it.label,
                               cx + i * cellW, ry, cellW, rh});
          }
        }
      } else if (row.type == RowType::Pills) {
        const int n = static_cast<int>(row.items.size());
        const double gap = pillGap;
        const double pw = std::max(1.0, (cw - gap * (n - 1)) / n);
        for (int i = 0; i < n; ++i) {
          const RowItem& it = row.items[static_cast<size_t>(i)];
          L.cells.push_back({Kind::Pill, it.param, it.value, it.label,
                             cx + i * (pw + gap), ry, pw, rh});
        }
      } else if (row.type == RowType::Readout) {
        L.cells.push_back({Kind::Readout, 0, -1, "", cx, ry, cw, rh});
      } else if (row.type == RowType::Fader) {
        const RowItem& it = row.items.front();
        L.cells.push_back(
            {Kind::Fader, it.param, -1, it.label, cx, ry, cw, rh});
      } else if (row.type == RowType::Meter) {
        L.meterRect = {cx, ry, cw, rh};
      }
      ry += rh + rowGap;
    }
    y += sectionH + sectionGap;
  }
}

inline Layout buildGridLayout(double W, double viewH) {
  Layout L;
  fillHeader(L, W, viewH);
  L.listMode = false;
  const double pad = L.pad;
  L.boxX = L.innerX;
  L.boxW = L.innerW;
  const double boxPad = clampd(W * 0.02, 1.0, 3.0);
  const double cw = L.boxW - 2.0 * boxPad;
  const double pillGap = clampd(W * 0.012, 1.0, 2.0);
  const double secHeadH = clampd(W * 0.075, 11.0, 16.0);
  const double pillH = clampd(W * 0.09, 14.0, 20.0);
  const double statusH = pillH * 1.35;
  const double rowGap = clampd(W * 0.012, 1.0, 2.5);
  const double sectionGap = clampd(W * 0.02, 2.0, 4.0);
  const double minKnob = clampd(W * 0.20, 28.0, 48.0);
  const double maxKnob = 60.0;
  const double minFader = clampd(W * 0.30, 52.0, 110.0);
  const double meterH = clampd(W * 0.68, 96.0, 140.0);

  const std::vector<PlannedSection> secs = sectionPlan();
  const auto rowsBySec = layOutRows(secs, false, cw, pillGap);
  int knobRows = 0, pillRows = 0, statusRows = 0, faderRows = 0, meterRows = 0;
  int rowGaps = 0;
  for (const auto& rows : rowsBySec) {
    for (size_t ri = 0; ri < rows.size(); ++ri) {
      if (ri > 0) ++rowGaps;
      switch (rows[ri].type) {
        case RowType::Knobs: ++knobRows; break;
        case RowType::Pills: ++pillRows; break;
        case RowType::Readout: ++statusRows; break;
        case RowType::Fader: ++faderRows; break;
        case RowType::Meter: ++meterRows; break;
        case RowType::Choices: break;
      }
    }
  }
  const double bodyTop = L.headY + L.headH + pad * 0.5;
  double fixedHeaders = 0.0;
  for (size_t i = 0; i < secs.size(); ++i) {
    fixedHeaders += secHeadH + 2.0 * boxPad;
    if (i > 0) fixedHeaders += sectionGap;
  }
  fixedHeaders += rowGaps * rowGap + pillRows * pillH + statusRows * statusH +
                  meterRows * meterH;
  const double natural = bodyTop + pad + fixedHeaders +
                         knobRows * minKnob + faderRows * minFader;
  const double H = std::max(viewH, natural);
  L.height = H;
  const double available = H - bodyTop - pad;
  double knobH = minKnob;
  const double faderReserve = faderRows * minFader;
  if (knobRows > 0) {
    knobH = clampd((available - fixedHeaders - faderReserve) / knobRows,
                   minKnob, maxKnob);
  }
  double faderH = 0.0;
  if (faderRows > 0) {
    faderH = available - fixedHeaders - knobRows * knobH;
    if (faderH < minFader) faderH = minFader;
    if (faderRows > 1) faderH /= faderRows;
  }
  L.secHeadH = secHeadH;
  L.pillH = pillH;
  L.rowGap = rowGap;
  L.boxPad = boxPad;
  L.knobH = knobH;
  L.faderH = faderH;
  L.meterH = meterH;
  placeRows(L, secs, rowsBySec, L.boxX + boxPad, cw, bodyTop, knobH, pillH,
            statusH, faderH, meterH, rowGap, sectionGap, boxPad, secHeadH,
            pillGap, false);
  return L;
}

inline Layout buildListLayout(double W, double viewH) {
  Layout L;
  fillHeader(L, W, viewH);
  L.listMode = true;
  const double pad = L.pad;
  L.boxX = L.innerX;
  L.boxW = L.innerW;
  const double boxPad = clampd(W * 0.02, 1.0, 3.0);
  const double cw = L.boxW - 2.0 * boxPad;
  const double pillGap = clampd(W * 0.015, 1.0, 2.0);
  const double secHeadH = 12.0;
  const double pillH = clampd(W * 0.24, 18.0, 24.0);
  const double statusH = clampd(W * 0.40, 24.0, 34.0);
  const double rowGap = clampd(W * 0.015, 1.0, 2.0);
  const double sectionGap = clampd(W * 0.03, 2.0, 4.0);
  const double baseRowH = clampd(W * 0.42, 28.0, 40.0);
  const double faderMin = clampd(W * 1.15, 72.0, 120.0);
  const double meterH = clampd(W * 1.08, 100.0, 144.0);

  const std::vector<PlannedSection> secs = sectionPlan();
  const auto rowsBySec = layOutRows(secs, true, cw, pillGap);
  int knobRows = 0, pillRows = 0, statusRows = 0, faderRows = 0, meterRows = 0;
  int rowGaps = 0;
  for (const auto& rows : rowsBySec) {
    for (size_t ri = 0; ri < rows.size(); ++ri) {
      if (ri > 0) ++rowGaps;
      switch (rows[ri].type) {
        case RowType::Knobs: ++knobRows; break;
        case RowType::Pills: ++pillRows; break;
        case RowType::Readout: ++statusRows; break;
        case RowType::Fader: ++faderRows; break;
        case RowType::Meter: ++meterRows; break;
        case RowType::Choices: break;
      }
    }
  }
  const double bodyTop = L.headY + L.headH + pad * 0.5;
  double fixedHeaders = 0.0;
  for (size_t i = 0; i < secs.size(); ++i) {
    fixedHeaders += secHeadH + 2.0 * boxPad;
    if (i > 0) fixedHeaders += sectionGap;
  }
  fixedHeaders += rowGaps * rowGap + pillRows * pillH + statusRows * statusH +
                  meterRows * meterH;
  const double natural = bodyTop + pad + fixedHeaders +
                         knobRows * baseRowH + faderRows * faderMin;
  const double H = std::max(viewH, natural);
  L.height = H;
  const double extra = H - natural;
  double rowH = baseRowH;
  if (knobRows > 0) {
    rowH = std::min(baseRowH + std::min(extra / knobRows,
                                        std::max(0.0, 46.0 - baseRowH)),
                    46.0);
  }
  const double usedByRows = knobRows * (rowH - baseRowH);
  double faderH = 0.0;
  if (faderRows > 0) {
    faderH = faderMin + std::max(0.0, extra - usedByRows);
    if (faderRows > 1) faderH /= faderRows;
  }
  L.secHeadH = secHeadH;
  L.pillH = pillH;
  L.rowGap = rowGap;
  L.boxPad = boxPad;
  L.knobH = rowH;
  L.faderH = faderH;
  L.meterH = meterH;
  placeRows(L, secs, rowsBySec, L.boxX + boxPad, cw, bodyTop, rowH, pillH,
            statusH, faderH, meterH, rowGap, sectionGap, boxPad, secHeadH,
            pillGap, true);
  return L;
}

inline Layout buildLayout(double W, double viewH) {
  if (W < kListThreshold) return buildListLayout(W, viewH);
  return buildGridLayout(W, viewH);
}
inline bool scrollable(const Layout& L, double viewH) {
  return L.height > viewH + 0.5;
}

} // namespace embed
} // namespace mastering
