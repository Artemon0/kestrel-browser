#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "ublock/ublock_engine.h"
#include "fast_asset_cache.h"
#include "kestrel_client.h"

namespace kestrel {

struct TabInfo {
  int id = 0;
  std::wstring url;
  std::wstring title;
  bool suspended = false;
  bool is_loading = false;
  bool can_go_back = false;
  bool can_go_forward = false;
  uint64_t last_active_ms = 0;
  CefRefPtr<CefBrowser> browser;
};

class TabEngine : public TabObserver {
 public:
  using StateCallback = std::function<void()>;

  TabEngine(HWND host_hwnd,
            int top_chrome_height,
            ublock::ShieldStats* stats,
            FastAssetCache* cache,
            StateCallback on_state_changed);

  int CreateTab(const std::wstring& url = L"https://example.com");
  void ActivateTab(int tab_id);
  void CloseTab(int tab_id);
  void SuspendTab(int tab_id);
  void SuspendIdleTabs(uint64_t idle_ms = 60000);

  void NavigateActive(const std::wstring& raw_input);
  void GoBack();
  void GoForward();
  void Reload();
  void LayoutActiveTab();

  bool CloseAllBrowsers(bool force_close);
  bool HasOpenBrowsers() const;

  const std::vector<TabInfo>& Tabs() const { return tabs_; }
  int ActiveTabId() const { return active_tab_id_; }
  const TabInfo* ActiveTab() const;

  void OnBrowserCreated(int tab_id, CefRefPtr<CefBrowser> browser) override;
  void OnBrowserClosed(int tab_id) override;
  void OnTitleChanged(int tab_id, const std::wstring& title) override;
  void OnAddressChanged(int tab_id, const std::wstring& url) override;
  void OnLoadingStateChanged(int tab_id,
                             bool is_loading,
                             bool can_go_back,
                             bool can_go_forward) override;
  void OnOpenNewTab(const std::wstring& url) override;

 private:
  TabInfo* FindTab(int tab_id);
  const TabInfo* FindTab(int tab_id) const;
  void MountBrowser(TabInfo& tab);
  RECT GetContentRect() const;
  static std::wstring NormalizeInputToUrl(const std::wstring& input);

  HWND host_hwnd_;
  int top_chrome_height_;
  ublock::ShieldStats* stats_;
  FastAssetCache* cache_;
  StateCallback on_state_changed_;

  std::vector<TabInfo> tabs_;
  int active_tab_id_ = 0;
  int next_tab_id_ = 1;
  bool is_closing_all_ = false;
};

}  // namespace kestrel
