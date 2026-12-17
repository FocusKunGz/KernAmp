// KernAmp -- a real-time DSP56720 emulator for the Kemper Profiler.
// Copyright (C) 2026 Zamphenom and KernAmp contributors. GPLv3 or later (see LICENSE).
#include "RigManagerView.h"

#include "IGraphics.h"

#include <algorithm>
#include <cctype>
#include <cmath>

using namespace iplug;
using namespace iplug::igraphics;

namespace kernamp {

namespace {
const IColor kBack(250, 18, 19, 21), kHead(255, 30, 32, 36), kRowAlt(255, 24, 25, 28), kLine(255, 52, 55, 61),
    kText(255, 214, 218, 224), kDim(255, 132, 138, 148), kAccent(255, 126, 190, 152), kSel(255, 40, 56, 48),
    kCur(255, 52, 96, 70);   // green tone of the Rig Manager 3 screenshots; kCur = the loaded rig (their green row)
constexpr float kHeadH = 44, kChipH = 30, kColH = 24, kRowH = 22, kPad = 12;
// Layout after the Rig Manager 3 manual (p. 15): Locations on the left, the list, the Inspector on the right, a footer bar.
constexpr float kLocW = 190, kInspW = 250, kFootH = 36, kEditH = 132;   // kEditH: the Editor strip above the footer (left of the Inspector)

// columns: label, share of the width, sort key (RackEngine sort code / 2)
struct Col { const char* label; float w; int key; };
// Name, Author, Amp / Cabinet, Gain, Favorite, Rating, Date (key -1: not sortable by the device's sort list)
const Col kCols[] = {{"Name", 0.27f, 0}, {"Author", 0.14f, 1}, {"Amp / Cabinet", 0.24f, 3}, {"Gain", 0.09f, 4}, {"Fav", 0.05f, -1}, {"Rating", 0.11f, -1}, {"Date", 0.10f, 2}};
constexpr int kFavCol = 4, kRateCol = 5;

// small vector icons (no glyph needed from the font): the green heart of "Favorite" and the 5-point star of the rating
void drawHeart(IGraphics& g, const IColor& c, float cx, float cy, float r, bool on) {
  if (on) {
    g.FillCircle(c, cx - r * 0.5f, cy - r * 0.25f, r * 0.55f);
    g.FillCircle(c, cx + r * 0.5f, cy - r * 0.25f, r * 0.55f);
    g.FillTriangle(c, cx - r * 1.02f, cy - r * 0.05f, cx + r * 1.02f, cy - r * 0.05f, cx, cy + r * 1.0f);
  } else {
    g.DrawCircle(c, cx - r * 0.5f, cy - r * 0.25f, r * 0.55f);
    g.DrawCircle(c, cx + r * 0.5f, cy - r * 0.25f, r * 0.55f);
    g.DrawLine(c, cx - r * 1.0f, cy + r * 0.05f, cx, cy + r * 1.0f);
    g.DrawLine(c, cx + r * 1.0f, cy + r * 0.05f, cx, cy + r * 1.0f);
  }
}
void drawStar(IGraphics& g, const IColor& c, float cx, float cy, float r, bool on) {
  float px[10], py[10];
  for (int i = 0; i < 10; ++i) {
    const float a = -1.5707963f + i * 0.6283185f, rr = (i & 1) ? r * 0.42f : r;
    px[i] = cx + std::cos(a) * rr;
    py[i] = cy + std::sin(a) * rr;
  }
  for (int i = 0; i < 10; ++i) {
    const int j = (i + 1) % 10;
    if (on) g.FillTriangle(c, cx, cy, px[i], py[i], px[j], py[j]);
    else g.DrawLine(c, px[i], py[i], px[j], py[j]);
  }
}

const float kPerfW[7] = {0.05f, 0.23f, 0.144f, 0.144f, 0.144f, 0.144f, 0.144f};   // Performances tab: #, name, 5 slots

std::string lower(std::string s) {
  for (auto& c : s) c = (char)tolower((unsigned char)c);
  return s;
}
std::string baseName(const std::string& p) {
  const size_t s = p.find_last_of("\\/");
  return s == std::string::npos ? p : p.substr(s + 1);
}
}  // namespace

RigManagerView::RigManagerView(const IRECT& bounds, RackEngine& engine, std::function<void()> onClose,
                               std::function<void()> onEdit)
    : IControl(bounds), m_engine(engine), m_onClose(std::move(onClose)), m_onEdit(std::move(onEdit)) {
  mIgnoreMouse = false;
}

IRECT RigManagerView::closeRect() const { return IRECT(mRECT.R - kPad - 26, mRECT.T + 9, mRECT.R - kPad, mRECT.T + 35); }
// "tab" t = the Locations entry t (0 = Local Library / Rigs, 1 = Performances)
IRECT RigManagerView::tabRect(int tab) const {
  const float t = mRECT.T + kHeadH + 34 + tab * 40;
  return IRECT(mRECT.L + 8, t, mRECT.L + kLocW - 8, t + 26);
}
IRECT RigManagerView::importRect() const { return IRECT(mRECT.R - kPad - 140, mRECT.B - kFootH + 6, mRECT.R - kPad, mRECT.B - 6); }
IRECT RigManagerView::importPerfRect() const { const IRECT s = importRect(); return IRECT(s.L - 8 - 160, s.T, s.L - 8, s.B); }
IRECT RigManagerView::searchRect() const { return IRECT(mRECT.R - kPad - 26 - 12 - 240, mRECT.T + 9, mRECT.R - kPad - 26 - 12, mRECT.T + 35); }
IRECT RigManagerView::listRect() const {
  return IRECT(mRECT.L + kLocW + 1, mRECT.T + kHeadH + kChipH + kColH, mRECT.R - kInspW - 1, mRECT.B - kFootH - kEditH);
}
int RigManagerView::visibleRows() const { return std::max(1, (int)(listRect().H() / kRowH)); }

void RigManagerView::Open() {
  refresh();
  const auto it = std::find(m_rows.begin(), m_rows.end(), m_engine.Settings().rigPath);
  m_sel = it == m_rows.end() ? -1 : (int)(it - m_rows.begin());
  if (m_sel >= 0) ensureVisible(m_sel);
  Hide(false);
  SetDirty(false);
}

void RigManagerView::refresh() {
  if (m_tab == 1) {   // Performances: every performance that has a name or a rig in a slot (the bank has 125 positions, most empty)
    m_perfRows.clear();
    const auto& lib = m_engine.Performances();
    const std::string q = lower(m_search);
    for (size_t i = 0; i < lib.size(); ++i) {
      const Performance& p = lib.at(i);
      std::string hay = lower(p.name + " " + p.author);
      bool any = false;
      for (const auto& sl : p.slots) { any = any || !sl.rig.empty(); hay += " " + lower(sl.name); }
      if (!any && p.name.empty()) continue;
      if (!q.empty() && hay.find(q) == std::string::npos) continue;
      m_perfRows.push_back((int)i);
    }
    m_scroll = std::max(0, std::min(m_scroll, rowCount() - visibleRows()));
    if (m_sel >= rowCount()) m_sel = rowCount() - 1;
    return;
  }
  m_rows = m_engine.BrowseList();
  if (!m_search.empty()) {
    const std::string q = lower(m_search);
    m_rows.erase(std::remove_if(m_rows.begin(), m_rows.end(), [&](const std::string& p) {
      const auto& r = m_engine.Info(p);
      return lower(r.name + " " + r.author + " " + r.amp + " " + baseName(p)).find(q) == std::string::npos;
    }), m_rows.end());
  }
  m_scroll = std::max(0, std::min(m_scroll, (int)m_rows.size() - visibleRows()));
  if (m_sel >= (int)m_rows.size()) m_sel = (int)m_rows.size() - 1;
}

void RigManagerView::ensureVisible(int row) {
  const int n = visibleRows();
  if (row < m_scroll) m_scroll = row;
  if (row >= m_scroll + n) m_scroll = row - n + 1;
  m_scroll = std::max(0, std::min(m_scroll, std::max(0, rowCount() - n)));
}

void RigManagerView::loadPerformance(int row, int slot) {
  if (row < 0 || row >= (int)m_perfRows.size()) return;
  m_sel = row;
  ensureVisible(row);
  m_engine.SelectPerformance(m_perfRows[(size_t)row], slot);   // PERFORM mode, first slot unless told (the panel's left / right keys change slot)
  SetDirty(false);
}

void RigManagerView::load(int row) {
  if (m_tab == 1) { loadPerformance(row); return; }
  if (row < 0 || row >= (int)m_rows.size()) return;
  m_sel = row;
  ensureVisible(row);
  m_engine.SelectRig(m_rows[(size_t)row]);
  SetDirty(false);
}

bool RigManagerView::IsDirty() {
  if (!IsHidden() && (m_engine.Settings().rigPath != m_drawnRig || m_engine.PendingRig() != m_drawnPending ||
                      m_engine.GetStatus() != m_drawnStatus))
    SetDirty(false);
  return IControl::IsDirty();
}

void RigManagerView::Draw(IGraphics& g) {
  m_drawnRig = m_engine.Settings().rigPath;
  m_drawnPending = m_engine.PendingRig();
  m_drawnStatus = m_engine.GetStatus();
  m_hits.clear();
  const FirmwareUi& fw = m_engine.Firmware();
  const IText title(17.f, kText, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  const IText txt(13.f, kText, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  const IText dim(12.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  const IText centre(12.f, kText, "Roboto-Regular", EAlign::Center, EVAlign::Middle);

  g.FillRect(kBack, mRECT);
  // header: title, search, close
  const IRECT head(mRECT.L, mRECT.T, mRECT.R, mRECT.T + kHeadH);
  g.FillRect(kHead, head);
  g.DrawText(title, "Rig Manager", IRECT(head.L + kPad, head.T, head.L + 148, head.B));
  const IRECT sr = searchRect();
  g.FillRoundRect(IColor(255, 12, 13, 15), sr, 4.f);
  g.DrawRoundRect(kLine, sr, 4.f);
  g.DrawText(m_search.empty() ? dim : txt, m_search.empty() ? "Search name, author, amp..." : m_search.c_str(), sr.GetPadded(-8.f));
  const IRECT cr = closeRect();
  g.FillRoundRect(IColor(255, 44, 47, 53), cr, 4.f);
  g.DrawLine(kText, cr.L + 8, cr.T + 8, cr.R - 8, cr.B - 8, nullptr, 1.5f);
  g.DrawLine(kText, cr.R - 8, cr.T + 8, cr.L + 8, cr.B - 8, nullptr, 1.5f);

  // Locations (left): where the list comes from. Only the two places this plug-in has: the rig folder and the performance bank.
  const IRECT loc(mRECT.L, mRECT.T + kHeadH, mRECT.L + kLocW, mRECT.B - kFootH - kEditH);
  g.FillRect(kRowAlt, loc);
  g.DrawLine(kLine, loc.R, loc.T, loc.R, loc.B);
  g.DrawText(IText(11.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle), "LOCATIONS", IRECT(loc.L + 12, loc.T + 6, loc.R, loc.T + 28));
  const std::string& cur = m_engine.Settings().rigPath;
  for (int t = 0; t < 2; ++t) {
    const IRECT tr = tabRect(t);
    const bool on = m_tab == t;
    if (on) g.FillRoundRect(kSel, tr, 4.f);
    if (on) g.FillRect(kAccent, IRECT(tr.L, tr.T + 4, tr.L + 3, tr.B - 4));
    const int n = t == 1 ? (int)m_engine.Performances().size() : (int)m_rows.size();
    g.DrawText(on ? txt : dim, t ? "Performances" : "Local Library", IRECT(tr.L + 12, tr.T, tr.R - 40, tr.B));
    if (t == 0 || n > 0) g.DrawText(IText(11.f, kDim, "Roboto-Regular", EAlign::Far, EVAlign::Middle), std::to_string(n).c_str(), IRECT(tr.L, tr.T, tr.R - 8, tr.B));
  }

  // Footer: the rig folder and the result of the last action on the left, the import buttons on the right
  const IRECT foot(mRECT.L, mRECT.B - kFootH, mRECT.R, mRECT.B);
  g.FillRect(kHead, foot);
  g.DrawLine(kLine, foot.L, foot.T, foot.R, foot.T);
  {
    const size_t sep = cur.find_last_of("\\/");
    const std::string folder = sep == std::string::npos ? std::string("(no rig folder -- choose a rig with Rig...)") : cur.substr(0, sep);
    const int sel = m_sel;
    std::string left = std::to_string(sel >= 0 ? sel + 1 : 0) + " of " + std::to_string(rowCount()) + (m_tab == 1 ? " performances" : " rigs") + "   |   " + folder;
    if (!m_note.empty()) left += "   |   " + m_note;
    g.DrawText(dim, left.c_str(), IRECT(foot.L + kPad, foot.T, importPerfRect().L - 10, foot.B));
  }
  for (const IRECT& br : {importPerfRect(), importRect()}) {
    g.FillRoundRect(IColor(255, 44, 47, 53), br, 4.f);
    g.DrawRoundRect(kLine, br, 4.f);
    g.DrawText(centre, br.L == importRect().L ? "Import Folder..." : "Import Performance...", br);
  }
  drawInspector(g);
  drawEditor(g);

  if (m_tab == 1) {   // ---- Performances tab: a list like the rig list; a click loads the performance (PERFORM mode, slot 1) ----
    const IRECT lr = listRect();
    const float hy = lr.T - kColH;
    g.FillRect(kHead, IRECT(lr.L, hy - kChipH, lr.R, lr.T));
    static const char* const kPerfCols[] = {"#", "Name", "Slot 1", "Slot 2", "Slot 3", "Slot 4", "Slot 5"};
    float hx = lr.L;
    for (int k = 0; k < 7; ++k) {
      g.DrawText(IText(12.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle), kPerfCols[k], IRECT(hx, hy, hx + lr.W() * kPerfW[k], lr.T).GetHPadded(-6.f));
      hx += lr.W() * kPerfW[k];
    }
    g.DrawText(dim, "Click a performance to play it. Double-click its name or a slot name to rename it (saved at once). Import Performance... adds a .kipf / .kperformance file.",
               IRECT(lr.L, hy - kChipH, lr.R, hy));
    const auto& lib = m_engine.Performances();
    const int pn = visibleRows();
    for (int i = 0; i < pn && m_scroll + i < (int)m_perfRows.size(); ++i) {
      const int row = m_scroll + i, pi = m_perfRows[(size_t)row];
      if ((size_t)pi >= lib.size()) break;
      const Performance& p = lib.at((size_t)pi);
      const IRECT rr(lr.L, lr.T + i * kRowH, lr.R, lr.T + (i + 1) * kRowH);
      const bool isCur = m_engine.Mode() == 3 && m_engine.PerformanceIndex() == pi;
      g.FillRect(isCur ? kCur : row == m_sel ? kSel : (row % 2 ? kRowAlt : kBack), rr);
      if (isCur) g.FillRect(kAccent, IRECT(rr.L, rr.T, rr.L + 3, rr.B));
      std::string cells[7] = {std::to_string(pi + 1), p.name.empty() ? std::string("(unnamed)") : p.name};
      for (size_t k = 0; k < 5; ++k) cells[2 + k] = p.slots[k].rig.empty() ? std::string() : p.slots[k].name;
      float c0 = lr.L;
      for (int k = 0; k < 7; ++k) {
        const IRECT cell(c0, rr.T, c0 + lr.W() * kPerfW[k], rr.B);
        g.DrawText(k == 1 ? txt : IText(12.f, isCur ? kText : kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle), cells[k].c_str(), cell.GetHPadded(-6.f));
        c0 = cell.R;
      }
    }
    if (m_perfRows.empty())
      g.DrawText(IText(14.f, kDim, "Roboto-Regular", EAlign::Center, EVAlign::Middle),
                 m_search.empty() ? "No performances (needs the firmware folder's F/factory.db, or Import Performance...)" : "No performance matches the search", lr);
    if ((int)m_perfRows.size() > pn) {
      const float frac = (float)pn / (float)m_perfRows.size(), pos = (float)m_scroll / (float)m_perfRows.size();
      g.FillRoundRect(IColor(255, 70, 74, 82), IRECT(lr.R - 4, lr.T + pos * lr.H(), lr.R, lr.T + (pos + frac) * lr.H()), 2.f);
    }
    g.DrawRect(kLine, mRECT);
    return;
  }

  // filter chips (the firmware's filter list, those this browser can evaluate)
  float x = listRect().L + kPad;
  const float cy = mRECT.T + kHeadH + 4;
  if (const auto* l = fw.listEntries("FilterList"))
    for (const auto& e : *l) {
      if (!RackEngine::FilterSupported(e.first)) continue;
      float w = 0;
      {
        IRECT measure;
        g.MeasureText(centre, e.second.c_str(), measure);
        w = measure.W() + 22;
      }
      const IRECT chip(x, cy, x + w, cy + kChipH - 8);
      const bool on = m_engine.RigFilter() == e.first;
      g.FillRoundRect(on ? kAccent : IColor(255, 40, 43, 49), chip, 11.f);
      g.DrawText(on ? IText(12.f, IColor(255, 20, 20, 20), "Roboto-Regular", EAlign::Center, EVAlign::Middle) : centre,
                 e.second.c_str(), chip);
      m_hits.push_back({chip, 0, e.first});
      x += w + 6;
    }
  // sort order label (the device's text)
  if (const auto* l = fw.listEntries("SortList"))
    for (const auto& e : *l)
      if (e.first == m_engine.RigSort())
        g.DrawText(IText(12.f, kDim, "Roboto-Regular", EAlign::Far, EVAlign::Middle), e.second.c_str(),
                   IRECT(x, cy, listRect().R - kPad, cy + kChipH - 8));

  // column headers
  const IRECT lr = listRect();
  const float hy = lr.T - kColH;
  g.FillRect(kHead, IRECT(lr.L, hy, lr.R, lr.T));
  float cx = lr.L;
  for (const auto& c : kCols) {
    const IRECT hr(cx, hy, cx + lr.W() * c.w, lr.T);
    std::string label = c.label;
    if (m_engine.RigSort() / 2 == c.key) label += m_engine.RigSort() % 2 ? "  \xE2\x96\xB2" : "  \xE2\x96\xBC";   // up / down triangle
    g.DrawText(IText(12.f, m_engine.RigSort() / 2 == c.key ? kAccent : kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle),
               label.c_str(), hr.GetHPadded(-6.f));
    if (c.key >= 0) m_hits.push_back({hr, 1, c.key});
    cx = hr.R;
  }

  // rows
  const int n = visibleRows();
  for (int i = 0; i < n && m_scroll + i < (int)m_rows.size(); ++i) {
    const int row = m_scroll + i;
    const std::string& path = m_rows[(size_t)row];
    const auto& r = m_engine.Info(path);
    const IRECT rr(lr.L, lr.T + i * kRowH, lr.R, lr.T + (i + 1) * kRowH);
    const bool isCur = path == cur, isPending = path == m_engine.PendingRig();
    g.FillRect(isCur ? kCur : row == m_sel ? kSel : (row % 2 ? kRowAlt : kBack), rr);
    if (isCur) g.FillRect(kAccent, IRECT(rr.L, rr.T, rr.L + 3, rr.B));
    std::string gain;
    if (r.gain >= 0) gain = fw.formatValue("Stack/Amp/Gain", r.gain);
    std::string name = r.name;
    if (isPending || (isCur && m_engine.GetStatus() == RackEngine::kWarming)) name += "   (loading)";
    const std::string cells[] = {name, r.author, r.amp == "/" ? std::string() : r.amp, gain, "", "", r.date};
    float c0 = lr.L;
    for (size_t k = 0; k < 7; ++k) {
      const IRECT cell(c0, rr.T, c0 + lr.W() * kCols[k].w, rr.B);
      if (k == 3 && r.gain >= 0) {   // the gain as a row of bars like the manual's list (10 bars, full range 0..16383)
        const int lit = std::min(10, (r.gain * 10 + 8191) / 16383);
        for (int b = 0; b < 10; ++b)
          g.FillRect(b < lit ? kAccent : IColor(255, 58, 62, 68), IRECT(cell.L + 6 + b * 5, cell.B - 6 - (3 + b * 0.9f), cell.L + 9 + b * 5, cell.B - 6));
      } else if (k == kFavCol) {
        drawHeart(g, r.favourite ? kAccent : IColor(255, 70, 74, 82), cell.MW(), cell.MH() - 1, 5.f, r.favourite);
      } else if (k == kRateCol) {
        for (int b = 0; b < 5; ++b) drawStar(g, b < r.stars ? kAccent : IColor(255, 70, 74, 82), cell.L + 12 + b * 14, cell.MH(), 5.5f, b < r.stars);
      } else {
        g.DrawText(k == 0 ? txt : IText(12.f, isCur ? kText : kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle),
                   cells[k].c_str(), cell.GetHPadded(-6.f));
      }
      c0 = cell.R;
    }
  }
  if (m_rows.empty())
    g.DrawText(IText(14.f, kDim, "Roboto-Regular", EAlign::Center, EVAlign::Middle),
               m_search.empty() ? "No rigs in this view" : "No rigs match the search", lr);
  // scroll bar
  if ((int)m_rows.size() > n) {
    const float frac = (float)n / (float)m_rows.size(), pos = (float)m_scroll / (float)m_rows.size();
    g.FillRoundRect(IColor(255, 70, 74, 82), IRECT(lr.R - 4, lr.T + pos * lr.H(), lr.R, lr.T + (pos + frac) * lr.H()), 2.f);
  }
  g.DrawRect(kLine, mRECT);
}

// Inspector (right): the details of the selected row, like the manual's table. Read-only for now: everything shown is read
// from the rig file (RackEngine::Info) or the performance bank; the manual's editable tags, favourite and rating are not here yet.
void RigManagerView::drawInspector(IGraphics& g) {
  m_inspFav = m_inspStars = m_inspTags = IRECT();
  const IRECT r(mRECT.R - kInspW, mRECT.T + kHeadH, mRECT.R, mRECT.B - kFootH);
  g.FillRect(kRowAlt, r);
  g.DrawLine(kLine, r.L, r.T, r.L, r.B);
  const IText head(11.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  const IText lab(12.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  const IText val(12.f, kText, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  float y = r.T + 6;
  g.DrawText(head, "INSPECTOR", IRECT(r.L + 12, y, r.R, y + 22));
  y += 28;
  auto section = [&](const char* t) {
    g.FillRect(IColor(255, 34, 52, 44), IRECT(r.L + 1, y, r.R, y + 20));
    g.DrawText(IText(12.f, kText, "Roboto-Regular", EAlign::Near, EVAlign::Middle), t, IRECT(r.L + 12, y, r.R, y + 20));
    y += 22;
  };
  auto line = [&](const char* l, const std::string& v) {
    if (y + 20 > r.B) return;
    g.DrawText(lab, l, IRECT(r.L + 12, y, r.L + 92, y + 20));
    g.DrawText(val, v.c_str(), IRECT(r.L + 96, y, r.R - 8, y + 20));
    y += 20;
  };
  if (m_sel < 0 || m_sel >= rowCount()) {
    g.DrawText(lab, "Nothing selected", IRECT(r.L + 12, y, r.R, y + 20));
    return;
  }
  if (m_tab == 1) {
    const auto& lib = m_engine.Performances();
    const int pi = m_perfRows[(size_t)m_sel];
    if ((size_t)pi >= lib.size()) return;
    const Performance& p = lib.at((size_t)pi);
    section("Performance");
    line("Position", std::to_string(pi + 1));
    line("Name", p.name.empty() ? std::string("(unnamed)") : p.name);
    line("Author", p.author);
    for (size_t k = 0; k < 5; ++k) {
      section(("Slot " + std::to_string(k + 1)).c_str());
      line("Name", p.slots[k].rig.empty() ? std::string("(empty)") : p.slots[k].name);
    }
    return;
  }
  const std::string& path = m_rows[(size_t)m_sel];
  const auto& ri = m_engine.Info(path);
  section("Rig");
  line("Name", ri.name);
  line("Author", ri.author);
  line("Instrument", ri.category == 2 ? "Bass" : ri.category == 3 ? "Acoustic" : "Guitar");
  line("Date", ri.date);
  // the manual's editable tags: Favorite (heart), Rating (5 stars), Tags (free text); saved in RigMeta.txt, click to change
  g.DrawText(lab, "Favorite", IRECT(r.L + 12, y, r.L + 92, y + 22));
  m_inspFav = IRECT(r.L + 96, y, r.L + 126, y + 22);
  drawHeart(g, ri.favourite ? kAccent : IColor(255, 90, 96, 106), m_inspFav.MW(), m_inspFav.MH() - 1, 6.f, ri.favourite);
  y += 22;
  g.DrawText(lab, "My Rating", IRECT(r.L + 12, y, r.L + 92, y + 22));
  m_inspStars = IRECT(r.L + 96, y, r.L + 96 + 5 * 18, y + 22);
  for (int b = 0; b < 5; ++b) drawStar(g, b < ri.stars ? kAccent : IColor(255, 90, 96, 106), m_inspStars.L + 9 + b * 18, m_inspStars.MH(), 6.5f, b < ri.stars);
  y += 22;
  m_inspTags = IRECT(r.L + 96, y, r.R - 8, y + 20);
  g.DrawText(lab, "Tags", IRECT(r.L + 12, y, r.L + 92, y + 20));
  g.FillRoundRect(IColor(255, 12, 13, 15), m_inspTags, 3.f);
  g.DrawText(ri.tags.empty() ? lab : val, ri.tags.empty() ? "click to add..." : ri.tags.c_str(), m_inspTags.GetHPadded(-6.f));
  y += 24;
  section("Amp");
  line("Name", ri.amp == "/" ? std::string() : ri.amp);
  line("Gain", ri.gain >= 0 ? m_engine.Firmware().formatValue("Stack/Amp/Gain", ri.gain) : std::string());
  section("File");
  line("File", baseName(path));
}

void RigManagerView::OnMouseDown(float x, float y, const IMouseMod& mod) {
  if (closeRect().Contains(x, y)) { Hide(true); if (m_onClose) m_onClose(); return; }
  if (editRect().Contains(x, y) && editorMouseDown(x, y)) return;
  for (int t = 0; t < 2; ++t)
    if (tabRect(t).Contains(x, y)) {
      if (m_tab != t) { m_tab = t; m_scroll = 0; m_sel = -1; m_hits.clear(); refresh(); }
      SetDirty(false);
      return;
    }
  if (importRect().Contains(x, y)) { importFolder(); return; }
  if (importPerfRect().Contains(x, y)) { importPerformance(); return; }
  if (searchRect().Contains(x, y)) {
    m_edit = {};
    GetUI()->CreateTextEntry(*this, IText(13.f, COLOR_BLACK, "Roboto-Regular", EAlign::Near), searchRect(), m_search.c_str());
    return;
  }
  if (m_tab == 0)
  for (const auto& h : m_hits)
    if (h.r.Contains(x, y)) {
      if (h.kind == 0) m_engine.SetRigFilter(h.value);
      else {   // same column: flip direction; another column: ascending (odd code)
        const int code = m_engine.RigSort() / 2 == h.value ? (m_engine.RigSort() ^ 1) : h.value * 2 + 1;
        m_engine.SetRigSort(code);
      }
      refresh();
      SetDirty(false);
      return;
    }
  if (m_tab == 0 && m_sel >= 0 && m_sel < (int)m_rows.size()) {   // Inspector: favourite, rating, tags of the selected rig
    const std::string& path = m_rows[(size_t)m_sel];
    const auto& ri = m_engine.Info(path);
    if (m_inspFav.Contains(x, y)) { setMeta(path, !ri.favourite, ri.stars, ri.tags); return; }
    if (m_inspStars.Contains(x, y)) { setMeta(path, ri.favourite, starAt(m_inspStars.L, 18.f, x, ri.stars), ri.tags); return; }
    if (m_inspTags.Contains(x, y)) {
      m_edit = {};
      m_edit.kind = 4;
      m_edit.path = path;
      GetUI()->CreateTextEntry(*this, IText(13.f, COLOR_BLACK, "Roboto-Regular", EAlign::Near), m_inspTags, ri.tags.c_str());
      return;
    }
  }
  const IRECT lr = listRect();
  if (m_tab == 0 && lr.Contains(x, y)) {   // list: the heart and rating cells act on their own row without loading it
    const int row = m_scroll + (int)((y - lr.T) / kRowH);
    float c0 = lr.L;
    for (int k = 0; k < kFavCol; ++k) c0 += lr.W() * kCols[k].w;
    const float c1 = c0 + lr.W() * kCols[kFavCol].w, c2 = c1 + lr.W() * kCols[kRateCol].w;
    if (row >= 0 && row < (int)m_rows.size() && x >= c0 && x < c2) {
      const std::string& path = m_rows[(size_t)row];
      const auto& ri = m_engine.Info(path);
      m_sel = row;
      if (x < c1) setMeta(path, !ri.favourite, ri.stars, ri.tags);
      else setMeta(path, ri.favourite, starAt(c1 + 12 - 7, 14.f, x, ri.stars), ri.tags);
      return;
    }
  }
  if (lr.Contains(x, y)) {
    if (renameAt(x, y)) return;
    load(m_scroll + (int)((y - lr.T) / kRowH));
  }
}

// Two clicks within 400 ms on the same cell: the Name cell of a rig, or the name / a slot cell of a performance, open a
// text entry over the cell. The new name is written to the file / bank at once (RackEngine::RenameRigFile,
// RenamePerformanceAt, RenamePerformanceSlot); the old version goes to <folder>/Trash.
bool RigManagerView::renameAt(float x, float y) {
  const IRECT lr = listRect();
  const int row = m_scroll + (int)((y - lr.T) / kRowH);
  int col = 0;
  float c0 = lr.L, c1 = lr.L;
  if (m_tab == 1) { for (; col < 7; ++col) { c1 = c0 + lr.W() * kPerfW[col]; if (x < c1) break; c0 = c1; } }
  else { c1 = c0 + lr.W() * kCols[0].w; }   // only the Name column of the Rigs tab
  const auto now = std::chrono::steady_clock::now();
  const bool twice = row == m_lastRow && col == m_lastCol && now - m_lastClickAt < std::chrono::milliseconds(400);
  m_lastRow = row; m_lastCol = col; m_lastClickAt = now;
  if (!twice || row < 0 || row >= rowCount() || x >= c1) return false;
  m_lastRow = -1;
  std::string cur;
  m_edit = {};
  if (m_tab == 0) {
    m_edit.kind = 1;
    m_edit.path = m_rows[(size_t)row];
    cur = m_engine.Info(m_edit.path).name;
  } else {
    const auto& lib = m_engine.Performances();
    const int pi = m_perfRows[(size_t)row];
    if (col < 1 || (size_t)pi >= lib.size()) return false;
    const Performance& p = lib.at((size_t)pi);
    m_edit.perf = pi;
    if (col == 1) { m_edit.kind = 2; cur = p.name; }
    else { m_edit.kind = 3; m_edit.slot = col - 2; cur = p.slots[(size_t)m_edit.slot].name; }
  }
  const float top = lr.T + (row - m_scroll) * kRowH;
  GetUI()->CreateTextEntry(*this, IText(13.f, COLOR_BLACK, "Roboto-Regular", EAlign::Near),
                           IRECT(c0, top, std::max(c1, c0 + 190.f), top + kRowH), cur.c_str());
  return true;
}

// Star n (1..5) clicked at x, stars `w` px apart starting at x0; clicking the star that is already the rating clears it.
int RigManagerView::starAt(float x0, float w, float x, int cur) const {
  const int n = std::max(1, std::min(5, (int)((x - x0) / w) + 1));
  return n == cur ? 0 : n;
}

void RigManagerView::setMeta(const std::string& path, bool fav, int stars, const std::string& tags) {
  if (!m_engine.SetRigMeta(path, fav, stars, tags)) m_note = "could not write RigMeta.txt in the rig folder";
  refresh();   // the favourites filter may now include / drop the row
  SetDirty(false);
}

void RigManagerView::importPerformance() {
  WDL_String file, dir;
  GetUI()->PromptForFile(file, dir, EFileAction::Open, "kipf kperformance");
  if (file.GetLength() == 0) return;   // cancelled
  std::string err;
  const int id = m_engine.ImportPerformanceFile(file.Get(), err);
  m_note = id ? "performance imported as position " + std::to_string(id) : err;
  m_tab = 1;
  m_search.clear();
  refresh();
  if (id) {   // show it and PLAY it: the row of that bank position (the list is in the bank's order, so find it by id)
    // Until 2026-12-13 this only highlighted the row, so the panel stayed on whatever performance it showed before
    // ("New Performance"); the imported one was never entered.
    const auto& lib = m_engine.Performances();
    for (size_t r = 0; r < m_perfRows.size(); ++r) {
      const Performance& p = lib.at((size_t)m_perfRows[r]);
      if (p.bankId != id) continue;
      int first = 0;   // the first slot that holds a rig (an empty slot 1 would open the initialized rig)
      while (first < 4 && p.slots[(size_t)first].rig.empty()) ++first;
      loadPerformance((int)r, first);
      break;
    }
  }
  SetDirty(false);
}

void RigManagerView::importFolder() {
  WDL_String dir;
  GetUI()->PromptForDirectory(dir);
  if (dir.GetLength() == 0) return;   // cancelled
  const auto r = m_engine.ImportRigFolder(dir.Get());
  if (!r.error.empty()) m_note = r.error;
  else {
    m_note = std::to_string(r.imported) + " imported";
    if (r.skipped) m_note += ", " + std::to_string(r.skipped) + " already there";
    if (r.failed) m_note += ", " + std::to_string(r.failed) + " not readable";
  }
  refresh();
  SetDirty(false);
}

// ---- Editor strip (manual p. 15, "Editor" with the Signal Flow): the model's open module on the panel, through the same
// RackEngine::HandleButton / HandleKnob the front panel's keys use (so UNDO, the LCD and the DSP writes all follow) ----
IRECT RigManagerView::editRect() const { return IRECT(mRECT.L, mRECT.B - kFootH - kEditH, mRECT.R - kInspW - 1, mRECT.B - kFootH); }

void RigManagerView::pressButton(RackButton b) {
  m_engine.HandleButton(b);
  if (m_onEdit) m_onEdit();
  SetDirty(false);
}

void RigManagerView::drawEditor(IGraphics& g) {
  m_edHits.clear();
  const IRECT r = editRect();
  g.FillRect(kHead, r);
  g.DrawLine(kLine, r.L, r.T, r.R, r.T);
  const PanelModel& pm = m_engine.Model();
  const PanelState& st = pm.State();
  const LcdState& L = st.lcd;
  using B = RackButton;
  using M = Module;
  struct Slot { B b; M m; const char* label; };
  static const Slot kFlow[] = {{B::Input, M::Input, "IN"}, {B::StompA, M::StompA, "A"}, {B::StompB, M::StompB, "B"}, {B::StompC, M::StompC, "C"},
                               {B::StompD, M::StompD, "D"}, {B::Amp, M::Amp, "AMP"}, {B::Eq, M::Eq, "EQ"}, {B::Cab, M::Cab, "CAB"},
                               {B::X, M::X, "X"}, {B::Mod, M::Mod, "MOD"}, {B::Delay, M::Delay, "DLY"}, {B::Reverb, M::Reverb, "REV"},
                               {B::Output, M::Output, "OUT"}};
  const int nf = (int)(sizeof(kFlow) / sizeof(kFlow[0]));
  const float cw = (r.W() - 2 * kPad) / (float)nf;
  const IText flowT(11.f, kText, "Roboto-Regular", EAlign::Center, EVAlign::Middle);
  const M open = pm.OpenModule();
  for (int i = 0; i < nf; ++i) {
    const IRECT cell(r.L + kPad + i * cw + 2, r.T + 6, r.L + kPad + (i + 1) * cw - 2, r.T + 32);
    const LedState& led = st.moduleLed[(size_t)kFlow[i].m];
    const IColor tint = led.on ? IColor(255, (led.rgb >> 16) & 255, (led.rgb >> 8) & 255, led.rgb & 255) : IColor(255, 58, 61, 68);
    g.FillRoundRect(led.on ? IColor(255, tint.R / 3 + 14, tint.G / 3 + 14, tint.B / 3 + 14) : IColor(255, 36, 38, 43), cell, 3.f);
    g.FillRect(tint, IRECT(cell.L + 4, cell.B - 3, cell.R - 4, cell.B - 1));
    if (open == kFlow[i].m) g.DrawRoundRect(kAccent, cell, 3.f, nullptr, 1.5f);
    g.DrawText(flowT, kFlow[i].label, cell);
    m_edHits.push_back({cell, 0, (int)kFlow[i].b});
  }
  const IText head(15.f, kText, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  const IText hintTxt(11.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle);
  if (L.home || open == M::Count || L.noFirmware) {
    g.DrawText(hintTxt, "Click a slot above (or press A, C, I, O, 1-8) to edit it here. Space turns the open slot on / off.",
               IRECT(r.L + kPad, r.T + 40, r.R - kPad, r.B - 6));
    return;
  }
  // title row: slot name + effect, on / off, page -/+
  g.DrawText(hintTxt, L.slotName.c_str(), IRECT(r.L + kPad, r.T + 36, r.L + 160, r.T + 50));
  g.DrawText(head, L.title.c_str(), IRECT(r.L + kPad, r.T + 48, r.L + 250, r.T + 68));
  const IRECT onR(r.R - 270, r.T + 40, r.R - 206, r.T + 62), pl(r.R - 190, r.T + 40, r.R - 160, r.T + 62), pr(r.R - 52, r.T + 40, r.R - 22, r.T + 62);
  if (pm.CanToggleOnOff()) {
    const bool on = pm.OpenModuleOn();
    g.FillRoundRect(on ? kCur : IColor(255, 44, 47, 53), onR, 3.f);
    g.DrawRoundRect(kLine, onR, 3.f);
    g.DrawText(flowT, on ? "ON" : "OFF", onR);
    m_edHits.push_back({onR, 4, 0});
  }
  if (L.pages > 1) {
    for (const IRECT& pr2 : {pl, pr}) {
      g.FillRoundRect(IColor(255, 44, 47, 53), pr2, 3.f);
      g.DrawText(flowT, pr2.L == pl.L ? "<" : ">", pr2);
    }
    g.DrawText(flowT, (std::to_string(L.page + 1) + " / " + std::to_string(L.pages)).c_str(), IRECT(pl.R, pl.T, pr.L, pl.B));
    m_edHits.push_back({pl, 3, -1});
    m_edHits.push_back({pr, 3, 1});
  }
  // four knobs of the page: label, value, bar (drag up / down; Shift = fine), soft button label under it
  const float kw = (r.W() - 270 - kPad) / 4.f, ky = r.T + 72;
  for (int i = 0; i < 4; ++i) {
    const IRECT cell(r.L + 262 + i * kw, ky - 4, r.L + 262 + (i + 1) * kw - 6, r.B - 4);
    if (pm.SoftKnobNrpn(i) >= 0 && !L.knobLabel[(size_t)i].empty()) {
      g.DrawText(IText(11.f, kDim, "Roboto-Regular", EAlign::Near, EVAlign::Middle), L.knobLabel[(size_t)i].c_str(), IRECT(cell.L, cell.T - 24, cell.R, cell.T - 8));
      g.DrawText(IText(13.f, kText, "Roboto-Regular", EAlign::Near, EVAlign::Middle), L.knobValue[(size_t)i].c_str(), IRECT(cell.L, cell.T - 10, cell.R, cell.T + 10));
      const IRECT bar(cell.L, cell.T + 14, cell.R, cell.T + 22);
      g.FillRoundRect(IColor(255, 12, 13, 15), bar, 3.f);
      const float v = (float)std::max(0.0, std::min(1.0, pm.SoftKnobValue01(i)));
      g.FillRoundRect(kAccent, IRECT(bar.L, bar.T, bar.L + std::max(4.f, bar.W() * v), bar.B), 3.f);
      m_edHits.push_back({IRECT(cell.L, cell.T - 24, cell.R, cell.T + 24), 1, i});
    }
    if (!L.softButton[(size_t)i].empty()) {
      const IRECT sb(cell.L, cell.T + 28, cell.R, cell.T + 48);
      g.FillRoundRect(IColor(255, 44, 47, 53), sb, 3.f);
      g.DrawText(IText(11.f, kText, "Roboto-Regular", EAlign::Center, EVAlign::Middle), L.softButton[(size_t)i].c_str(), sb);
      m_edHits.push_back({sb, 2, i});
    }
  }
}

bool RigManagerView::editorMouseDown(float x, float y) {
  for (const auto& h : m_edHits) {
    if (!h.r.Contains(x, y)) continue;
    const auto now = std::chrono::steady_clock::now();
    if (h.kind == 0) {   // Signal Flow: click opens the slot; a second click within 400 ms switches it on / off (the manual: double-click)
      const bool twice = m_edClickBtn == h.value && std::chrono::duration_cast<std::chrono::milliseconds>(now - m_edClickAt).count() < 400;
      m_edClickBtn = h.value;
      m_edClickAt = now;
      if (twice) pressButton(RackButton::OnOff);
      else pressButton((RackButton)h.value);
    } else if (h.kind == 1) { m_dragKnob = h.value; }
    else if (h.kind == 2) pressButton((RackButton)((int)RackButton::Soft1 + h.value));
    else if (h.kind == 3) pressButton(h.value < 0 ? RackButton::PageLeft : RackButton::PageRight);
    else if (h.kind == 4) pressButton(RackButton::OnOff);
    return true;
  }
  return false;
}

void RigManagerView::OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) {
  if (m_dragKnob < 0) return;
  const double delta = -(double)dY / (mod.S ? 1200.0 : 200.0);
  if (delta != 0.0) {
    m_engine.HandleKnob((RackKnob)((int)RackKnob::Soft1 + m_dragKnob), delta);
    if (m_onEdit) m_onEdit();
    SetDirty(false);
  }
}

void RigManagerView::OnMouseWheel(float x, float y, const IMouseMod& mod, float d) {
  m_scroll = std::max(0, std::min(m_scroll - (int)std::lround(d * 3), std::max(0, rowCount() - visibleRows())));
  SetDirty(false);
}

bool RigManagerView::OnKeyDown(float x, float y, const IKeyPress& key) {
  if (IsHidden()) return false;
  if (key.VK == kVK_ESCAPE) { Hide(true); if (m_onClose) m_onClose(); return true; }
  if (key.C && key.VK == kVK_F) {   // Ctrl / Cmd + F: Find (the manual's shortcut)
    m_edit = {};
    GetUI()->CreateTextEntry(*this, IText(13.f, COLOR_BLACK, "Roboto-Regular", EAlign::Near), searchRect(), m_search.c_str());
    return true;
  }
  if (!key.C && !key.A) {   // Editor shortcuts of the manual: A amp, C cab, I input, O output, 1-8 the effect slots, Space on / off
    using B = RackButton;
    static const B kSlots[8] = {B::StompA, B::StompB, B::StompC, B::StompD, B::X, B::Mod, B::Delay, B::Reverb};
    if (key.VK == kVK_A) { pressButton(B::Amp); return true; }
    if (key.VK == kVK_C) { pressButton(B::Cab); return true; }
    if (key.VK == kVK_I) { pressButton(B::Input); return true; }
    if (key.VK == kVK_O) { pressButton(B::Output); return true; }
    if (key.VK >= kVK_1 && key.VK <= kVK_8) { pressButton(kSlots[key.VK - kVK_1]); return true; }
    if (key.VK == kVK_SPACE) { pressButton(B::OnOff); return true; }
  }
  if (key.VK == kVK_HOME && rowCount() > 0) { load(0); return true; }
  if (key.VK == kVK_END && rowCount() > 0) { load(rowCount() - 1); return true; }
  if (key.VK == kVK_RETURN && m_sel >= 0) { load(m_sel); return true; }
  if (key.VK == kVK_F2 && m_sel >= 0 && m_sel < rowCount()) {   // F2: rename the selected row (same as a double-click on its name cell)
    ensureVisible(m_sel);
    const IRECT lr = listRect();
    const float x = lr.L + 6 + (m_tab == 1 ? lr.W() * kPerfW[0] : 0.f), y = lr.T + (m_sel - m_scroll) * kRowH + kRowH / 2;
    m_lastRow = m_sel; m_lastCol = m_tab == 1 ? 1 : 0; m_lastClickAt = std::chrono::steady_clock::now();
    renameAt(x, y);
    return true;
  }
  if (key.VK == kVK_DOWN && rowCount() > 0) { load(std::min(rowCount() - 1, m_sel + 1)); return true; }
  if (key.VK == kVK_UP && rowCount() > 0) { load(std::max(0, m_sel - 1)); return true; }
  return false;
}

void RigManagerView::OnTextEntryCompletion(const char* str, int valIdx) {
  const std::string text = str ? str : "";
  if (m_edit.kind == 4) {   // tags of a rig (Inspector)
    const auto& ri = m_engine.Info(m_edit.path);
    if (str) setMeta(m_edit.path, ri.favourite, ri.stars, text);
    m_edit = {};
    return;
  }
  if (m_edit.kind != 0) {   // a rename
    const int kind = m_edit.kind;
    std::string err;
    bool ok = false;
    if (!text.empty()) {
      if (kind == 1) ok = m_engine.RenameRigFile(m_edit.path, text, err);
      else if (kind == 2) ok = m_engine.RenamePerformanceAt(m_edit.perf, text);
      else ok = m_engine.RenamePerformanceSlot(m_edit.perf, m_edit.slot, text);
      m_note = ok ? "renamed: " + text : (err.empty() ? std::string("rename failed") : err);
    }
    m_edit = {};
    refresh();
    SetDirty(false);
    return;
  }
  m_search = text;
  m_scroll = 0;
  refresh();
  SetDirty(false);
}

}  // namespace kernamp
