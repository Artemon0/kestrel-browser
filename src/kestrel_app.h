#pragma once

#include <memory>

#include "browser_window.h"
#include "fast_asset_cache.h"
#include "include/cef_app.h"
#include "ublock/ublock_engine.h"

namespace kestrel {

class KestrelApp : public CefApp, public CefBrowserProcessHandler {
 public:
  KestrelApp() = default;

  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override {
    return this;
  }

  void OnBeforeCommandLineProcessing(
      const CefString& process_type,
      CefRefPtr<CefCommandLine> command_line) override;
  void OnContextInitialized() override;

 private:
  ublock::ShieldStats stats_;
  FastAssetCache cache_;
  std::unique_ptr<BrowserWindow> window_;

  IMPLEMENT_REFCOUNTING(KestrelApp);
};

}  // namespace kestrel
