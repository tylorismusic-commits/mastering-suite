// Mastering Suite — REAPER TCP/MCP embedded Master Channel strip
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Mixer-strip view for Mastering Suite: the fixed-order mastering chain in
// signal order with the live output fader and a master-bus meter area
// (output L/R, compressor GR, limiter GR, integrated LUFS and true peak).
// Shares the faceplate, knobs, pills, fader and value language of the main
// Mastering Suite panel (src/ui/panel.cpp and src/value_text.hpp).
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <cairo.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "clap/embedded_layout.hpp"
#include "clap/reaper_embed.hpp"
#include "params.hpp"
#include "value_text.hpp"

namespace mastering {

namespace embed_detail {

struct Rgb {
  double r = 0.0, g = 0.0, b = 0.0;
};

// Copied from src/ui/panel.cpp's kSkin so the MCP strip matches the main
// Mastering Suite faceplate and palette.
struct Skin {
  Rgb bodyTop, bodyBottom;
  Rgb legend, legendDim;
  Rgb headerBg;
  Rgb tabOff, tabOn, tabTextOff, tabTextOn;
  Rgb meterFrame, meterFace, meterNeedle, meterScale;
  Rgb knobCap, knobCapEdge, knobSkirt, knobIndicator;
  bool knurled;
  Rgb btnOff, btnOn, btnText, btnTextOn;
  Rgb screw;
};

inline const Skin& masteringSkin() {
  static const Skin kSkin = {
      {0.22, 0.27, 0.36}, {0.15, 0.19, 0.27},
      {0.92, 0.93, 0.91}, {0.64, 0.68, 0.72},
      {0.11, 0.14, 0.20},
      {0.20, 0.24, 0.31}, {0.19, 0.33, 0.50}, {0.72, 0.78, 0.86},
      {0.96, 0.97, 0.98},
      {0.10, 0.13, 0.18}, {0.73, 0.73, 0.70}, {0.12, 0.12, 0.12},
      {0.25, 0.25, 0.25},
      {0.76, 0.78, 0.81}, {0.45, 0.48, 0.53}, {0.14, 0.17, 0.22},
      {0.08, 0.09, 0.11},
      false,
      {0.10, 0.11, 0.13}, {0.19, 0.33, 0.50}, {0.72, 0.78, 0.86},
      {0.96, 0.97, 0.98},
      {0.40, 0.42, 0.45}};
  return kSkin;
}

inline Rgb mix(Rgb a, Rgb b, double t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
          a.b + (b.b - a.b) * t};
}

inline void setRgb(cairo_t* cr, Rgb c, double a = 1.0) {
  cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

inline double clamp01(double v) {
  return std::max(0.0, std::min(1.0, v));
}

inline double knobAngle(double f) {
  constexpr double kPi = 3.14159265358979323846;
  return (135.0 + 270.0 * f) * kPi / 180.0;
}

inline void roundRect(cairo_t* cr, double x, double y, double w, double h,
                      double r) {
  constexpr double kPi = 3.14159265358979323846;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -kPi / 2, 0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, kPi / 2);
  cairo_arc(cr, x + r, y + h - r, r, kPi / 2, kPi);
  cairo_arc(cr, x + r, y + r, r, kPi, 3 * kPi / 2);
  cairo_close_path(cr);
}

inline bool isToggleParam(uint32_t p) {
  return p != P_ENABLED && kParamSpecs[p].toggled;
}

inline std::string formatEmbeddedValue(const Shared& /*shared*/, uint32_t p,
                                       double value) {
  return formatParamValue(p, value);
}

inline std::string pillLabel(const embed::Cell& c, const Shared& shared) {
  if (c.value >= 0) {
    return c.label ? c.label : "";
  }
  const ParamSpec& s = kParamSpecs[c.param];
  if (s.toggled) {
    return c.label ? c.label : "";
  }
  const std::string base = c.label ? c.label : "";
  std::string val;
  if (s.labels.count > 0) {
    const int i = std::clamp(
        static_cast<int>(std::lround(shared.get(c.param) - s.min)), 0,
        s.labels.count - 1);
    val = s.labels.names[i];
  } else {
    val = formatParamValue(c.param, shared.get(c.param));
  }
  return base.empty() ? val : base + " " + val;
}

inline bool pillLit(const embed::Cell& c, const Shared& shared) {
  const ParamSpec& s = kParamSpecs[c.param];
  if (c.value >= 0) {
    return std::fabs(shared.get(c.param) - (s.min + c.value)) < 0.5;
  }
  if (isToggleParam(c.param)) {
    return shared.get(c.param) > 0.5;
  }
  if (s.labels.count > 0) {
    return true;
  }
  return false;
}

inline bool cellContains(const embed::Cell& c, double x, double y) {
  return x >= c.x && x <= c.x + c.w && y >= c.y && y <= c.y + c.h &&
         !(c.kind == embed::Kind::Pill && c.h < 4.0);
}

inline double clampRange(double v, double lo, double hi) {
  return std::max(lo, std::min(v, hi));
}

inline double knobLabelFontSize(const embed::Layout& L,
                                const embed::Cell& c) {
  if (L.listMode) {
    const double d = std::max(8.0, std::min(c.h - 8.0, c.w * 0.42));
    return std::clamp(d * 0.28, 6.2, 9.5);
  }
  return std::clamp(std::min(c.w * 0.14, L.knobH * 0.20), 5.0, 9.0);
}

inline double knobDiameter(const embed::Layout& L, const embed::Cell& c) {
  if (L.listMode) {
    return std::max(8.0, std::min(c.h - 8.0, c.w * 0.42));
  }
  const double labelSize = knobLabelFontSize(L, c);
  const double labelSpace = labelSize + 1.5;
  const double availH = std::max(4.0, c.h - labelSpace);
  return std::max(std::min(c.w * 0.68, availH), 6.0);
}

inline double knobLabelMaxWidth(const embed::Layout& L,
                                const embed::Cell& c) {
  if (L.listMode) {
    const double d = knobDiameter(L, c);
    const double tx = c.x + d + 6.0;
    return std::max(8.0, c.x + c.w - tx - 2.0);
  }
  return std::max(4.0, c.w - 2.0);
}

inline double faderValueAt(const embed::Cell& c, double y) {
  const double thumbH = clampRange(c.h * 0.12, 18.0, 36.0);
  const double inset = thumbH * 0.5 + 2.0;
  const double top = c.y + inset;
  const double bottom = c.y + c.h - inset;
  if (bottom <= top) {
    return 0.0;
  }
  return clamp01((bottom - y) / (bottom - top));
}

} // namespace embed_detail

