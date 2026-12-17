#pragma once

#include <list>
#include <string>

#include "fast_asset_cache.h"
#include "include/cef_client.h"
#include "kestrel_request_handler.h"
#include "tab_observer.h"
#include "ublock/ublock_engine.h"

namespace kestrel {

// CEF client for a single browser instance.
//
// All popups (target="_blank", window.open, middle-click / Ctrl+click, etc.)
// are intercepted and redirected to a new tab in the tab engine instead of
// opening a separate native window.
class KestrelClient : public CefClient,
                      public CefLifeSpanHandler,
                      public CefDisplayHandler,
                      public CefLoadHandler {
 public:
  // Constructor for a tab hosted inside the tabbed browser window.
  KestrelClient(int tab_id,
                TabObserver* observer,
                ublock::ShieldStats* stats,
                FastAssetCache* cache);

  // Constructor for a standalone browser (no observer, quits app on close).
  KestrelClient(ublock::ShieldStats* stats, FastAssetCache* cache);

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override {
    return request_handler_;
  }

  // CefLifeSpanHandler:
  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  bool DoClose(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
  bool OnBeforePopup(CefRefPtr<CefBrowser> browser,
                     CefRefPtr<CefFrame> frame,
                     int popup_id,
                     const CefString& target_url,
                     const CefString& target_frame_name,
                     WindowOpenDisposition target_disposition,
                     bool user_gesture,
                     const CefPopupFeatures& popupFeatures,
                     CefWindowInfo& windowInfo,
                     CefRefPtr<CefClient>& client,
                     CefBrowserSettings& settings,
                     CefRefPtr<CefDictionaryValue>& extra_info,
                     bool* no_javascript_access) override;

  // CefDisplayHandler:
  void OnTitleChange(CefRefPtr<CefBrowser> browser,
                     const CefString& title) override;
  void OnAddressChange(CefRefPtr<CefBrowser> browser,
                       CefRefPtr<CefFrame> frame,
                       const CefString& url) override;

  // CefLoadHandler:
  void OnLoadingStateChange(CefRefPtr<CefBrowser> browser,
                            bool isLoading,
                            bool canGoBack,
                            bool canGoForward) override;

  int tab_id() const { return tab_id_; }
  TabObserver* observer() const { return observer_; }

 private:
  int tab_id_ = 0;
  TabObserver* observer_ = nullptr;
  bool quit_on_close_ = false;
  CefRefPtr<KestrelRequestHandler> request_handler_;
  std::list<CefRefPtr<CefBrowser>> browsers_;

  IMPLEMENT_REFCOUNTING(KestrelClient);
};

}  // namespace kestrel
