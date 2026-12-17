#include "tab_engine.h"

#include <algorithm>

#include "include/cef_app.h"
#include "include/wrapper/cef_helpers.h"

namespace kestrel {

TabEngine::TabEngine(ContentAreaProvider content_area,
                     ublock::ShieldStats* stats,
                     FastAssetCache* cache,
                     StateCallback on_state_changed,
                     CloseRequestCallback on_close_requested)
    : content_area_(std::move(content_area)),
      stats_(stats),
      cache_(cache),
      on_state_changed_(std::move(on_state_changed)),
      on_close_requested_(std::move(on_close_requested)) {}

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

std::string TabEngine::NormalizeInputToUrl(const std::string& input) {
  if (input.empty()) return kHomeUrl;
  if (input.find("://") != std::string::npos || input.starts_with("about:")) {
    return input;
  }
  if (input.find('.') != std::string::npos &&
      input.find(' ') == std::string::npos) {
    return "https://" + input;
  }
  std::string encoded;
  for (char ch : input) {
    encoded.push_back(ch == ' ' ? '+' : ch);
  }
  return "https://duckduckgo.com/?q=" + encoded;
}

int TabEngine::CreateTab(const std::string& url) {
  TabInfo tab;
  tab.id = next_tab_id_++;
  tab.url = NormalizeInputToUrl(url);
  tab.title = "Loading...";
  tab.last_active_ms = platform::NowMs();
  tabs_.push_back(tab);

  ActivateTab(tab.id);
  return tab.id;
}

void TabEngine::MountBrowser(TabInfo& tab) {
  if (tab.browser) return;

  const platform::ContentArea area = content_area_();
  if (!area.parent) return;

  CefWindowInfo window_info;
  const CefRect cef_rect(area.x, area.y, std::max(1, area.width),
                         std::max(1, area.height));
  window_info.SetAsChild(static_cast<CefWindowHandle>(area.parent), cef_rect);
  window_info.runtime_style = CEF_RUNTIME_STYLE_ALLOY;

  CefBrowserSettings settings;
  settings.background_color = CefColorSetARGB(255, 32, 33, 36);

  CefRefPtr<KestrelClient> client(new KestrelClient(tab.id, this, stats_, cache_));
  tab.suspended = false;
  CefBrowserHost::CreateBrowser(window_info, client, tab.url, settings, nullptr,
                                nullptr);
}

void TabEngine::ActivateTab(int tab_id) {
  TabInfo* target = FindTab(tab_id);
  if (!target) return;

  for (auto& tab : tabs_) {
    if (tab.id != tab_id && tab.browser) {
      platform::ShowChildWindow(
          static_cast<platform::NativeHandle>(
              tab.browser->GetHost()->GetWindowHandle()),
          false);
      tab.browser->GetHost()->WasHidden(true);
    }
  }

  active_tab_id_ = tab_id;
  target->last_active_ms = platform::NowMs();

  if (!target->browser) {
    MountBrowser(*target);
  } else {
    target->browser->GetHost()->WasHidden(false);
    const platform::NativeHandle child =
        static_cast<platform::NativeHandle>(
            target->browser->GetHost()->GetWindowHandle());
    platform::ShowChildWindow(child, true);
    LayoutActiveTab();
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
    CreateTab(kHomeUrl);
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
  const uint64_t now = platform::NowMs();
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

void TabEngine::NavigateActive(const std::string& raw_input) {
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
  if (TabInfo* tab = FindTab(active_tab_id_);
      tab && tab->browser && tab->browser->CanGoBack()) {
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
  const platform::NativeHandle child =
      static_cast<platform::NativeHandle>(
          tab->browser->GetHost()->GetWindowHandle());
  if (!child) return;

  const platform::ContentArea area = content_area_();
  if (area.width <= 0 || area.height <= 0) return;
  platform::MoveChildWindow(child, area.x, area.y, area.width, area.height);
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

  const platform::NativeHandle child =
      static_cast<platform::NativeHandle>(browser->GetHost()->GetWindowHandle());
  if (tab_id == active_tab_id_) {
    browser->GetHost()->WasHidden(false);
    platform::ShowChildWindow(child, true);
    LayoutActiveTab();
  } else {
    platform::ShowChildWindow(child, false);
    browser->GetHost()->WasHidden(true);
  }
  if (on_state_changed_) on_state_changed_();
}

void TabEngine::OnBrowserClosed(int tab_id) {
  if (TabInfo* tab = FindTab(tab_id)) {
    tab->browser = nullptr;
  }
  if (is_closing_all_ && !HasOpenBrowsers() && on_close_requested_) {
    on_close_requested_();
  }
}

void TabEngine::OnTitleChanged(int tab_id, const std::string& title) {
  if (TabInfo* tab = FindTab(tab_id)) {
    tab->title = title.empty() ? tab->url : title;
    if (on_state_changed_) on_state_changed_();
  }
}

void TabEngine::OnAddressChanged(int tab_id, const std::string& url) {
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

void TabEngine::OnOpenNewTab(const std::string& url) {
  if (CefCurrentlyOn(TID_UI)) {
    CreateTab(url);
  }
}

}  // namespace kestrel