using embed::Cell;
using embed::Kind;
using embed_detail::Rgb;
using embed_detail::Skin;
using embed_detail::cellContains;
using embed_detail::clamp01;
using embed_detail::clampRange;
using embed_detail::faderValueAt;
using embed_detail::formatEmbeddedValue;
using embed_detail::isToggleParam;
using embed_detail::knobAngle;
using embed_detail::knobLabelFontSize;
using embed_detail::knobLabelMaxWidth;
using embed_detail::masteringSkin;
using embed_detail::mix;
using embed_detail::pillLabel;
using embed_detail::pillLit;
using embed_detail::roundRect;
using embed_detail::setRgb;

class EmbeddedPanel {
public:
  EmbeddedPanel() = default;
  ~EmbeddedPanel() { releaseFont(); }
  EmbeddedPanel(const EmbeddedPanel&) = delete;
  EmbeddedPanel& operator=(const EmbeddedPanel&) = delete;

  void setResourceDir(std::string dir) { resourceDir_ = std::move(dir); }

  // Set when the user double-clicks the strip; the CLAP wrapper asks the host
  // to open the full editor in floating mode.
  bool consumeOpenUi() {
    const bool v = openRequested_;
    openRequested_ = false;
    return v;
  }

  const embed::Layout& layout() const { return cellsLayout_; }
  double scrollOffset() const { return scrollY_; }

  void reset() {
    cellsLayout_.width = 0.0;
    cellsLayout_.height = 0.0;
    viewW_ = 0.0;
    viewH_ = 0.0;
    scrollY_ = 0.0;
    scrollDrag_ = false;
    dragParam_ = -1;
    dragFader_ = false;
    dragCell_ = -1;
    openRequested_ = false;
    lastDownValid_ = false;
    cacheValid_ = false;
  }

  reaper::INT_PTR handle(Shared& shared, int msg, void* p1, void* p2) {
    switch (msg) {
      case reaper::WM_IS_SUPPORTED:
        return 1;
      case reaper::WM_NOBORDER:
        return 1;
      case reaper::WM_CREATE:
        ensureFont();
        return 0;
      case reaper::WM_DESTROY:
        reset();
        releaseFont();
        return 0;
      case reaper::WM_HITTEST:
        return 0;
      case reaper::WM_GETMINMAXINFO:
        return sizeHints(p2);
      case reaper::WM_PAINT:
        return paint(shared, p1, p2);
      case reaper::WM_SETCURSOR:
        return 0;
      default:
        break;
    }
    if (msg >= reaper::WM_MOUSEMOVE && msg <= reaper::WM_MOUSEWHEEL) {
      return mouse(shared, msg, p2);
    }
    return 0;
  }

private:
  void ensureFont() {
    if (font_) {
      return;
    }
    fallbackFont_ = cairo_toy_font_face_create(
        "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    font_ = fallbackFont_;
    FT_Library lib = nullptr;
    if (FT_Init_FreeType(&lib) != 0) {
      return;
    }
    FT_Face face = nullptr;
    const std::string path = resourceDir_ + "/Jost-ExtraBold.ttf";
    if (FT_New_Face(lib, path.c_str(), 0, &face) != 0) {
      FT_Done_FreeType(lib);
      return;
    }
    cairo_font_face_t* cf = cairo_ft_font_face_create_for_ft_face(face, 0);
    ft_ = lib;
    ftFace_ = face;
    font_ = cf;
  }

  void releaseFont() {
    if (font_ && font_ != fallbackFont_) {
      cairo_font_face_destroy(font_);
    }
    if (fallbackFont_) {
      cairo_font_face_destroy(fallbackFont_);
    }
    font_ = nullptr;
    fallbackFont_ = nullptr;
    if (ftFace_) {
      FT_Done_Face(static_cast<FT_Face>(ftFace_));
      ftFace_ = nullptr;
    }
    if (ft_) {
      FT_Done_FreeType(static_cast<FT_Library>(ft_));
      ft_ = nullptr;
    }
  }

  reaper::INT_PTR sizeHints(void* p2) const {
    auto* hints = static_cast<reaper::SizeHints*>(p2);
    if (!hints) {
      return 0;
    }
    // REAPER derives the MCP embedded-slot height from the strip width and
    // the preferred aspect, capped to roughly 2x the strip width.  A tall
    // request gives the strip the most room; keep pixel minimums small so
    // REAPER does not fall back to a one-row slot.
    const int context = hints->flags & 15;
    if (context == 2) {  // MCP
      hints->preferred_aspect = 5461;  // 1:12
      hints->minimum_aspect = 3277;    // 1:20
    } else if (context == 1) {  // TCP
      hints->preferred_aspect = 16384;  // 1:4
      hints->minimum_aspect = 10922;    // 1:6
    } else {
      hints->preferred_aspect = 13107;  // 1:5
      hints->minimum_aspect = 9362;     // 1:7
    }
    hints->min_width = 40;
    hints->min_height = 20;
    hints->max_width = 360;
    hints->max_height = 1400;
    return 1;
  }

  double maxScroll() const {
    return std::max(0.0, cellsLayout_.height - viewH_);
  }

  bool scrollNeeded() const {
    return cellsLayout_.height > viewH_ + 0.5;
  }

  double scrollbarW() const {
    return clampRange(viewW_ * 0.10, 8.0, 12.0);
  }

  embed::Rect scrollTrack() const {
    const double w = scrollbarW();
    return {viewW_ - w - 1.0, 3.0, w, std::max(1.0, viewH_ - 6.0)};
  }

  embed::Rect scrollThumb() const {
    const embed::Rect t = scrollTrack();
    const double total = std::max(cellsLayout_.height, viewH_);
    const double th =
        std::max(24.0, t.h * (viewH_ / std::max(1.0, total)));
    const double maxY = std::max(0.0, t.h - th);
    const double my = maxScroll() > 0.0 ? maxScroll() : 1.0;
    const double ty = t.y + maxY * clamp01(scrollY_ / my);
    return {t.x, ty, t.w, std::min(th, t.h)};
  }

  void syncView(double W, double H) {
    if (viewW_ == W && viewH_ == H && cellsLayout_.width == W) {
      return;
    }
    viewW_ = W;
    viewH_ = H;
    cellsLayout_ = embed::buildLayout(W, H);
    scrollY_ = std::max(0.0, std::min(scrollY_, maxScroll()));
    dragParam_ = -1;
    dragCell_ = -1;
    dragFader_ = false;
    scrollDrag_ = false;
    cacheValid_ = false;
  }

  void drawScrollbar(cairo_t* cr, double W, double H) {
    if (!scrollNeeded()) {
      return;
    }
    const embed::Rect t = scrollTrack();
    const embed::Rect th = scrollThumb();
    roundRect(cr, t.x, t.y, t.w, t.h, t.w * 0.5);
    cairo_set_source_rgba(cr, 0.02, 0.025, 0.040, 0.85);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.10);
    roundRect(cr, t.x + 0.5, t.y + 0.5, t.w - 1.0, t.h - 1.0, t.w * 0.5);
    cairo_stroke(cr);
    roundRect(cr, th.x, th.y, th.w, th.h, th.w * 0.5);
    setRgb(cr, {0.62, 0.67, 0.74}, 0.92);
    cairo_fill(cr);
    (void)W;
    (void)H;
  }

