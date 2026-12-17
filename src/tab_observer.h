#pragma once

#include <string>

#include "include/cef_browser.h"

namespace kestrel {

// Receives browser events for a single tab. All strings are UTF-8.
class TabObserver {
 public:
  virtual ~TabObserver() = default;

  virtual void OnBrowserCreated(int tab_id, CefRefPtr<CefBrowser> browser) = 0;
  virtual void OnBrowserClosed(int tab_id) = 0;
  virtual void OnTitleChanged(int tab_id, const std::string& title) = 0;
  virtual void OnAddressChanged(int tab_id, const std::string& url) = 0;
  virtual void OnLoadingStateChanged(int tab_id,
                                     bool is_loading,
                                     bool can_go_back,
                                     bool can_go_forward) = 0;
  virtual void OnOpenNewTab(const std::string& url) = 0;
};

}  // namespace kestrel
