#include "tab_engine.h"

#include <algorithm>
#include "include/cef_app.h"
#include "include/wrapper/cef_helpers.h"

namespace kestrel {

TabEngine::TabEngine(HWND host_hwnd,
                     int top_chrome_height,
                     ublock::ShieldStats* stats,
                     FastAssetCache* cache,
                     StateCallback on_state_changed)
    : host_hwnd_(host_hwnd),
      top_chrome_height_(top_chrome_height),
      stats_(stats),
      cache_(cache),
      on_state_changed_(std::move(on_state_changed)) {}

TabInfo* TabEngine::FindTab(int tab_id) {
  for (auto& tab : tabs_) {
    if (tab.id == tab_id) return &tab;
  }
  return nullptr;
}

const TabInfo* TabEngine::FindTab(int tab_id) const {
  for (const auto& tab : tabs_) {
    if (tab.id == tab_id) return &tab;
  }
  return nullptr;
}

const TabInfo* TabEngine::ActiveTab() const {
  return FindTab(active_tab_id_);
}

RECT TabEngine::GetContentRect() const {
  RECT rc{};
  GetClientRect(host_hwnd_, &rc);
  rc.top = std::min<LONG>(rc.bottom, top_chrome_height_);
  return rc;
}

std::wstring TabEngine::NormalizeInputToUrl(const std::wstring& input) {
  if (input.empty()) return L"https://example.com";
  if (input.find(L"://") != std::wstring::npos || input.starts_with(L"about:")) {
    return input;
  }
  if (input.find(L'.') != std::wstring::npos && input.find(L' ') == std::wstring::npos) {
    return L"https://" + input;
  }
  std::wstring encoded;
  for (wchar_t ch : input) {
    encoded.push_back(ch == L' ' ? L'+' : ch);
  }
  return L"https://duckduckgo.com/?q=" + encoded;
}

int TabEngine::CreateTab(const std::wstring& url) {
  TabInfo tab;
  tab.id = next_tab_id_++;
  tab.url = NormalizeInputToUrl(url);
  tab.title = L"Loading...";
  tab.last_active_ms = GetTickCount64();
  tabs_.push_back(tab);

  ActivateTab(tab.id);
  return tab.id;
}

void TabEngine::MountBrowser(TabInfo& tab) {
  if (tab.browser) return;

  CefWindowInfo window_info;
  RECT rc = GetContentRect();
  CefRect cef_rect(rc.left, rc.top, std::max<LONG>(1, rc.right - rc.left),
                   std::max<LONG>(1, rc.bottom - rc.top));
  window_info.SetAsChild(host_hwnd_, cef_rect);
  window_info.runtime_style = CEF_RUNTIME_STYLE_ALLOY;

  CefBrowserSettings settings;
  settings.background_color = CefColorSetARGB(255, 32, 33, 36);

  CefRefPtr<KestrelClient> client(new KestrelClient(tab.id, this, stats_, cache_));
  tab.suspended = false;
  CefBrowserHost::CreateBrowser(window_info, client, tab.url, settings, nullptr, nullptr);
}

void TabEngine::ActivateTab(int tab_id) {
  TabInfo* target = FindTab(tab_id);
  if (!target) return;

  for (auto& tab : tabs_) {
    if (tab.id != tab_id && tab.browser) {
      HWND child = tab.browser->GetHost()->GetWindowHandle();
      if (child) ShowWindow(child, SW_HIDE);
      tab.browser->GetHost()->WasHidden(true);
    }
  }

  active_tab_id_ = tab_id;
  target->last_active_ms = GetTickCount64();

  if (!target->browser) {
    MountBrowser(*target);
  } else {
    target->browser->GetHost()->WasHidden(false);
    HWND child = target->browser->GetHost()->GetWindowHandle();
    if (child) {
      ShowWindow(child, SW_SHOW);
      LayoutActiveTab();
    }
  }

  if (on_state_changed_) on_state_changed_();
}

void TabEngine::CloseTab(int tab_id) {
  auto it = std::find_if(tabs_.begin(), tabs_.end(),
                         [tab_id](const TabInfo& t) { return t.id == tab_id; });
  if (it == tabs_.end()) return;

  CefRefPtr<CefBrowser> browser = it->browser;
  const bool was_active = (tab_id == active_tab_id_);
  tabs_.erase(it);

  if (browser) {
    browser->GetHost()->CloseBrowser(true);
  }

  if (tabs_.empty()) {
    active_tab_id_ = 0;
    CreateTab(L"https://example.com");
    return;
  }

  if (was_active) {
    ActivateTab(tabs_.front().id);
  } else if (on_state_changed_) {
    on_state_changed_();
  }
}

void TabEngine::SuspendTab(int tab_id) {
  if (tab_id == active_tab_id_) return;
  TabInfo* tab = FindTab(tab_id);
  if (!tab || tab->suspended || !tab->browser) return;

  CefRefPtr<CefBrowser> browser = tab->browser;
  tab->browser = nullptr;
  tab->suspended = true;
  browser->GetHost()->CloseBrowser(true);

  if (on_state_changed_) on_state_changed_();
}

void TabEngine::SuspendIdleTabs(uint64_t idle_ms) {
  const uint64_t now = GetTickCount64();
  std::vector<int> to_suspend;
  for (const auto& tab : tabs_) {
    if (tab.id != active_tab_id_ && !tab.suspended && tab.browser &&
        (now - tab.last_active_ms > idle_ms)) {
      to_suspend.push_back(tab.id);
    }
  }
  for (int id : to_suspend) {
    SuspendTab(id);
  }
}

void TabEngine::NavigateActive(const std::wstring& raw_input) {
  TabInfo* tab = FindTab(active_tab_id_);
  if (!tab) return;
  tab->url = NormalizeInputToUrl(raw_input);
  if (!tab->browser) {
    MountBrowser(*tab);
  } else {
    tab->browser->GetMainFrame()->LoadURL(tab->url);
  }
  if (on_state_changed_) on_state_changed_();
}

void TabEngine::GoBack() {
  if (TabInfo* tab = FindTab(active_tab_id_); tab && tab->browser && tab->browser->CanGoBack()) {
    tab->browser->GoBack();
  }
}

void TabEngine::GoForward() {
  if (TabInfo* tab = FindTab(active_tab_id_);
      tab && tab->browser && tab->browser->CanGoForward()) {
    tab->browser->GoForward();
  }
}

void TabEngine::Reload() {
  if (TabInfo* tab = FindTab(active_tab_id_); tab && tab->browser) {
    tab->browser->Reload();
  }
}

void TabEngine::LayoutActiveTab() {
  TabInfo* tab = FindTab(active_tab_id_);
  if (!tab || !tab->browser) return;
  HWND child = tab->browser->GetHost()->GetWindowHandle();
  if (!child) return;

  RECT rc = GetContentRect();
  SetWindowPos(child, nullptr, rc.left, rc.top,
               std::max<LONG>(1, rc.right - rc.left),
               std::max<LONG>(1, rc.bottom - rc.top),
               SWP_NOZORDER | SWP_NOACTIVATE);
}

bool TabEngine::CloseAllBrowsers(bool force_close) {
  is_closing_all_ = true;
  bool any_open = false;
  for (auto& tab : tabs_) {
    if (tab.browser) {
      any_open = true;
      tab.browser->GetHost()->CloseBrowser(force_close);
    }
  }
  return any_open;
}

bool TabEngine::HasOpenBrowsers() const {
  for (const auto& tab : tabs_) {
    if (tab.browser) return true;
  }
  return false;
}

void TabEngine::OnBrowserCreated(int tab_id, CefRefPtr<CefBrowser> browser) {
  TabInfo* tab = FindTab(tab_id);
  if (!tab) {
    browser->GetHost()->CloseBrowser(true);
    return;
  }
  tab->browser = browser;

  if (tab_id == active_tab_id_) {
    browser->GetHost()->WasHidden(false);
    LayoutActiveTab();
  } else {
    HWND child = browser->GetHost()->GetWindowHandle();
    if (child) ShowWindow(child, SW_HIDE);
    browser->GetHost()->WasHidden(true);
  }
  if (on_state_changed_) on_state_changed_();
}

void TabEngine::OnBrowserClosed(int tab_id) {
  if (TabInfo* tab = FindTab(tab_id)) {
    tab->browser = nullptr;
  }
  if (is_closing_all_ && !HasOpenBrowsers()) {
    PostMessage(host_hwnd_, WM_CLOSE, 0, 0);
  }
}

void TabEngine::OnTitleChanged(int tab_id, const std::wstring& title) {
  if (TabInfo* tab = FindTab(tab_id)) {
    tab->title = title.empty() ? tab->url : title;
    if (on_state_changed_) on_state_changed_();
  }
}

void TabEngine::OnAddressChanged(int tab_id, const std::wstring& url) {
  if (TabInfo* tab = FindTab(tab_id)) {
    tab->url = url;
    if (on_state_changed_) on_state_changed_();
  }
}

void TabEngine::OnLoadingStateChanged(int tab_id,
                                      bool is_loading,
                                      bool can_go_back,
                                      bool can_go_forward) {
  if (TabInfo* tab = FindTab(tab_id)) {
    tab->is_loading = is_loading;
    tab->can_go_back = can_go_back;
    tab->can_go_forward = can_go_forward;
    if (on_state_changed_) on_state_changed_();
  }
}

void TabEngine::OnOpenNewTab(const std::wstring& url) {
  if (CefCurrentlyOn(TID_UI)) {
    CreateTab(url);
  }
}

}  // namespace kestrel
