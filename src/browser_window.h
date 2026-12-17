#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "fast_asset_cache.h"
#include "history_store.h"
#include "platform/platform.h"
#include "tab_engine.h"
#include "ublock/ublock_engine.h"

#ifdef _WIN32
#include "omnibox_popup.h"
#else
#include <gtk/gtk.h>
#endif

namespace kestrel {

// Cross-platform browser shell: tab strip + toolbar + content area.
//
// Platform independent behaviour lives in browser_window.cpp, while the native
// UI is implemented in browser_window_win32.cpp (Win32/GDI) and
// browser_window_gtk.cpp (GTK3).
class BrowserWindow {
 public:
  BrowserWindow(ublock::ShieldStats* stats, FastAssetCache* cache);
  ~BrowserWindow();

  bool Create(int width = 1280, int height = 820);

#ifdef _WIN32
  HWND Handle() const { return hwnd_; }
#else
  GtkWidget* Handle() const { return window_; }
#endif

  // Shared browser actions.
  void NewTab(const std::string& url = kHomeUrl);
  void CloseTab(int tab_id);
  void ActivateTab(int tab_id);
  void NavigateActive(const std::string& raw_input);
  void GoBack();
  void GoForward();
  void Reload();
  void ToggleShield();

  TabEngine* tab_engine() const { return tab_engine_.get(); }
  HistoryStore& history() { return history_; }
  bool shield_on() const;
  uint64_t blocked_count() const;
  const std::string& ram_text() const { return ram_text_; }

 private:
  void InitTabEngine();
  void OnTabStateChanged();
  void UpdateRamMetrics();

  // Implemented by each platform backend.
  void DestroyPlatformUi();
  void NotifyUiChanged();
  void SyncOmniboxWithActiveTab();
  void LayoutContent();
  void RebuildTabStrip();
  void RequestClose();
  platform::ContentArea GetContentArea() const;

  ublock::ShieldStats* stats_;
  FastAssetCache* cache_;

  std::unique_ptr<TabEngine> tab_engine_;
  HistoryStore history_;
  std::string ram_text_ = "-- MB";
  int width_ = 1280;
  int height_ = 820;

#ifdef _WIN32
  struct HitButton {
    RECT rect{};
    int action = 0;
    int tab_id = 0;
  };

  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam,
                                  LPARAM lparam);
  static LRESULT CALLBACK OmniboxProc(HWND hwnd, UINT msg, WPARAM wparam,
                                      LPARAM lparam, UINT_PTR subclass_id,
                                      DWORD_PTR ref_data);

  LRESULT HandleMessage(UINT msg, WPARAM wparam, LPARAM lparam);
  void OnCreate();
  void OnSize(int width, int height);
  void OnPaint();
  void OnMouseMove(int x, int y);
  void OnMouseDown(int x, int y, bool middle_button);
  void OnTimer(UINT_PTR timer_id);
  void OnOmniboxTextChanged(bool allow_inline_autocomplete);
  void UpdatePopupForText(const std::string& text);
  RECT GetOmniboxPillScreenRect() const;

  HINSTANCE instance_ = nullptr;
  HWND hwnd_ = nullptr;
  HWND omnibox_ = nullptr;
  HFONT ui_font_ = nullptr;
  HFONT mono_font_ = nullptr;
  HBRUSH omnibox_bg_brush_ = nullptr;
  std::shared_ptr<OmniboxPopup> popup_;

  std::vector<HitButton> hit_buttons_;
  POINT hover_pt_{-1, -1};
  bool tracking_mouse_ = false;
  bool omnibox_focused_ = false;
  bool suppress_omnibox_change_ = false;
  bool last_key_backspace_ = false;
  bool destroying_ = false;

  static constexpr int kTabStripHeight = 38;
  static constexpr int kToolbarHeight = 42;
  static constexpr int kChromeHeight = kTabStripHeight + kToolbarHeight;
#else
  GtkWidget* window_ = nullptr;
  GtkWidget* tab_strip_ = nullptr;
  GtkWidget* back_btn_ = nullptr;
  GtkWidget* forward_btn_ = nullptr;
  GtkWidget* reload_btn_ = nullptr;
  GtkWidget* omnibox_ = nullptr;
  GtkWidget* shield_btn_ = nullptr;
  GtkWidget* ram_label_ = nullptr;
  GtkWidget* content_ = nullptr;
  GtkListStore* completion_store_ = nullptr;
  GtkEntryCompletion* completion_ = nullptr;

  guint stats_timer_ = 0;
  guint hibernate_timer_ = 0;
  guint cef_timer_ = 0;
  guint rebuild_idle_ = 0;
  bool syncing_omnibox_ = false;
  bool rebuilding_tabs_ = false;
  bool closing_ = false;

  struct GtkCallbacks;

  static constexpr int kTabStripHeight = 38;
  static constexpr int kToolbarHeight = 42;
  static constexpr int kChromeHeight = kTabStripHeight + kToolbarHeight;
#endif
};

}  // namespace kestrel
