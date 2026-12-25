// Mastering Suite — headless REAPER embedded Master Channel strip + CLAP
// extension tests.
// SPDX-License-Identifier: GPL-3.0-or-later

#include <clap/all.h>
#include <dlfcn.h>

#include <cairo.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "clap/embedded_layout.hpp"
#include "clap/embedded_ui.hpp"
#include "clap/reaper_embed.hpp"
#include "params.hpp"
#include "value_text.hpp"

using namespace mastering;

namespace {

int gFailures = 0;
void check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++gFailures;
}

struct FakeBitmap : reaper::IBitmap {
  int w = 0;
  int h = 0;
  int span = 0;
  std::vector<unsigned int> bits;

  FakeBitmap(int W, int H)
      : w(W), h(H), span(W), bits(static_cast<size_t>(W) * H, 0u) {}
  unsigned int* getBits() override { return bits.data(); }
  int getWidth() override { return w; }
  int getHeight() override { return h; }
  int getRowSpan() override { return span; }
  bool isFlipped() override { return false; }
  bool resize(int nw, int nh) override {
    w = nw;
    h = nh;
    span = nw;
    bits.assign(static_cast<size_t>(nw) * nh, 0u);
    return true;
  }
  int nonzero() const {
    int n = 0;
    for (unsigned int v : bits) {
      if (v != 0u) ++n;
    }
    return n;
  }
};

reaper::DrawInfo makeInfo(int w, int h, int mx, int my, int flags = 0,
                          int wheel = 0) {
  reaper::DrawInfo info{};
  info.width = w;
  info.height = h;
  info.mouse_x = mx;
  info.mouse_y = my;
  info.flags = flags;
  info.mousewheel_amt = wheel;
  return info;
}

reaper::INT_PTR paint(EmbeddedPanel& panel, Shared& shared, FakeBitmap& bm,
                      int flags = 0) {
  reaper::DrawInfo info = makeInfo(bm.w, bm.h, 0, 0, flags);
  return panel.handle(shared, reaper::WM_PAINT, &bm, &info);
}

reaper::INT_PTR mouseMsg(EmbeddedPanel& panel, Shared& shared, int w, int h,
                         int msg, double x, double y, int wheel = 0) {
  reaper::DrawInfo info =
      makeInfo(w, h, static_cast<int>(std::lround(x)),
               static_cast<int>(std::lround(y)), 0, wheel);
  return panel.handle(shared, msg, nullptr, &info);
}

const embed::Cell* findKnob(const embed::Layout& L, uint32_t param) {
  for (const auto& c : L.cells) {
    if (c.kind == embed::Kind::Knob && c.param == param) return &c;
  }
  return nullptr;
}
const embed::Cell* findFader(const embed::Layout& L, uint32_t param) {
  for (const auto& c : L.cells) {
    if (c.kind == embed::Kind::Fader && c.param == param) return &c;
  }
  return nullptr;
}
const embed::Cell* findPill(const embed::Layout& L, uint32_t param,
                            int value = -2) {
  for (const auto& c : L.cells) {
    if (c.kind == embed::Kind::Pill && c.param == param &&
        (value == -2 || c.value == value)) {
      return &c;
    }
  }
  return nullptr;
}
int countPills(const embed::Layout& L, uint32_t param) {
  int n = 0;
  for (const auto& c : L.cells) {
    if (c.kind == embed::Kind::Pill && c.param == param) ++n;
  }
  return n;
}

bool rectsOverlap(double ax, double ay, double aw, double ah, double bx,
                  double by, double bw, double bh) {
  const double ox = std::min(ax + aw, bx + bw) - std::max(ax, bx);
  const double oy = std::min(ay + ah, by + bh) - std::max(ay, by);
  return ox > 0.05 && oy > 0.05;
}

