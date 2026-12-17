// KernAmp -- a real-time DSP56720 emulator for the Kemper Profiler.
// Copyright (C) 2026 Zamphenom and KernAmp contributors. GPLv3 or later (see LICENSE).
//
// RigManagerView: a list of the rigs in the current rig folder for picking and switching rigs
// quickly -- the plugin's counterpart of a rig librarian. It shows the same list the panel's rig
// browser walks (RackEngine::BrowseList: the device's filter and sort order), plus a search box.
// One click loads a rig (the engine re-warms on the next idle); the list stays open so rigs can be
// auditioned one after another. Column headers sort, the chips along the top filter (labels from the
// firmware's lists). Keys: up/down move and load, Esc closes. Shown over the rack panel.
// "Import Folder..." copies every rig in a chosen folder (and the folders below it) into the rig folder.
// Layout (2026-12-17, after the Rig Manager 3 manual): Locations | list | Inspector, with a footer bar. Keys also: Home / End,
// Enter (load), F2 (rename), Ctrl / Cmd + F (find).
//
// Threading: UI thread only (it calls RackEngine's UI-side functions).
#pragma once

#include "RackEngine.h"

#include "IControl.h"

#include <chrono>
#include <functional>
#include <string>
#include <vector>

namespace kernamp {

class RigManagerView : public iplug::igraphics::IControl {
 public:
  RigManagerView(const iplug::igraphics::IRECT& bounds, RackEngine& engine, std::function<void()> onClose,
                 std::function<void()> onEdit = nullptr);   // onEdit: after an editor action (the plugin sends the panel's DSP writes)

  void Open();    // refreshes the list and shows the view
  void Draw(iplug::igraphics::IGraphics& g) override;
  void OnMouseDown(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
  void OnMouseDrag(float x, float y, float dX, float dY, const iplug::igraphics::IMouseMod& mod) override;
  void OnMouseUp(float x, float y, const iplug::igraphics::IMouseMod& mod) override { m_dragKnob = -1; }
  void OnMouseWheel(float x, float y, const iplug::igraphics::IMouseMod& mod, float d) override;
  bool OnKeyDown(float x, float y, const iplug::IKeyPress& key) override;
  void OnTextEntryCompletion(const char* str, int valIdx) override;
  bool IsDirty() override;   // also when the loaded rig changed

 private:
  void refresh();                 // rebuild m_rows from the engine (filter, sort, search)
  void load(int row);
  void ensureVisible(int row);
  int visibleRows() const;
  iplug::igraphics::IRECT listRect() const;
  iplug::igraphics::IRECT searchRect() const;
  iplug::igraphics::IRECT closeRect() const;
  iplug::igraphics::IRECT importRect() const;
  iplug::igraphics::IRECT importPerfRect() const;
  void drawInspector(iplug::igraphics::IGraphics& g);   // right-hand details of the selected row
  int starAt(float x0, float w, float x, int cur) const;
  void setMeta(const std::string& path, bool fav, int stars, const std::string& tags);   // RackEngine::SetRigMeta + redraw
  void drawEditor(iplug::igraphics::IGraphics& g);      // bottom strip: Signal Flow + the open module's four knobs (Editor, manual p. 15)
  iplug::igraphics::IRECT editRect() const;
  bool editorMouseDown(float x, float y);
  void pressButton(RackButton b);   // HandleButton + onEdit
  void importPerformance();
  void importFolder();
  bool renameAt(float x, float y);   // double-click on a name: Rigs = the rig, Performances = the performance or one of its slots
  iplug::igraphics::IRECT tabRect(int tab) const;
  int rowCount() const { return m_tab == 1 ? (int)m_perfRows.size() : (int)m_rows.size(); }
  void loadPerformance(int row, int slot = 0);
  iplug::igraphics::IRECT m_inspFav, m_inspStars, m_inspTags;   // Inspector hit areas of the selected rig (set by drawInspector)
  std::string m_note;                         // result of the last folder import

  RackEngine& m_engine;
  std::function<void()> m_onClose, m_onEdit;
  struct EdHit { iplug::igraphics::IRECT r; int kind, value; };   // kind 0 module button (value = RackButton), 1 knob, 2 soft button, 3 page -/+, 4 on/off
  std::vector<EdHit> m_edHits;
  int m_dragKnob = -1;
  std::chrono::steady_clock::time_point m_edClickAt;
  int m_edClickBtn = -1;
  int m_tab = 0;                              // 0 = Rigs, 1 = Performances (the same list the PERFORM mode walks)
  std::vector<int> m_perfRows;                // Performances tab: indices into RackEngine::Performances(), empty ones left out
  std::vector<std::string> m_rows;            // rig paths, in display order
  std::string m_search;
  int m_scroll = 0, m_sel = -1;
  std::string m_drawnRig, m_drawnPending;
  int m_drawnStatus = -1;
  struct Hit { iplug::igraphics::IRECT r; int kind, value; };   // kind 0 filter chip, 1 column header
  std::vector<Hit> m_hits;
  // rename: the last click on a list cell (a second one within 400 ms opens a text entry) and what the open entry edits
  std::chrono::steady_clock::time_point m_lastClickAt;
  int m_lastRow = -1, m_lastCol = -1;
  struct { int kind = 0; std::string path; int perf = -1, slot = -1; } m_edit;   // kind 0 search, 1 rig file, 2 performance, 3 slot, 4 tags
};

}  // namespace kernamp
