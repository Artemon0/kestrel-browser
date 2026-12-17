#pragma once

#include "fast_asset_cache.h"
#include "include/cef_app.h"
#include "include/cef_resource_bundle_handler.h"
#include "ublock/ublock_engine.h"

namespace kestrel {

class KestrelApp : public CefApp,
                   public CefBrowserProcessHandler,
                   public CefResourceBundleHandler {
 public:
  KestrelApp() = default;

  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override {
    return this;
  }
  CefRefPtr<CefResourceBundleHandler> GetResourceBundleHandler() override {
    return this;
  }

  CefRefPtr<CefClient> GetDefaultClient() override;

  void OnBeforeCommandLineProcessing(
      const CefString& process_type,
      CefRefPtr<CefCommandLine> command_line) override;
  void OnContextInitialized() override;

  // CefResourceBundleHandler: rebrand Chromium's visible product strings.
  bool GetLocalizedString(int string_id, CefString& string) override;
  bool GetDataResource(int resource_id,
                       void*& data,
                       size_t& data_size) override;
  bool GetDataResourceForScale(int resource_id,
                               ScaleFactor scale_factor,
                               void*& data,
                               size_t& data_size) override;

 private:
  ublock::ShieldStats stats_;
  FastAssetCache cache_;

  IMPLEMENT_REFCOUNTING(KestrelApp);
};

}  // namespace kestrel
