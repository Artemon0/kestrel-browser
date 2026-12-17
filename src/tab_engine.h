#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "fast_asset_cache.h"
#include "include/cef_browser.h"
#include "kestrel_client.h"
#include "platform/platform.h"
#include "tab_observer.h"
#include "ublock/ublock_engine.h"

namespace kestrel {

inline constexpr const char* kHomeUrl = "https://example.com";

struct TabInfo {
  int id = 0;
  std::string url;
  std::string title;
  bool suspended = false;
  bool is_loading = false;
  bool can_go_back = false;
  bool can_go_forward = false;
  uint64_t last_active_ms = 0;
  CefRefPtr<CefBrowser> browser;
};

// Owns the list of tabs and their CEF browsers. Platform independent; the
// platform UI supplies the native container for browser views and reacts to
// state changes.
class TabEngine : public TabObserver {
 public:
  using StateCallback = std::function<void()>;
  using ContentAreaProvider = std::function<platform::ContentArea()>;
  using CloseRequestCallback = std::function<void()>;

  TabEngine(ContentAreaProvider content_area,
            ublock::ShieldStats* stats,
            FastAssetCache* cache,
            StateCallback on_state_changed,
            CloseRequestCallback on_close_requested);

  int CreateTab(const std::string& url = kHomeUrl);
  void ActivateTab(int tab_id);
  void CloseTab(int tab_id);
  void SuspendTab(int tab_id);
  void SuspendIdleTabs(uint64_t idle_ms = 60000);

  void NavigateActive(const std::string& raw_input);
  void GoBack();
  void GoForward();
  void Reload();
  void LayoutActiveTab();

  bool CloseAllBrowsers(bool force_close);
  bool HasOpenBrowsers() const;

  const std::vector<TabInfo>& Tabs() const { return tabs_; }
  int ActiveTabId() const { return active_tab_id_; }
  const TabInfo* ActiveTab() const;

  // TabObserver:
  void OnBrowserCreated(int tab_id, CefRefPtr<CefBrowser> browser) override;
  void OnBrowserClosed(int tab_id) override;
  void OnTitleChanged(int tab_id, const std::string& title) override;
  void OnAddressChanged(int tab_id, const std::string& url) override;
  void OnLoadingStateChanged(int tab_id,
                             bool is_loading,
                             bool can_go_back,
                             bool can_go_forward) override;
  void OnOpenNewTab(const std::string& url) override;

  static std::string NormalizeInputToUrl(const std::string& input);

 private:
  TabInfo* FindTab(int tab_id);
  const TabInfo* FindTab(int tab_id) const;
  void MountBrowser(TabInfo& tab);

  ContentAreaProvider content_area_;
  ublock::ShieldStats* stats_;
  FastAssetCache* cache_;
  StateCallback on_state_changed_;
  CloseRequestCallback on_close_requested_;

  std::vector<TabInfo> tabs_;
  int active_tab_id_ = 0;
  int next_tab_id_ = 1;
  bool is_closing_all_ = false;
};

}  // namespace kestrel
