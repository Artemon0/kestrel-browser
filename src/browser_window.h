#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <vector>
#include "ublock/ublock_engine.h"
#include "fast_asset_cache.h"
#include "omnibox_popup.h"
#include "tab_engine.h"

namespace kestrel {

class BrowserWindow {
 public:
  BrowserWindow(HINSTANCE instance, ublock::ShieldStats* stats, FastAssetCache* cache);
  ~BrowserWindow();

  bool Create(int width = 1280, int height = 820);
  HWND Handle() const { return hwnd_; }

 private:
  struct HitButton {
    RECT rect{};
    int action = 0;
    int tab_id = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
  static LRESULT CALLBACK OmniboxProc(HWND hwnd,
                                      UINT msg,
                                      WPARAM wparam,
                                      LPARAM lparam,
                                      UINT_PTR subclass_id,
                                      DWORD_PTR ref_data);

  LRESULT HandleMessage(UINT msg, WPARAM wparam, LPARAM lparam);
  void OnCreate();
  void OnSize(int width, int height);
  void OnPaint();
  void OnMouseMove(int x, int y);
  void OnMouseDown(int x, int y, bool middle_button);
  void OnTimer(UINT_PTR timer_id);
  void OnOmniboxTextChanged(bool allow_inline_autocomplete);
  void UpdatePopupForText(const std::wstring& text);
  void SyncOmniboxWithActiveTab();
  void UpdateRamMetrics();
  RECT GetOmniboxPillScreenRect() const;

  HINSTANCE instance_;
  ublock::ShieldStats* stats_;
  FastAssetCache* cache_;

  HWND hwnd_ = nullptr;
  HWND omnibox_ = nullptr;
  HFONT ui_font_ = nullptr;
  HFONT mono_font_ = nullptr;
  HBRUSH omnibox_bg_brush_ = nullptr;

  std::unique_ptr<TabEngine> tab_engine_;
  std::unique_ptr<OmniboxPopup> popup_;
  HistoryStore history_;

  std::vector<HitButton> hit_buttons_;
  POINT hover_pt_{-1, -1};
  bool tracking_mouse_ = false;
  bool omnibox_focused_ = false;
  bool suppress_omnibox_change_ = false;
  bool last_key_backspace_ = false;

  std::wstring ram_text_ = L"-- MB";
  int width_ = 1280;
  int height_ = 820;

  static constexpr int kTabStripHeight = 38;
  static constexpr int kToolbarHeight = 42;
  static constexpr int kChromeHeight = kTabStripHeight + kToolbarHeight;
};

}  // namespace kestrel
