#pragma once

#include <list>
#include "ublock/ublock_engine.h"
#include "fast_asset_cache.h"
#include "include/cef_client.h"
#include "kestrel_request_handler.h"

namespace kestrel {

class KestrelClient : public CefClient,
                      public CefLifeSpanHandler,
                      public CefDisplayHandler {
 public:
  KestrelClient(ublock::ShieldStats* stats, FastAssetCache* cache);

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override { return request_handler_; }

  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  bool DoClose(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

 private:
  CefRefPtr<KestrelRequestHandler> request_handler_;
  std::list<CefRefPtr<CefBrowser>> browsers_;

  IMPLEMENT_REFCOUNTING(KestrelClient);
};

}  // namespace kestrel
