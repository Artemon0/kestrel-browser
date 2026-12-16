#pragma once

#include "ublock/ublock_engine.h"
#include "fast_asset_cache.h"
#include "include/cef_request_handler.h"
#include "include/cef_resource_request_handler.h"

namespace kestrel {

class KestrelResourceRequestHandler : public CefResourceRequestHandler {
 public:
  KestrelResourceRequestHandler(ublock::ShieldStats* stats, FastAssetCache* cache);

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
  KestrelRequestHandler(ublock::ShieldStats* stats, FastAssetCache* cache);

  CefRefPtr<CefResourceRequestHandler> GetResourceRequestHandler(
      CefRefPtr<CefBrowser> browser,
      CefRefPtr<CefFrame> frame,
      CefRefPtr<CefRequest> request,
      bool is_navigation,
      bool is_download,
      const CefString& request_initiator,
      bool& disable_default_handling) override;

 private:
  CefRefPtr<KestrelResourceRequestHandler> resource_handler_;

  IMPLEMENT_REFCOUNTING(KestrelRequestHandler);
};

}  // namespace kestrel