void checkLayoutGeometry(double W, double H, const char* label) {
  const embed::Layout L = embed::buildLayout(W, H);
  char buf[200];
  std::snprintf(buf, sizeof(buf), "%s: width/mode", label);
  check(std::fabs(L.width - W) < 0.01 && L.height >= H - 0.01 &&
            L.listMode == (W < embed::kListThreshold),
        buf);

  std::snprintf(buf, sizeof(buf), "%s: 7 sections in signal order", label);
  static const char* kTitles[7] = {"INPUT",  "EQ",      "COMP", "COLOR",
                                   "DENSITY", "LIMITER", "OUTPUT"};
  bool titlesOk = L.sections.size() == 7;
  for (size_t i = 0; titlesOk && i < L.sections.size(); ++i) {
    if (std::strcmp(L.sections[i].title, kTitles[i]) != 0) titlesOk = false;
  }
  check(titlesOk, buf);

  bool sectionsOk = true;
  for (const auto& s : L.sections) {
    if (s.x < -0.01 || s.y < -0.01 || s.w <= 0.0 || s.h <= 0.0 ||
        s.x + s.w > L.width + 0.01 || s.y + s.h > L.height + 0.01) {
      sectionsOk = false;
    }
  }
  for (size_t i = 0; i < L.sections.size(); ++i) {
    for (size_t j = i + 1; j < L.sections.size(); ++j) {
      const auto& a = L.sections[i];
      const auto& b = L.sections[j];
      if (rectsOverlap(a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h)) {
        sectionsOk = false;
      }
    }
  }
  std::snprintf(buf, sizeof(buf), "%s: sections in bounds, no overlap", label);
  check(sectionsOk, buf);

  bool cellsOk = true;
  for (const auto& c : L.cells) {
    if (c.w <= 0.0 || c.h <= 0.0 || c.x < -0.01 || c.y < -0.01 ||
        c.x + c.w > L.width + 0.01 || c.y + c.h > L.height + 0.01) {
      cellsOk = false;
    }
    bool inSection = false;
    for (const auto& s : L.sections) {
      if (c.x >= s.x - 0.01 && c.y >= s.y - 0.01 &&
          c.x + c.w <= s.x + s.w + 0.01 &&
          c.y + c.h <= s.y + s.h + 0.01) {
        inSection = true;
        break;
      }
    }
    if (!inSection) cellsOk = false;
  }
  for (size_t i = 0; i < L.cells.size(); ++i) {
    for (size_t j = i + 1; j < L.cells.size(); ++j) {
      const auto& a = L.cells[i];
      const auto& b = L.cells[j];
      if (rectsOverlap(a.x, a.y, a.w, a.h, b.x, b.y, b.w, b.h)) {
        cellsOk = false;
      }
    }
  }
  std::snprintf(buf, sizeof(buf), "%s: cells in bounds, no overlap", label);
  check(cellsOk, buf);

  // Master-bus meter area lives inside the OUTPUT section and clears controls.
  bool meterOk = L.meterRect.w > 8.0 && L.meterRect.h >= 90.0 &&
                 !L.sections.empty();
  if (meterOk) {
    const auto& out = L.sections.back();
    meterOk = L.meterRect.x >= out.x - 0.01 &&
              L.meterRect.y >= out.y - 0.01 &&
              L.meterRect.x + L.meterRect.w <= out.x + out.w + 0.01 &&
              L.meterRect.y + L.meterRect.h <= out.y + out.h + 0.01 &&
              L.meterRect.x + L.meterRect.w <= L.width + 0.01 &&
              L.meterRect.y + L.meterRect.h <= L.height + 0.01;
    for (const auto& c : L.cells) {
      if (rectsOverlap(c.x, c.y, c.w, c.h, L.meterRect.x, L.meterRect.y,
                       L.meterRect.w, L.meterRect.h)) {
        meterOk = false;
      }
    }
  }
  std::snprintf(buf, sizeof(buf), "%s: OUTPUT meter area clean", label);
  check(meterOk, buf);
}

