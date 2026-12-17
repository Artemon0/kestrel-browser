#include "kestrel_client.h"

#include <algorithm>

#include "include/cef_app.h"
#include "include/wrapper/cef_helpers.h"

namespace kestrel {

KestrelClient::KestrelClient(int tab_id,
                             TabObserver* observer,
                             ublock::ShieldStats* stats,
                             FastAssetCache* cache)
    : tab_id_(tab_id),
      observer_(observer),
      request_handler_(new KestrelRequestHandler(stats, cache, observer, tab_id)) {}

KestrelClient::KestrelClient(ublock::ShieldStats* stats, FastAssetCache* cache)
    : quit_on_close_(true),
      request_handler_(new KestrelRequestHandler(stats, cache, nullptr, 0)) {}

void KestrelClient::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  browsers_.push_back(browser);
  if (observer_) {
    observer_->OnBrowserCreated(tab_id_, browser);
  }
}

bool KestrelClient::DoClose(CefRefPtr<CefBrowser> /*browser*/) {
  CEF_REQUIRE_UI_THREAD();
  // Let CEF perform the default close sequence. The owning tab engine decides
  // whether the application should quit when the browser is gone.
  return false;
}

void KestrelClient::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  for (auto it = browsers_.begin(); it != browsers_.end(); ++it) {
    if ((*it)->IsSame(browser)) {
      browsers_.erase(it);
      break;
    }
  }
  if (observer_) {
    observer_->OnBrowserClosed(tab_id_);
  }
  if (browsers_.empty() && quit_on_close_) {
    CefQuitMessageLoop();
  }
}

bool KestrelClient::OnBeforePopup(
    CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> /*frame*/,
    int /*popup_id*/,
    const CefString& target_url,
    const CefString& /*target_frame_name*/,
    WindowOpenDisposition /*target_disposition*/,
    bool /*user_gesture*/,
    const CefPopupFeatures& /*popupFeatures*/,
    CefWindowInfo& /*windowInfo*/,
    CefRefPtr<CefClient>& /*client*/,
    CefBrowserSettings& /*settings*/,
    CefRefPtr<CefDictionaryValue>& /*extra_info*/,
    bool* /*no_javascript_access*/) {
  CEF_REQUIRE_UI_THREAD();

  std::string url = target_url.ToString();
  if (url.empty()) url = "about:blank";

  // Never create a separate native window. Open the target as a tab.
  if (observer_) {
    observer_->OnOpenNewTab(url);
  } else if (browser && browser->GetMainFrame()) {
    browser->GetMainFrame()->LoadURL(url);
  }
  return true;  // Cancel the default popup window.
}

void KestrelClient::OnTitleChange(CefRefPtr<CefBrowser> /*browser*/,
                                  const CefString& title) {
  CEF_REQUIRE_UI_THREAD();
  if (observer_) {
    observer_->OnTitleChanged(tab_id_, title.ToString());
  }
}

void KestrelClient::OnAddressChange(CefRefPtr<CefBrowser> /*browser*/,
                                    CefRefPtr<CefFrame> frame,
                                    const CefString& url) {
  CEF_REQUIRE_UI_THREAD();
  if (observer_ && frame && frame->IsMain()) {
    observer_->OnAddressChanged(tab_id_, url.ToString());
  }
}

void KestrelClient::OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                                         bool isLoading,
                                         bool canGoBack,
                                         bool canGoForward) {
  CEF_REQUIRE_UI_THREAD();
  if (observer_) {
    observer_->OnLoadingStateChanged(tab_id_, isLoading, canGoBack,
                                     canGoForward);
  }
}

}  // namespace kestrel