  void text(cairo_t* cr, const std::string& s, double x, double y, double size,
            int align, Rgb col) {
    if (!font_ || s.empty()) {
      return;
    }
    cairo_set_font_face(cr, font_);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, s.c_str(), &ext);
    double tx = x;
    if (align == 1) {
      tx -= ext.width * 0.5 + ext.x_bearing;
    } else if (align == 2) {
      tx -= ext.width + ext.x_bearing;
    }
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    if (m.xx != 0.0 && m.yy != 0.0) {
      const double devX = std::round(m.xx * tx + m.x0);
      const double devY = std::round(m.yy * y + m.y0);
      tx = (devX - m.x0) / m.xx;
      y = (devY - m.y0) / m.yy;
    }
    setRgb(cr, col);
    cairo_move_to(cr, tx, y);
    cairo_show_text(cr, s.c_str());
  }

  double measure(cairo_t* cr, const std::string& s, double size) {
    if (!font_ || s.empty()) {
      return 0.0;
    }
    cairo_set_font_face(cr, font_);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, s.c_str(), &ext);
    return ext.width;
  }

  double fitSize(cairo_t* cr, const std::string& s, double maxW,
                 double start, double minSize) {
    double size = start;
    if (!font_) {
      return size;
    }
    cairo_set_font_face(cr, font_);
    while (size > minSize) {
      cairo_set_font_size(cr, size);
      cairo_text_extents_t ext;
      cairo_text_extents(cr, s.c_str(), &ext);
      if (ext.width <= maxW) {
        break;
      }
      size -= 0.25;
    }
    return std::max(size, minSize);
  }

  void tick(Shared& shared) {
    outL_ = shared.outPeakL.load(std::memory_order_relaxed);
    outR_ = shared.outPeakR.load(std::memory_order_relaxed);
    compGr_ = shared.compGr.load(std::memory_order_relaxed);
    limGr_ = shared.limitGr.load(std::memory_order_relaxed);
    lufsI_ = shared.lufsIntegrated.load(std::memory_order_relaxed);
    truePeakMax_ = shared.truePeakMax.load(std::memory_order_relaxed);
  }

  bool unchanged(const Shared& shared) const {
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      if (shared.get(p) != cachedValues_[p]) {
        return false;
      }
    }
    return outL_ == cachedOutL_ && outR_ == cachedOutR_ &&
           compGr_ == cachedCompGr_ && limGr_ == cachedLimGr_ &&
           lufsI_ == cachedLufsI_ && truePeakMax_ == cachedTruePeakMax_;
  }

  void remember(const Shared& shared) {
    for (uint32_t p = 0; p < P_COUNT; ++p) {
      cachedValues_[p] = shared.get(p);
    }
    cachedOutL_ = outL_;
    cachedOutR_ = outR_;
    cachedCompGr_ = compGr_;
    cachedLimGr_ = limGr_;
    cachedLufsI_ = lufsI_;
    cachedTruePeakMax_ = truePeakMax_;
    cacheValid_ = true;
  }

  reaper::INT_PTR paint(Shared& shared, void* p1, void* p2) {
    auto* bitmap = static_cast<reaper::IBitmap*>(p1);
    auto* info = static_cast<reaper::DrawInfo*>(p2);
    if (!bitmap || !info) {
      return 0;
    }
    const int bw = bitmap->getWidth();
    const int bh = bitmap->getHeight();
    if (bw <= 0 || bh <= 0) {
      return 0;
    }
    ensureFont();
    syncView(static_cast<double>(bw), static_cast<double>(bh));
    tick(shared);
    const bool optional =
        (info->flags & reaper::kDrawInfoPaintOptional) != 0;
    if (optional && cacheValid_ && unchanged(shared)) {
      return 0;
    }

    std::vector<uint32_t> pixels(static_cast<size_t>(bw) * bh, 0xff000000u);
    cairo_surface_t* surface = cairo_image_surface_create_for_data(
        reinterpret_cast<unsigned char*>(pixels.data()), CAIRO_FORMAT_ARGB32,
        bw, bh, bw * 4);
    if (!surface || cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
      if (surface) {
        cairo_surface_destroy(surface);
      }
      return 0;
    }
    cairo_t* cr = cairo_create(surface);
    if (!cr) {
      cairo_surface_destroy(surface);
      return 0;
    }
    drawView(cr, shared);

    unsigned int* bits = bitmap->getBits();
    if (!bits) {
      cairo_destroy(cr);
      cairo_surface_destroy(surface);
      return 0;
    }
    const int rowSpan = bitmap->getRowSpan();
    const bool flipped = bitmap->isFlipped();
    for (int y = 0; y < bh; ++y) {
      const int src = flipped ? (bh - 1 - y) : y;
      std::memcpy(bits + static_cast<size_t>(y) * rowSpan,
                  pixels.data() + static_cast<size_t>(src) * bw,
                  static_cast<size_t>(bw) * sizeof(uint32_t));
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    remember(shared);
    return 1;
  }

  // -------------------------------------------------------------------------
  // Painting
  // -------------------------------------------------------------------------
  void drawView(cairo_t* cr, const Shared& shared) {
    cairo_save(cr);
    cairo_rectangle(cr, 0.0, 0.0, viewW_, viewH_);
    cairo_clip(cr);
    cairo_translate(cr, 0.0, -scrollY_);
    drawContent(cr, shared);
    cairo_restore(cr);
    drawScrollbar(cr, viewW_, viewH_);
    if (dragParam_ >= 0 && dragParam_ < static_cast<int>(P_COUNT)) {
      drawValueBubble(cr, static_cast<uint32_t>(dragParam_), shared, viewW_);
    }
  }

  void drawContent(cairo_t* cr, const Shared& shared) {
    const auto& L = cellsLayout_;
    const double W = L.width;
    const double H = L.height;
    const Skin& skin = masteringSkin();

    cairo_pattern_t* bg = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(bg, 0.0, skin.bodyTop.r, skin.bodyTop.g,
                                     skin.bodyTop.b);
    cairo_pattern_add_color_stop_rgb(bg, 1.0, skin.bodyBottom.r,
                                     skin.bodyBottom.g, skin.bodyBottom.b);
    cairo_set_source(cr, bg);
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_fill(cr);
    cairo_pattern_destroy(bg);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.07);
    cairo_rectangle(cr, 0.5, 0.5, W - 1.0, H - 1.0);
    cairo_stroke(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
    cairo_rectangle(cr, 1.0, 1.0, W - 2.0, H - 2.0);
    cairo_stroke(cr);

    drawHeader(cr, shared, skin);

    for (const auto& s : L.sections) {
      roundRect(cr, s.x, s.y, s.w, s.h, 4);
      setRgb(cr, mix(skin.tabOff, skin.bodyBottom, 0.35));
      cairo_fill(cr);
      cairo_set_line_width(cr, 1.0);
      cairo_set_source_rgba(cr, 0.02, 0.02, 0.025, 0.85);
      roundRect(cr, s.x + 0.5, s.y + 0.5, s.w - 1.0, s.h - 1.0, 4);
      cairo_stroke(cr);
      const double hfs = std::clamp(W * 0.052, 7.5, 10.5);
      const double tfs =
          fitSize(cr, s.title, std::max(4.0, s.w - 10.0), hfs, 5.0);
      text(cr, s.title, s.x + 5.0, s.y + tfs + 1.5, tfs, 0, skin.legendDim);
      cairo_set_source_rgba(cr, skin.legend.r, skin.legend.g, skin.legend.b,
                            0.11);
      cairo_move_to(cr, s.x + 5.0, s.y + L.secHeadH - 1.0);
      cairo_line_to(cr, s.x + s.w - 5.0, s.y + L.secHeadH - 1.0);
      cairo_stroke(cr);
    }

    for (const auto& c : L.cells) {
      if (c.kind == Kind::Knob) {
        drawKnob(cr, c, shared, skin);
      } else if (c.kind == Kind::Pill) {
        drawPillCell(cr, c, shared, skin);
      } else if (c.kind == Kind::Fader) {
        drawFader(cr, c, shared, skin);
      }
    }
    drawMeters(cr, L.meterRect, shared, skin);
  }

  void drawHeader(cairo_t* cr, const Shared& shared, const Skin& skin) {
    const auto& L = cellsLayout_;
    const double W = L.width;
    const double top = L.headY * 0.5;
    const double barH = L.headY + L.headH + L.headY * 0.5;
    cairo_pattern_t* bar = cairo_pattern_create_linear(0, top, 0, barH);
    cairo_pattern_add_color_stop_rgb(bar, 0.0, skin.headerBg.r * 1.35,
                                     skin.headerBg.g * 1.35,
                                     skin.headerBg.b * 1.35);
    const Rgb barLo = mix(skin.headerBg, {0, 0, 0}, 0.75);
    cairo_pattern_add_color_stop_rgb(bar, 1.0, barLo.r, barLo.g, barLo.b);
    cairo_rectangle(cr, 0, top, W, barH - top);
    cairo_set_source(cr, bar);
    cairo_fill(cr);
    cairo_pattern_destroy(bar);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.08);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, 0, top + 0.5);
    cairo_line_to(cr, W, top + 0.5);
    cairo_stroke(cr);
    setRgb(cr, skin.btnOn, 0.85);
    cairo_rectangle(cr, 0, barH - 1.5, W, 1.5);
    cairo_fill(cr);

    const bool on = shared.get(P_ENABLED) > 0.5;
    const double pcx = L.powerRect.x + L.powerRect.w * 0.5;
    const double pcy = L.powerRect.y + L.powerRect.h * 0.5;
    const double pr = std::min(L.headH * 0.31, 9.5);
    constexpr double kPi = 3.14159265358979323846;
    cairo_arc(cr, pcx, pcy, pr, 0, 2 * kPi);
    setRgb(cr, {0.10, 0.11, 0.13});
    cairo_fill(cr);
    cairo_arc(cr, pcx, pcy, pr - 1.3, 0, 2 * kPi);
    setRgb(cr, on ? skin.btnOn : Rgb{0.42, 0.41, 0.39});
    cairo_set_line_width(cr, 1.8);
    cairo_new_path(cr);
    cairo_arc(cr, pcx, pcy, pr * 0.52, -kPi / 2 + 0.6,
              -kPi / 2 + 2 * kPi - 0.6);
    cairo_stroke(cr);
    cairo_move_to(cr, pcx, pcy - pr * 0.66);
    cairo_line_to(cr, pcx, pcy - 0.5);
    cairo_stroke(cr);

    const double rightEdge = embed::hasBus() ? L.busRect.x - 3.0
                                             : L.innerX + L.innerW - 1.0;
    const double leftEdge = L.powerRect.x + L.powerRect.w + 2.0;
    const double maxTitleW = std::max(8.0, rightEdge - leftEdge);
    if (maxTitleW >= 16.0) {
      const char* title = "MASTERING SUITE";
      if (measure(cr, title, 5.5) > maxTitleW) title = "MASTERING";
      if (measure(cr, title, 5.5) > maxTitleW) title = "MASTER";
      const double titleSize =
          fitSize(cr, title, maxTitleW,
                  std::clamp(L.headH * 0.42, 7.5, 11.5), 5.0);
      text(cr, title, (leftEdge + rightEdge) * 0.5,
           L.headY + L.headH * 0.5 + titleSize * 0.35, titleSize, 1,
           skin.legend);
    }

    if (embed::hasBus()) {
      const embed::Rect& b = L.busRect;
      const bool busOn = false;
      roundRect(cr, b.x, b.y, b.w, b.h, 4.0);
      setRgb(cr, busOn ? skin.btnOn : skin.btnOff);
      cairo_fill(cr);
      cairo_set_line_width(cr, 1.0);
      setRgb(cr, {0.04, 0.05, 0.07}, 0.95);
      roundRect(cr, b.x + 0.5, b.y + 0.5, b.w - 1.0, b.h - 1.0, 4.0);
      cairo_stroke(cr);
      const double fs = fitSize(cr, "BUS", std::max(1.0, b.w - 4.0),
                                std::clamp(b.h * 0.48, 6.0, 10.0), 5.0);
      text(cr, "BUS", b.x + b.w * 0.5, b.y + b.h * 0.5 + fs * 0.36, fs, 1,
           busOn ? skin.btnTextOn : skin.btnText);
    }
  }

  void drawKnob(cairo_t* cr, const Cell& c, const Shared& shared,
                const Skin& skin) {
    const auto& L = cellsLayout_;
    const ParamSpec& spec = kParamSpecs[c.param];
    const double value = shared.get(c.param);

    const bool list = L.listMode;
    double d = 0.0, cx = 0.0, cy = 0.0, labelSize = 0.0;
    if (list) {
      d = embed_detail::knobDiameter(L, c);
      const double r0 = d * 0.5;
      cx = c.x + r0 + 3.0;
      cy = c.y + c.h * 0.5;
      labelSize = knobLabelFontSize(L, c);
    } else {
      labelSize = knobLabelFontSize(L, c);
      const double labelSpace = labelSize + 1.5;
      const double availH = std::max(4.0, c.h - labelSpace);
      d = std::min(c.w * 0.68, availH);
      d = std::max(d, 6.0);
      cx = c.x + c.w * 0.5;
      cy = c.y + d * 0.5 + std::max(0.0, (availH - d) * 0.5);
    }
    const double r = d * 0.5;
    const double span = spec.max - spec.min;
    const double frac =
        span > 0.0
            ? clamp01((std::min(value, spec.max) - spec.min) / span)
            : 0.0;
    constexpr double kPi = 3.14159265358979323846;
    const Rgb accentCol = skin.btnOn;

    // Outer range track.
    cairo_new_path(cr);
    cairo_set_line_width(cr, std::max(1.4, r * 0.11));
    cairo_set_source_rgba(cr, 1, 1, 1, 0.10);
    cairo_arc(cr, cx, cy, r * 1.08, knobAngle(0.0), knobAngle(1.0));
    cairo_stroke(cr);

    // Value arc.
    setRgb(cr, accentCol, 0.95);
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, r * 1.08, knobAngle(0.0), knobAngle(frac));
    cairo_stroke(cr);

    // Knob body and layered cap.
    cairo_new_path(cr);
    cairo_arc(cr, cx + 0.8, cy + 1.2, r * 1.02, 0, 2 * kPi);
    setRgb(cr, {0.0, 0.0, 0.0}, 0.35);
    cairo_fill(cr);
    cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
    setRgb(cr, mix(skin.knobSkirt, {1, 1, 1}, 0.16));
    cairo_fill(cr);
    cairo_arc(cr, cx, cy, r * 0.93, 0, 2 * kPi);
    setRgb(cr, mix(skin.knobSkirt, {0, 0, 0}, 0.30));
    cairo_fill(cr);
    cairo_pattern_t* cap = cairo_pattern_create_radial(
        cx - r * 0.25, cy - r * 0.30, r * 0.05, cx, cy, r * 0.78);
    const Rgb hi = mix(skin.knobCap, {1, 1, 1}, 0.24);
    const Rgb lo = mix(skin.knobCap, skin.knobCapEdge, 0.75);
    cairo_pattern_add_color_stop_rgb(cap, 0.0, hi.r, hi.g, hi.b);
    cairo_pattern_add_color_stop_rgb(cap, 0.75, skin.knobCap.r,
                                     skin.knobCap.g, skin.knobCap.b);
    cairo_pattern_add_color_stop_rgb(cap, 1.0, lo.r, lo.g, lo.b);
    cairo_arc(cr, cx, cy, r * 0.76, 0, 2 * kPi);
    cairo_set_source(cr, cap);
    cairo_fill(cr);
    cairo_pattern_destroy(cap);
    if (skin.knurled && r >= 10.0) {
      cairo_set_line_width(cr, 0.8);
      cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.22);
      const int ticks = 40;
      for (int k = 0; k < ticks; ++k) {
        const double a = k * 2 * kPi / ticks;
        cairo_move_to(cr, cx + std::cos(a) * r * 0.82,
                      cy + std::sin(a) * r * 0.82);
        cairo_line_to(cr, cx + std::cos(a) * r * 0.92,
                      cy + std::sin(a) * r * 0.92);
        cairo_stroke(cr);
      }
    }

    const double a = knobAngle(frac);
    cairo_set_line_width(cr, std::max(1.7, r * 0.14));
    setRgb(cr, skin.knobIndicator);
    cairo_move_to(cr, cx + std::cos(a) * r * 0.18,
                  cy + std::sin(a) * r * 0.18);
    cairo_line_to(cr, cx + std::cos(a) * r * 0.62,
                  cy + std::sin(a) * r * 0.62);
    cairo_stroke(cr);

    const std::string lab = c.label ? c.label : "";
    if (list) {
      const double tx = c.x + d + 6.0;
      const double maxW = std::max(8.0, c.x + c.w - tx - 2.0);
      const double ls = fitSize(cr, lab, maxW, labelSize, 5.0);
      text(cr, lab, tx, c.y + c.h * 0.5 - 1.0, ls, 0, skin.legend);
      const std::string val = formatEmbeddedValue(shared, c.param, value);
      const double vs =
          fitSize(cr, val, maxW, std::max(5.5, labelSize - 0.8), 4.8);
      text(cr, val, tx, c.y + c.h * 0.5 + vs + 1.5, vs, 0, accentCol);
    } else {
      const double maxW = std::max(4.0, c.w - 2.0);
      const double ls = fitSize(cr, lab, maxW, labelSize, 5.0);
      text(cr, lab, cx, c.y + c.h - 1.0, ls, 1, skin.legend);
    }
  }

  void drawPillCell(cairo_t* cr, const Cell& c, const Shared& shared,
                    const Skin& skin) {
    const bool on = pillLit(c, shared);
    const std::string label = pillLabel(c, shared);
    roundRect(cr, c.x, c.y, c.w, c.h, 4.0);
    setRgb(cr, on ? skin.btnOn : skin.btnOff);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.0);
    setRgb(cr, {0.04, 0.05, 0.07}, 0.95);
    roundRect(cr, c.x + 0.5, c.y + 0.5, c.w - 1.0, c.h - 1.0, 4.0);
    cairo_stroke(cr);
    const Rgb textCol = on ? skin.btnTextOn : skin.btnText;
    const double fs =
        fitSize(cr, label, std::max(1.0, c.w - 4.0),
                std::clamp(c.h * 0.48, 6.0, 10.0), 5.0);
    text(cr, label, c.x + c.w * 0.5, c.y + c.h * 0.5 + fs * 0.36, fs, 1,
         textCol);
  }

  void drawFader(cairo_t* cr, const Cell& c, const Shared& shared,
                 const Skin& skin) {
    const Rgb legendDim = skin.legendDim;
    const Rgb accentCol = skin.btnOn;
    const double value = shared.get(c.param);
    const double thumbH = clampRange(c.h * 0.12, 18.0, 36.0);
    const double thumbW = clampRange(c.w * 0.30, 16.0, 36.0);
    const double inset = thumbH * 0.5 + 3.0;
    const double top = c.y + inset;
    const double bottom = c.y + c.h - inset;
    const double cx = c.x + c.w * (c.w >= 120.0 ? 0.56 : 0.62);
    const double trackW = clampRange(c.w * 0.08, 6.0, 10.0);
    const ParamSpec& fs = kParamSpecs[c.param];
    const double span = fs.max - fs.min;
    const double f =
        span > 0.0 ? clamp01((value - fs.min) / span) : clamp01(value);
    const double hy = bottom - f * (bottom - top);

    if (c.h >= 40.0 && c.label) {
      const double lfs = std::clamp(c.w * 0.11, 5.5, 8.5);
      text(cr, c.label, c.x + c.w * 0.5, c.y + 9.0, lfs, 1, skin.legend);
      if (c.w >= 120.0) {
        const std::string val = formatEmbeddedValue(shared, c.param, value);
        text(cr, val, c.x + c.w - 4.0, c.y + 9.0, lfs, 2, legendDim);
      }
    }
    cairo_set_source_rgba(cr, 1, 1, 1, 0.12);
    cairo_set_line_width(cr, 1.0);
    const double sx = c.x + c.w * 0.14;
    cairo_move_to(cr, sx, top);
    cairo_line_to(cr, sx, bottom);
    cairo_stroke(cr);
    for (int i = 0; i <= 8; ++i) {
      const double frac = i / 8.0;
      const double ty = bottom - frac * (bottom - top);
      const double len = (i == 6) ? 5.0 : 3.0;
      cairo_move_to(cr, sx, ty);
      cairo_line_to(cr, sx + len, ty);
      cairo_stroke(cr);
    }

    roundRect(cr, cx - trackW * 0.5, top, trackW, bottom - top, trackW * 0.5);
    setRgb(cr, {0.06, 0.07, 0.09});
    cairo_fill(cr);

    roundRect(cr, cx - thumbW * 0.5, hy - thumbH * 0.5, thumbW, thumbH, 4.0);
    setRgb(cr, accentCol);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.16);
    roundRect(cr, cx - thumbW * 0.5 + 0.5, hy - thumbH * 0.5 + 0.5,
              thumbW - 1.0, thumbH - 1.0, 4.0);
    cairo_stroke(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.35);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, cx - thumbW * 0.28, hy);
    cairo_line_to(cr, cx + thumbW * 0.28, hy);
    cairo_stroke(cr);

    if (c.w >= 58.0) {
      const double fs2 = std::clamp(c.w * 0.10, 5.5, 7.0);
      text(cr, "+12", sx - 2.0, top + fs2 * 0.4, fs2, 2, legendDim);
      text(cr, "0", sx - 2.0, bottom - 0.5 * (bottom - top), fs2, 2,
           legendDim);
      text(cr, "-12", sx - 2.0, bottom + fs2 * 0.2, fs2, 2, legendDim);
    }
  }

  void drawLevelBar(cairo_t* cr, double x, double y, double w, double h,
                    double db, double minDb, double maxDb) {
    roundRect(cr, x, y, w, h, 2.0);
    setRgb(cr, {0.04, 0.05, 0.06});
    cairo_fill(cr);
    const double span = std::max(0.001, maxDb - minDb);
    const double lv = clamp01((db - minDb) / span);
    cairo_save(cr);
    roundRect(cr, x, y, w, h, 2.0);
    cairo_clip(cr);
    auto zone = [&](Rgb colour, double from, double to) {
      if (to <= from) return;
      setRgb(cr, colour, 0.90);
      cairo_rectangle(cr, x, y + h - to * h, w, (to - from) * h + 0.4);
      cairo_fill(cr);
    };
    const double greenTop = clamp01((-12.0 - minDb) / span);
    const double yellowTop = clamp01((-3.0 - minDb) / span);
    zone({0.27, 0.88, 0.42}, 0.0, std::min(lv, greenTop));
    if (lv > greenTop) {
      zone({0.96, 0.82, 0.29}, greenTop, std::min(lv, yellowTop));
      if (lv > yellowTop) zone({1.0, 0.30, 0.24}, yellowTop, lv);
    }
    cairo_restore(cr);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.10);
    roundRect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, 2.0);
    cairo_stroke(cr);
  }

  void drawGrBar(cairo_t* cr, double x, double y, double w, double h,
                 double gr, double maxGr, Rgb colour) {
    roundRect(cr, x, y, w, h, 2.0);
    setRgb(cr, {0.04, 0.05, 0.06});
    cairo_fill(cr);
    const double f = clamp01(gr / std::max(0.001, maxGr));
    if (f > 0.002) {
      cairo_save(cr);
      roundRect(cr, x, y, w, h, 2.0);
      cairo_clip(cr);
      setRgb(cr, colour, 0.92);
      cairo_rectangle(cr, x, y, w, h * f + 0.4);
      cairo_fill(cr);
      cairo_restore(cr);
    }
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.10);
    roundRect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, 2.0);
    cairo_stroke(cr);
  }

  void drawMeters(cairo_t* cr, const embed::Rect& mr, const Shared& shared,
                  const Skin& skin) {
    (void)shared;
    if (mr.w < 8.0 || mr.h < 8.0) return;
    roundRect(cr, mr.x, mr.y, mr.w, mr.h, 3.0);
    setRgb(cr, mix(skin.meterFrame, {0, 0, 0}, 0.30));
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.09);
    roundRect(cr, mr.x + 0.5, mr.y + 0.5, mr.w - 1.0, mr.h - 1.0, 3.0);
    cairo_stroke(cr);

    const double padX = clampRange(mr.w * 0.035, 2.0, 5.0);
    const double readH = clampRange(mr.h * 0.23, 17.0, 24.0);
    const double topPad = clampRange(mr.h * 0.03, 2.0, 4.0);
    const double barsTop = mr.y + topPad;
    const double barsBottom = mr.y + mr.h - readH - 2.0;
    const double barsH = std::max(6.0, barsBottom - barsTop);
    const double gap = clampRange(mr.w * 0.018, 1.0, 3.0);
    const double totalW = std::max(4.0, mr.w - 2.0 * padX);
    const double barW = std::max(2.0, (totalW - 3.0 * gap) / 4.0);
    const double x0 = mr.x + padX;

    // Output L/R level bars (-60..+3 dB), then compressor and limiter GR.
    drawLevelBar(cr, x0, barsTop, barW, barsH, outL_, -60.0, 3.0);
    drawLevelBar(cr, x0 + (barW + gap), barsTop, barW, barsH, outR_, -60.0,
                 3.0);
    drawGrBar(cr, x0 + 2.0 * (barW + gap), barsTop, barW, barsH, compGr_, 24.0,
              {0.92, 0.58, 0.22});
    drawGrBar(cr, x0 + 3.0 * (barW + gap), barsTop, barW, barsH, limGr_, 12.0,
              {0.85, 0.30, 0.24});

    // Subtle group labels at the top of the meter strip when there is room.
    if (mr.w >= 150.0 && barsH >= 60.0) {
      const double lfs = 5.5;
      text(cr, "L", x0 + barW * 0.5, barsTop + lfs, lfs, 1, skin.legendDim);
      text(cr, "R", x0 + (barW + gap) + barW * 0.5, barsTop + lfs, lfs, 1,
           skin.legendDim);
      text(cr, "C", x0 + 2.0 * (barW + gap) + barW * 0.5, barsTop + lfs, lfs,
           1, skin.legendDim);
      text(cr, "L", x0 + 3.0 * (barW + gap) + barW * 0.5, barsTop + lfs, lfs,
           1, skin.legendDim);
    }

    char buf[64];
    std::snprintf(buf, sizeof(buf), "LUFS %.1f", lufsI_);
    const std::string l1 = buf;
    const char* tpPrefix = mr.w >= 110.0 ? "TRUE PK" : "TP";
    std::snprintf(buf, sizeof(buf), "%s %.1f", tpPrefix, truePeakMax_);
    const std::string l2 = buf;

    const double maxW = std::max(4.0, mr.w - 2.0 * padX);
    const double start = clampRange(mr.w * 0.16, 6.0, 9.5);
    const double ls1 = fitSize(cr, l1, maxW, start, 4.5);
    const double y1 = barsBottom + 2.0 + ls1;
    text(cr, l1, x0, y1, ls1, 0, skin.legend);
    const double ls2 = fitSize(cr, l2, maxW, start, 4.5);
    const double y2 = std::min(mr.y + mr.h - 1.5, y1 + 1.5 + ls2);
    text(cr, l2, x0, y2, ls2, 0, skin.legendDim);
  }

  void drawValueBubble(cairo_t* cr, uint32_t param, const Shared& shared,
                       double viewW) {
    const std::string s = formatEmbeddedValue(shared, param, shared.get(param));
    const double fs = 9.0;
    const double maxTextW = std::max(20.0, viewW - 20.0);
    const double fit = fitSize(cr, s, maxTextW, fs, 5.0);
    const double w = std::min(viewW - 4.0, std::max(34.0, measure(cr, s, fit) + 14.0));
    const double h = 19.0;
    const double x = (viewW - w) * 0.5;
    const double y = 4.0;
    roundRect(cr, x, y, w, h, 5.0);
    cairo_set_source_rgba(cr, 0.09, 0.11, 0.15, 0.97);
    cairo_fill(cr);
    setRgb(cr, masteringSkin().btnOn, 0.95);
    cairo_set_line_width(cr, 1.0);
    roundRect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, 5.0);
    cairo_stroke(cr);
    text(cr, s, x + w * 0.5, y + h * 0.5 + fit * 0.35, fit, 1,
         {0.96, 0.97, 0.98});
  }

  // -------------------------------------------------------------------------
  // Interaction
  // -------------------------------------------------------------------------
  reaper::INT_PTR mouse(Shared& shared, int msg, void* p2) {
    auto* info = static_cast<reaper::DrawInfo*>(p2);
    if (!info || info->width <= 0 || info->height <= 0) {
      return 0;
    }
    ensureFont();
    const double W = static_cast<double>(info->width);
    const double H = static_cast<double>(info->height);
    syncView(W, H);
    const double mx = static_cast<double>(info->mouse_x);
    const double my = static_cast<double>(info->mouse_y);
    cacheValid_ = false;

    // Detect the second click ourselves as well as accepting REAPER's
    // WM_LBUTTONDBLCLK: embedded views can receive two plain button-downs.
    // Any double-click anywhere on the strip asks the host to open the full
    // editor window in floating mode.
    if (msg == reaper::WM_LBUTTONDOWN || msg == reaper::WM_LBUTTONDBLCLK) {
      const auto now = std::chrono::steady_clock::now();
      const bool dblMsg = msg == reaper::WM_LBUTTONDBLCLK;
      const bool second =
          !dblMsg && lastDownValid_ &&
          now - lastDownTime_ < std::chrono::milliseconds(500) &&
          std::fabs(mx - lastDownX_) <= 7.0 &&
          std::fabs(my - lastDownY_) <= 7.0;
      lastDownTime_ = now;
      lastDownX_ = mx;
      lastDownY_ = my;
      lastDownValid_ = true;
      if (dblMsg || second) {
        openRequested_ = true;
        dragParam_ = -1;
        dragCell_ = -1;
        dragFader_ = false;
        scrollDrag_ = false;
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
    }

    if (msg == reaper::WM_MOUSEMOVE) {
      if (scrollDrag_) {
        const embed::Rect t = scrollTrack();
        const double span = std::max(12.0, t.h * 0.80);
        scrollY_ = std::max(
            0.0, std::min(maxScroll(),
                          scrollDragStartScroll_ +
                              (my - scrollDragStartY_) * maxScroll() / span));
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
      if (dragParam_ < 0 || dragCell_ < 0 ||
          dragCell_ >= static_cast<int>(cellsLayout_.cells.size())) {
        return 0;
      }
      updateDrag(shared, my + scrollY_);
      return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
    }
    if (msg == reaper::WM_LBUTTONDOWN || msg == reaper::WM_LBUTTONDBLCLK) {
      if (scrollNeeded()) {
        const embed::Rect t = scrollTrack();
        const embed::Rect th = scrollThumb();
        if (my >= t.y && my <= t.y + t.h && mx >= t.x - 3.0 &&
            mx <= viewW_) {
          if (my >= th.y && my <= th.y + th.h) {
            scrollDrag_ = true;
            scrollDragStartY_ = my;
            scrollDragStartScroll_ = scrollY_;
          } else {
            const double travel = std::max(1.0, t.h - th.h);
            const double f = clamp01((my - t.y - th.h * 0.5) / travel);
            scrollY_ = f * maxScroll();
          }
          return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
        }
      }
      const bool handled = mouseDown(shared, mx, my + scrollY_);
      return handled ? static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE)
                     : 0;
    }
    if (msg == reaper::WM_LBUTTONUP) {
      if (scrollDrag_ || dragParam_ >= 0) {
        scrollDrag_ = false;
        dragParam_ = -1;
        dragCell_ = -1;
        dragFader_ = false;
        return static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE);
      }
      return 0;
    }
    if (msg == reaper::WM_MOUSEWHEEL) {
      const double steps = info->mousewheel_amt / 120.0;
      if (steps == 0.0) {
        return 0;
      }
      return wheel(shared, mx, my + scrollY_, steps)
                 ? static_cast<reaper::INT_PTR>(reaper::RETNOTIFY_INVALIDATE)
                 : 0;
    }
    return 0;
  }

  bool mouseDown(Shared& shared, double x, double y) {
    const auto& L = cellsLayout_;
    if (pointIn(L.powerRect, x, y)) {
      shared.set(P_ENABLED, shared.get(P_ENABLED) > 0.5 ? 0.0 : 1.0);
      return true;
    }
    for (int i = static_cast<int>(L.cells.size()) - 1; i >= 0; --i) {
      const Cell& c = L.cells[static_cast<size_t>(i)];
      if (!cellContains(c, x, y)) {
        continue;
      }
      if (c.kind == Kind::Readout) {
        continue;
      }
      if (c.kind == Kind::Pill) {
        if (c.value >= 0) {
          const ParamSpec& spec = kParamSpecs[c.param];
          shared.set(c.param, spec.min + c.value);
        } else if (isToggleParam(c.param)) {
          shared.set(c.param, shared.get(c.param) > 0.5 ? 0.0 : 1.0);
        } else {
          cycleParam(shared, c.param, 1);
        }
        return true;
      }
      // Knob and fader.  Embedded mode has no per-control double-click reset:
      // a double-click anywhere on the strip opens the floating editor.
      dragParam_ = static_cast<int>(c.param);
      dragCell_ = i;
      dragFader_ = c.kind == Kind::Fader;
      dragStartY_ = y;
      dragStartValue_ = shared.get(c.param);
      if (dragFader_) {
        const ParamSpec& fs = kParamSpecs[c.param];
        shared.set(c.param,
                   fs.min + faderValueAt(c, y) * (fs.max - fs.min));
      }
      return true;
    }
    return false;
  }

  void updateDrag(Shared& shared, double y) {
    if (dragCell_ < 0 ||
        dragCell_ >= static_cast<int>(cellsLayout_.cells.size())) {
      return;
    }
    const Cell& c = cellsLayout_.cells[static_cast<size_t>(dragCell_)];
    if (dragFader_) {
      const ParamSpec& fs = kParamSpecs[c.param];
      shared.set(c.param,
                 fs.min + faderValueAt(c, y) * (fs.max - fs.min));
      return;
    }
    const ParamSpec& spec = kParamSpecs[c.param];
    const double perPixel =
        spec.stepped ? 1.0 / 18.0 : (spec.max - spec.min) / 200.0;
    const double v = dragStartValue_ + (dragStartY_ - y) * perPixel;
    shared.set(c.param, v);
  }

  bool wheel(Shared& shared, double x, double y, double steps) {
    // In the narrow single-column strip the wheel scrolls the virtual strip
    // everywhere (so a tiny slot is always navigable).  Knobs are dragged.
    // In the wider grid strip the wheel still nudges knobs; outside knobs and
    // over the scrollbar it scrolls.
    if (scrollNeeded() &&
        (cellsLayout_.listMode || x >= scrollTrack().x - 3.0)) {
      const double before = scrollY_;
      const double step = clampRange(viewH_ * 0.20, 24.0, 72.0);
      scrollY_ =
          std::max(0.0, std::min(maxScroll(), scrollY_ - steps * step));
      return scrollY_ != before;
    }
    for (const Cell& c : cellsLayout_.cells) {
      if (c.kind == Kind::Pill || c.kind == Kind::Readout ||
          !cellContains(c, x, y)) {
        continue;
      }
      const ParamSpec& spec = kParamSpecs[c.param];
      if (spec.stepped) {
        shared.set(c.param,
                   shared.get(c.param) - (steps >= 0.0 ? 1.0 : -1.0));
      } else {
        shared.set(c.param,
                   shared.get(c.param) -
                       steps * (spec.max - spec.min) * 0.01);
      }
      return true;
    }
    if (scrollNeeded()) {
      const double before = scrollY_;
      const double step = clampRange(viewH_ * 0.12, 24.0, 64.0);
      scrollY_ =
          std::max(0.0, std::min(maxScroll(), scrollY_ - steps * step));
      return scrollY_ != before;
    }
    return false;
  }

  void cycleParam(Shared& shared, uint32_t param, int dir) {
    const ParamSpec& spec = kParamSpecs[param];
    double lo = spec.min;
    double hi = spec.max;
    if (spec.labels.count > 0) {
      hi = spec.min + spec.labels.count - 1;
    }
    const int steps = std::max(1, static_cast<int>(std::lround(hi - lo)) + 1);
    int cur = std::clamp(
        static_cast<int>(std::lround(shared.get(param) - lo)), 0, steps - 1);
    cur += dir;
    if (cur >= steps) {
      cur = 0;
    } else if (cur < 0) {
      cur = steps - 1;
    }
    shared.set(param, lo + cur);
  }

  static bool pointIn(const embed::Rect& r, double x, double y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
  }

  embed::Layout cellsLayout_;
  std::string resourceDir_;
  void* ft_ = nullptr;
  void* ftFace_ = nullptr;
  cairo_font_face_t* font_ = nullptr;
  cairo_font_face_t* fallbackFont_ = nullptr;

  int dragParam_ = -1;
  int dragCell_ = -1;
  bool dragFader_ = false;
  double dragStartY_ = 0.0;
  double dragStartValue_ = 0.0;

  double viewW_ = 0.0;
  double viewH_ = 0.0;
  double scrollY_ = 0.0;
  bool scrollDrag_ = false;
  double scrollDragStartY_ = 0.0;
  double scrollDragStartScroll_ = 0.0;

  bool openRequested_ = false;
  bool lastDownValid_ = false;
  std::chrono::steady_clock::time_point lastDownTime_{};
  double lastDownX_ = 0.0;
  double lastDownY_ = 0.0;
  bool cacheValid_ = false;
  std::array<double, P_COUNT> cachedValues_{};

  // Every value read from Shared for the master-bus meter area.
  float outL_ = -120.0f;
  float outR_ = -120.0f;
  float compGr_ = 0.0f;
  float limGr_ = 0.0f;
  float lufsI_ = -120.0f;
  float truePeakMax_ = -120.0f;

  float cachedOutL_ = -120.0f;
  float cachedOutR_ = -120.0f;
  float cachedCompGr_ = 0.0f;
  float cachedLimGr_ = 0.0f;
  float cachedLufsI_ = -120.0f;
  float cachedTruePeakMax_ = -120.0f;
};

} // namespace mastering