void testLayouts() {
  for (double W : {40.0, 60.0, 85.0, 110.0, 139.0, 140.0, 180.0, 300.0}) {
    for (double H : {40.0, 120.0, 400.0, 900.0}) {
      char label[64];
      std::snprintf(label, sizeof(label), "layout %.0fx%.0f", W, H);
      checkLayoutGeometry(W, H, label);
    }
  }

  const embed::Layout listL = embed::buildLayout(100.0, 120.0);
  const embed::Layout gridL = embed::buildLayout(220.0, 120.0);
  check(listL.listMode && embed::scrollable(listL, 120.0),
        "narrow strip uses scrolling list mode");
  check(!gridL.listMode && embed::scrollable(gridL, 120.0),
        "wide strip uses scrolling 3-column grid");
  check(!embed::hasBus() && gridL.busRect.w == 0.0,
        "no BUS button without peer integration");

  // Every parameter is represented except power (header), and the hidden
  // main-panel display selectors P_METER / P_MODULE.
  const embed::Layout fullGrid = embed::buildLayout(240.0, 1400.0);
  const embed::Layout fullList = embed::buildLayout(110.0, 1400.0);
  auto missingParams = [&](const embed::Layout& L) {
    std::set<uint32_t> seen;
    for (const auto& c : L.cells) {
      if (c.kind == embed::Kind::Readout) continue;
      seen.insert(c.param);
    }
    std::vector<uint32_t> missing;
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      if (p == P_ENABLED || p == P_METER || p == P_MODULE) continue;
      if (!seen.count(p)) missing.push_back(p);
    }
    return missing;
  };
  for (auto m : missingParams(fullGrid)) {
    std::printf("  missing grid param %u (%s)\n", m, kParamSpecs[m].name);
  }
  for (auto m : missingParams(fullList)) {
    std::printf("  missing list param %u (%s)\n", m, kParamSpecs[m].name);
  }
  check(missingParams(fullGrid).empty(),
        "grid presents all 46 key params (power in header, display tabs omitted)");
  check(missingParams(fullList).empty(),
        "list presents all 46 key params (power in header, display tabs omitted)");
  check(fullGrid.powerRect.w > 0.0 && fullGrid.powerRect.h > 0.0 &&
            fullGrid.powerRect.x >= 0.0 && fullGrid.powerRect.y >= 0.0,
        "header power control laid out");
  check(countPills(fullGrid, P_COLOR_MODEL) == 5,
        "color model uses five direct-choice pills");
  check(countPills(fullGrid, P_COLOR_CLIP) == 3,
        "color clip uses three direct-choice pills");
  check(countPills(fullGrid, P_LIMIT_OS) == 3,
        "limiter oversampling uses three direct-choice pills");
  check(countPills(fullGrid, P_MS_MODE) == 4,
        "monitor matrix uses four direct-choice pills");
  check(countPills(fullGrid, P_DITHER_BITS) == 3,
        "dither bits uses three direct-choice pills");
  check(countPills(fullGrid, P_DITHER_SHAPE) == 2,
        "noise shaping uses two direct-choice pills");
  check(findPill(fullGrid, P_TARGET) != nullptr &&
            findPill(fullGrid, P_TARGET)->value == -1,
        "loudness target is a cycling pill");
  check(findFader(fullGrid, P_OUTPUT) != nullptr,
        "output fader present in grid");
  check(findFader(fullList, P_OUTPUT) != nullptr,
        "output fader present in list");
}

double measure(cairo_t* cr, cairo_font_face_t* font, const std::string& s,
               double size) {
  cairo_set_font_face(cr, font);
  cairo_set_font_size(cr, size);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, s.c_str(), &ext);
  return ext.width;
}

double fitted(cairo_t* cr, cairo_font_face_t* font, const std::string& s,
              double maxW, double start, double minSize) {
  double size = start;
  while (size > minSize) {
    if (measure(cr, font, s, size) <= maxW) break;
    size -= 0.25;
  }
  return std::max(size, minSize);
}

