#include "kestrel_client.h"

#include "include/cef_app.h"
#include "include/wrapper/cef_helpers.h"

namespace kestrel {

KestrelClient::KestrelClient(ublock::ShieldStats* stats, FastAssetCache* cache)
    : request_handler_(new KestrelRequestHandler(stats, cache)) {}

void KestrelClient::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  CEF_REQUIRE_UI_THREAD();
  browsers_.push_back(browser);
}

bool KestrelClient::DoClose(CefRefPtr<CefBrowser> /*browser*/) {
  CEF_REQUIRE_UI_THREAD();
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
  if (browsers_.empty()) {
    CefQuitMessageLoop();
  }
}

}  // namespace kestrel
