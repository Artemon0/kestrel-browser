#pragma once

#include "fast_asset_cache.h"
#include "include/cef_request_handler.h"
#include "include/cef_resource_request_handler.h"
#include "tab_observer.h"
#include "ublock/ublock_engine.h"

namespace kestrel {

class KestrelResourceRequestHandler : public CefResourceRequestHandler {
 public:
  KestrelResourceRequestHandler(ublock::ShieldStats* stats,
                                FastAssetCache* cache);

  ReturnValue OnBeforeResourceLoad(CefRefPtr<CefBrowser> browser,
                                   CefRefPtr<CefFrame> frame,
                                   CefRefPtr<CefRequest> request,
                                   CefRefPtr<CefCallback> callback) override;

  CefRefPtr<CefResourceHandler> GetResourceHandler(
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      CefRefPtr<CefRequest> request) override;

  CefRefPtr<CefResponseFilter> GetResourceResponseFilter(
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      CefRefPtr<CefRequest> request,
      CefRefPtr<CefResponse> response) override;

 private:
  ublock::ShieldStats* stats_;
  FastAssetCache* cache_;

  IMPLEMENT_REFCOUNTING(KestrelResourceRequestHandler);
};

class KestrelRequestHandler : public CefRequestHandler {
 public:
  KestrelRequestHandler(ublock::ShieldStats* stats,
                        FastAssetCache* cache,
                        TabObserver* observer = nullptr,
                        int tab_id = 0);

  CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      CefRefPtr<CefRequest> request,
      bool is_navigation,
      bool is_download,
      const CefString& request_initiator,
      bool& disable_default_handling) override;

  // Redirect requests that would open a new window/tab into our tab engine.
  bool OnOpenURLFromTab(CefRefPtr<CefBrowser> browser,
                        CefRefPtr<CefFrame> frame,
                        const CefString& target_url,
                        WindowOpenDisposition target_disposition,
                        bool user_gesture) override;

 private:
  CefRefPtr<KestrelResourceRequestHandler> resource_handler_;
  TabObserver* observer_ = nullptr;
  int tab_id_ = 0;

  IMPLEMENT_REFCOUNTING(KestrelRequestHandler);
};

}  // namespace kestrel