void testTextFitAudit(const char* fontPath) {
  if (!fontPath || !*fontPath) {
    check(false, "Jost font path supplied for text-fit audit");
    return;
  }
  FT_Library lib = nullptr;
  FT_Face face = nullptr;
  bool loaded = FT_Init_FreeType(&lib) == 0 &&
                FT_New_Face(lib, fontPath, 0, &face) == 0;
  if (!loaded) {
    check(false, "load Jost-ExtraBold.ttf for text-fit audit");
    if (lib) FT_Done_FreeType(lib);
    return;
  }
  cairo_font_face_t* font =
      cairo_ft_font_face_create_for_ft_face(face, 0);
  cairo_surface_t* surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 600, 1800);
  cairo_t* cr = cairo_create(surface);

  Shared shared;
  for (double W : {85.0, 110.0, 140.0, 180.0, 300.0}) {
    const embed::Layout L = embed::buildLayout(W, 1200.0);
    int problems = 0;
    int checked = 0;
    for (const auto& c : L.cells) {
      if (c.kind == embed::Kind::Knob) {
        const std::string lab = c.label ? c.label : "";
        const double start = knobLabelFontSize(L, c);
        const double maxW = knobLabelMaxWidth(L, c);
        const double fs = fitted(cr, font, lab, maxW, start, 5.0);
        ++checked;
        if (measure(cr, font, lab, fs) > maxW + 0.05) {
          std::printf("  clipped knob label '%s' at W=%.0f (max %.1f)\n",
                      lab.c_str(), W, maxW);
          ++problems;
        }
        if (L.listMode) {
          const ParamSpec& spec = kParamSpecs[c.param];
          const double values[3] = {spec.def, spec.min, spec.max};
          for (double v : values) {
            const std::string val = formatParamValue(c.param, v);
            const double vs =
                fitted(cr, font, val, maxW, std::max(5.5, start - 0.8), 4.8);
            ++checked;
            if (measure(cr, font, val, vs) > maxW + 0.05) {
              std::printf("  clipped knob value '%s' at W=%.0f (max %.1f)\n",
                          val.c_str(), W, maxW);
              ++problems;
            }
          }
        }
      } else if (c.kind == embed::Kind::Pill) {
        const std::string lab = embed_detail::pillLabel(c, shared);
        const double maxW = std::max(1.0, c.w - 4.0);
        const double fs = fitted(cr, font, lab, maxW,
                                 std::clamp(c.h * 0.48, 6.0, 10.0), 5.0);
        ++checked;
        if (measure(cr, font, lab, fs) > maxW + 0.05) {
          std::printf("  clipped pill label '%s' at W=%.0f (max %.1f)\n",
                      lab.c_str(), W, maxW);
          ++problems;
        }
      }
    }
    for (const auto& s : L.sections) {
      const double start = std::clamp(W * 0.052, 7.5, 10.5);
      const double maxW = std::max(4.0, s.w - 10.0);
      const double fs = fitted(cr, font, s.title, maxW, start, 5.0);
      ++checked;
      if (measure(cr, font, s.title, fs) > maxW + 0.05) {
        std::printf("  clipped section title '%s' at W=%.0f (max %.1f)\n",
                    s.title, W, maxW);
        ++problems;
      }
    }
    // Header title follows the same fallback chain as drawHeader().
    const double rightEdge = embed::hasBus() ? L.busRect.x - 3.0
                                             : L.innerX + L.innerW - 1.0;
    const double leftEdge = L.powerRect.x + L.powerRect.w + 2.0;
    const double maxTitleW = std::max(8.0, rightEdge - leftEdge);
    const char* title = "MASTERING SUITE";
    if (measure(cr, font, title, 5.5) > maxTitleW) title = "MASTERING";
    if (measure(cr, font, title, 5.5) > maxTitleW) title = "MASTER";
    const double ts = fitted(cr, font, title, maxTitleW,
                             std::clamp(L.headH * 0.42, 7.5, 11.5), 5.0);
    ++checked;
    if (measure(cr, font, title, ts) > maxTitleW + 0.05) {
      std::printf("  clipped header title '%s' at W=%.0f (max %.1f)\n", title,
                  W, maxTitleW);
      ++problems;
    }
    char buf[160];
    std::snprintf(buf, sizeof(buf),
                  "Jost text-fit audit at width %.0fpx (%d strings)", W,
                  checked);
    check(problems == 0, buf);
  }
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  cairo_font_face_destroy(font);
  FT_Done_Face(face);
  FT_Done_FreeType(lib);
}

void testPaintAndMeters() {
  Shared shared;
  EmbeddedPanel panel;
  FakeBitmap bm(110, 420);
  check(paint(panel, shared, bm) != 0 && bm.nonzero() > 0,
        "list paint produces pixels");
  check(panel.handle(shared, reaper::WM_PAINT, &bm, nullptr) == 0,
        "paint with null DrawInfo is safe");

  // Optional repaint is skipped while nothing changed, then runs when any
  // drawn meter moves (output L/R, comp GR, limiter GR, LUFS, true peak).
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) == 0,
        "optional paint skips unchanged frame");
  shared.outPeakL.store(-6.0f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on output L meter change");
  shared.outPeakR.store(-9.0f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on output R meter change");
  shared.compGr.store(4.0f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on compressor GR change");
  shared.limitGr.store(2.0f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on limiter GR change");
  shared.lufsIntegrated.store(-14.2f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on integrated LUFS change");
  shared.truePeakMax.store(-0.3f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on true-peak change");
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) == 0,
        "optional paint skips again once meters settle");
  shared.truePeakMax.store(-1.1f);
  check(paint(panel, shared, bm, reaper::kDrawInfoPaintOptional) != 0,
        "optional paint repaints on later true-peak change");

  FakeBitmap gbm(240, 600);
  check(paint(panel, shared, gbm) != 0 && gbm.nonzero() > 0,
        "grid paint produces pixels");

  // Faceplate palette copied from src/ui/panel.cpp's kSkin.
  const Skin& skin = masteringSkin();
  check(std::fabs(skin.bodyTop.r - 0.22) < 1e-9 &&
            std::fabs(skin.bodyTop.g - 0.27) < 1e-9 &&
            std::fabs(skin.bodyTop.b - 0.36) < 1e-9 &&
            std::fabs(skin.bodyBottom.r - 0.15) < 1e-9 &&
            std::fabs(skin.btnOn.r - 0.19) < 1e-9 &&
            std::fabs(skin.btnOn.g - 0.33) < 1e-9 &&
            std::fabs(skin.btnOn.b - 0.50) < 1e-9 &&
            std::fabs(skin.knobCap.r - 0.76) < 1e-9 && !skin.knurled,
        "embedded skin matches panel.cpp kSkin palette");
}

void clickCell(EmbeddedPanel& panel, Shared& shared, int w, int h,
               const embed::Cell& c) {
  const double x = c.x + c.w * 0.5;
  const double y = c.y + c.h * 0.5;
  mouseMsg(panel, shared, w, h, reaper::WM_LBUTTONDOWN, x, y);
  mouseMsg(panel, shared, w, h, reaper::WM_LBUTTONUP, x, y);
}

void testInteraction(const char* fontDir) {
  const int W = 240;
  const int H = 4000;

  {
    Shared shared;
    EmbeddedPanel panel;
    panel.setResourceDir(fontDir);
    FakeBitmap bm(W, H);
    paint(panel, shared, bm);
    const embed::Layout& L = panel.layout();

    const embed::Cell* eq = findPill(L, P_EQ_ON);
    check(eq != nullptr, "EQ pill exists");
    if (eq) {
      clickCell(panel, shared, W, H, *eq);
      check(shared.get(P_EQ_ON) == 0.0, "eq pill toggles off");
      check(shared.isDirty(P_EQ_ON), "pill toggle marks param dirty");
    }
    const embed::Cell* autoGain = findPill(L, P_COMP_AUTO);
    check(autoGain != nullptr, "compressor auto-gain pill exists");
    if (autoGain) {
      clickCell(panel, shared, W, H, *autoGain);
      check(shared.get(P_COMP_AUTO) == 1.0, "auto-gain pill toggles on");
    }
    const embed::Cell* model = findPill(L, P_COLOR_MODEL, 3);
    check(model != nullptr, "Tape color model pill exists");
    if (model) {
      clickCell(panel, shared, W, H, *model);
      check(shared.get(P_COLOR_MODEL) == 3.0,
            "color model direct-choice pill selects Tape");
    }
    const embed::Cell* clip = findPill(L, P_COLOR_CLIP, 2);
    check(clip != nullptr, "Hard clip pill exists");
    if (clip) {
      clickCell(panel, shared, W, H, *clip);
      check(shared.get(P_COLOR_CLIP) == 2.0,
            "colored clip direct-choice pill selects Hard");
    }
    const embed::Cell* target = findPill(L, P_TARGET);
    check(target != nullptr, "loudness target cycle pill exists");
    if (target) {
      const double before = shared.get(P_TARGET);
      clickCell(panel, shared, W, H, *target);
      check(shared.get(P_TARGET) == before + 1.0,
            "cycling pill advances loudness target");
      check(embed_detail::pillLabel(*target, shared) == "TGT -16",
            "cycling pill shows label + value_text target label");
    }
  }

  {
    Shared shared;
    EmbeddedPanel panel;
    FakeBitmap bm(W, H);
    paint(panel, shared, bm);
    const embed::Layout& L = panel.layout();
    const embed::Cell* knob = findKnob(L, P_INPUT);
    check(knob != nullptr, "Input knob exists");
    if (knob) {
      const double before = shared.get(P_INPUT);
      const double x = knob->x + knob->w * 0.5;
      const double y = knob->y + knob->h * 0.5;
      mouseMsg(panel, shared, W, H, reaper::WM_LBUTTONDOWN, x, y);
      mouseMsg(panel, shared, W, H, reaper::WM_MOUSEMOVE, x, y - 20.0);
      mouseMsg(panel, shared, W, H, reaper::WM_LBUTTONUP, x, y - 20.0);
      check(shared.get(P_INPUT) > before + 0.05,
            "dragging a knob changes its parameter");
      check(shared.isDirty(P_INPUT), "knob drag marks param dirty");
      check(shared.anyDirty(), "knob drag sets shared.anyDirty()");
      check(!panel.consumeOpenUi(), "knob drag does not open editor");
    }
  }

  {
    Shared shared;
    EmbeddedPanel panel;
    FakeBitmap bm(W, H);
    paint(panel, shared, bm);
    const embed::Layout& L = panel.layout();
    const embed::Cell* fader = findFader(L, P_OUTPUT);
    check(fader != nullptr, "Output fader exists");
    if (fader) {
      const double x = fader->x + fader->w * 0.62;
      mouseMsg(panel, shared, W, H, reaper::WM_LBUTTONDOWN, x,
               fader->y + fader->h * 0.2);
      check(shared.get(P_OUTPUT) > 0.7,
            "fader click near top raises output");
      mouseMsg(panel, shared, W, H, reaper::WM_MOUSEMOVE, x,
               fader->y + fader->h * 0.8);
      check(shared.get(P_OUTPUT) < 0.3,
            "fader drag down lowers output");
      mouseMsg(panel, shared, W, H, reaper::WM_LBUTTONUP, x,
               fader->y + fader->h * 0.8);
      check(shared.isDirty(P_OUTPUT), "fader drag marks param dirty");
    }
  }

  {
    // Wheel scrolls in list mode.
    Shared shared;
    EmbeddedPanel panel;
    FakeBitmap bm(100, 200);
    paint(panel, shared, bm);
    check(panel.scrollOffset() == 0.0, "list starts at top");
    const auto r1 =
        mouseMsg(panel, shared, 100, 200, reaper::WM_MOUSEWHEEL, 50, 100, -120);
    check(r1 != 0 && panel.scrollOffset() > 0.0,
          "wheel scrolls list mode strip");
    const double after = panel.scrollOffset();
    mouseMsg(panel, shared, 100, 200, reaper::WM_MOUSEWHEEL, 50, 100, 120);
    check(panel.scrollOffset() < after, "reverse wheel scrolls list back");
  }

  {
    // Wheel adjusts knobs in grid mode; scrollbar/outside area scrolls.
    Shared shared;
    EmbeddedPanel panel;
    FakeBitmap bm(W, 300);
    paint(panel, shared, bm);
    const embed::Layout& L = panel.layout();
    const embed::Cell* knob = findKnob(L, P_INPUT);
    check(knob != nullptr, "Comp/grid Input knob exists");
    if (knob) {
      const double before = shared.get(P_INPUT);
      mouseMsg(panel, shared, W, 300, reaper::WM_MOUSEWHEEL,
               knob->x + knob->w * 0.5, knob->y + knob->h * 0.5, 120);
      check(shared.get(P_INPUT) < before,
            "wheel over grid knob adjusts parameter");
      check(shared.isDirty(P_INPUT), "wheel adjust marks param dirty");
    }
    Shared scrollShared;
    EmbeddedPanel scrollPanel;
    FakeBitmap sbm(W, 300);
    paint(scrollPanel, scrollShared, sbm);
    const double trackX = W - std::clamp(W * 0.10, 8.0, 12.0) - 2.0;
    mouseMsg(scrollPanel, scrollShared, W, 300, reaper::WM_MOUSEWHEEL,
             trackX, 100, -120);
    check(scrollPanel.scrollOffset() > 0.0,
          "wheel over scrollbar scrolls grid strip");
  }

  {
    // Double click anywhere opens the floating editor.
    Shared shared;
    EmbeddedPanel panel;
    FakeBitmap bm(160, 500);
    paint(panel, shared, bm);
    check(!panel.consumeOpenUi(), "open request starts clear");
    mouseMsg(panel, shared, 160, 500, reaper::WM_LBUTTONDBLCLK, 80, 200);
    check(panel.consumeOpenUi(), "WM_LBUTTONDBLCLK requests floating editor");
    check(!panel.consumeOpenUi(), "open request is consumed once");
    std::this_thread::sleep_for(std::chrono::milliseconds(520));
    mouseMsg(panel, shared, 160, 500, reaper::WM_LBUTTONDOWN, 80, 200);
    mouseMsg(panel, shared, 160, 500, reaper::WM_LBUTTONDOWN, 80, 200);
    check(panel.consumeOpenUi(), "second rapid click requests floating editor");
  }

  {
    // Power button toggles and formatting follows value_text.hpp.
    Shared shared;
    EmbeddedPanel panel;
    FakeBitmap bm(W, H);
    paint(panel, shared, bm);
    const embed::Rect& pr = panel.layout().powerRect;
    mouseMsg(panel, shared, W, H, reaper::WM_LBUTTONDOWN,
             pr.x + pr.w * 0.5, pr.y + pr.h * 0.5);
    check(shared.get(P_ENABLED) == 0.0, "header power toggles");
    check(shared.isDirty(P_ENABLED), "header power marks param dirty");
    check(embed_detail::formatEmbeddedValue(shared, P_EQ_LOW_GAIN, 0.5) ==
              formatParamValue(P_EQ_LOW_GAIN, 0.5),
          "embedded values use mastering::formatParamValue");
    check(embed_detail::formatEmbeddedValue(shared, P_LIMIT_CEILING, 0.95) ==
              "-0.3 dB",
          "ceiling value uses value_text dB mapping");
    check(embed_detail::formatEmbeddedValue(shared, P_WIDTH, 0.5) == "100%",
          "width value uses value_text percentage mapping");
  }
}

void testClap(const char* path) {
  if (!path || !*path) {
    check(false, "CLAP bundle path supplied");
    return;
  }
  void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    std::printf("dlopen error: %s\n", dlerror());
  }
  check(lib != nullptr, "dlopen built MasteringSuite.clap");
  if (!lib) return;
  auto* entry =
      static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
  check(entry != nullptr && entry->init != nullptr &&
            entry->get_factory != nullptr,
        "clap_entry exported");
  if (!entry) {
    dlclose(lib);
    return;
  }
  check(entry->init(path), "clap_entry.init");
  const auto* factory = static_cast<const clap_plugin_factory_t*>(
      entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  check(factory != nullptr && factory->create_plugin != nullptr,
        "CLAP plugin factory available");

  struct HostState {
    int processRequests = 0;
  } state;
  clap_host_t host{};
  host.clap_version = CLAP_VERSION;
  host.host_data = &state;
  host.name = "mastering-embedded-test";
  host.vendor = "test";
  host.url = "https://example.invalid";
  host.version = "1";
  host.get_extension = [](const clap_host_t*, const char*) -> const void* {
    return nullptr;
  };
  host.request_restart = [](const clap_host_t*) {};
  host.request_process = [](const clap_host_t* h) {
    static_cast<HostState*>(h->host_data)->processRequests++;
  };
  host.request_callback = [](const clap_host_t*) {};

  clap_plugin_t* plugin = nullptr;
  if (factory) {
    plugin = const_cast<clap_plugin_t*>(factory->create_plugin(
        factory, &host, "com.tylorismusic.masteringsuite"));
  }
  check(plugin != nullptr, "Mastering Suite plugin created");
  if (!plugin) {
    entry->deinit();
    dlclose(lib);
    return;
  }
  check(plugin->init(plugin), "plugin init");
  auto* embed = static_cast<const reaper::EmbedUI*>(
      plugin->get_extension(plugin, reaper::kExtensionId));
  check(embed != nullptr && embed->inline_editor != nullptr,
        "cockos.reaper_embedui extension exposed");
  if (embed) {
    check(embed->inline_editor(plugin, reaper::WM_IS_SUPPORTED, nullptr,
                               nullptr) != 0,
          "WM_IS_SUPPORTED supported");
    check(embed->inline_editor(plugin, reaper::WM_NOBORDER, nullptr,
                               nullptr) != 0,
          "WM_NOBORDER accepted");
    reaper::SizeHints hints{};
    hints.flags = 2;  // MCP
    check(embed->inline_editor(plugin, reaper::WM_GETMINMAXINFO, nullptr,
                               &hints) != 0 &&
              hints.min_width > 0 && hints.max_width >= hints.min_width &&
              hints.min_height > 0 && hints.max_height >= hints.min_height &&
              hints.preferred_aspect > 0,
          "WM_GETMINMAXINFO returns usable strip hints");

    FakeBitmap bm(160, 480);
    reaper::DrawInfo info = makeInfo(160, 480, 0, 0);
    check(embed->inline_editor(plugin, reaper::WM_PAINT, &bm, &info) != 0 &&
              bm.nonzero() > 0,
          "WM_PAINT renders embedded strip pixels");
    FakeBitmap lbm(100, 320);
    reaper::DrawInfo linfo = makeInfo(100, 320, 0, 0);
    check(embed->inline_editor(plugin, reaper::WM_PAINT, &lbm, &linfo) != 0 &&
              lbm.nonzero() > 0,
          "WM_PAINT renders list mode pixels");

    // A mouse edit through the extension marks shared params dirty and asks
    // the host to process so automation/host state picks up the change.
    const embed::Layout L = embed::buildLayout(160.0, 480.0);
    const embed::Cell* pill = findPill(L, P_EQ_ON);
    if (pill) {
      const int cx = static_cast<int>(std::lround(pill->x + pill->w * 0.5));
      const int cy = static_cast<int>(std::lround(pill->y + pill->h * 0.5));
      reaper::DrawInfo down = makeInfo(160, 480, cx, cy);
      reaper::DrawInfo up = makeInfo(160, 480, cx, cy);
      embed->inline_editor(plugin, reaper::WM_LBUTTONDOWN, nullptr, &down);
      embed->inline_editor(plugin, reaper::WM_LBUTTONUP, nullptr, &up);
      check(state.processRequests > 0,
            "mouse edit requests host process via clap_host.request_process");
    } else {
      check(false, "EQ pill found in extension layout");
    }
  }
  plugin->destroy(plugin);
  entry->deinit();
  dlclose(lib);
}

} // namespace

int main(int argc, char** argv) {
  const char* bundle = argc > 1 ? argv[1] : nullptr;
  const char* fontPath = argc > 2 ? argv[2] : nullptr;
  std::string fontDir;
  if (fontPath) {
    fontDir = fontPath;
    const size_t slash = fontDir.rfind('/');
    fontDir = slash == std::string::npos ? std::string(".")
                                         : fontDir.substr(0, slash);
  }
  testLayouts();
  testTextFitAudit(fontPath);
  testPaintAndMeters();
  testInteraction(fontDir.c_str());
  if (bundle) {
    testClap(bundle);
  }
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
