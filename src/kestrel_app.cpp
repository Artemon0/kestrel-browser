#include "kestrel_app.h"

#include "include/cef_browser.h"
#include "include/cef_request_context.h"
#include "include/cef_values.h"
#include "include/wrapper/cef_helpers.h"
#include "kestrel_client.h"

namespace kestrel {

void KestrelApp::OnBeforeCommandLineProcessing(
    const CefString& /*process_type*/,
    CefRefPtr<CefCommandLine> command_line) {
  command_line->AppendSwitch("process-per-site");
  command_line->AppendSwitchWithValue("renderer-process-limit", "1");
  command_line->AppendSwitch("disable-background-networking");
  command_line->AppendSwitch("disable-component-update");
  command_line->AppendSwitch("disable-domain-reliability");
  command_line->AppendSwitch("disable-sync");
  command_line->AppendSwitch("no-pings");
  command_line->AppendSwitchWithValue(
      "disable-features",
      "MediaRouter,OptimizationHints,BackForwardCache,"
      "InterestFeedContentSuggestions,AutofillServerCommunication");

  command_line->AppendSwitchWithValue(
      "user-agent",
      "Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
      "AppleWebKit/537.36 (KHTML, like Gecko) "
      "Chrome/131.0.0.0 Safari/537.36");
}

void KestrelApp::OnContextInitialized() {
  CEF_REQUIRE_UI_THREAD();

  // Enable Cloudflare 1.1.1.1 DNS-over-HTTPS by default
  if (auto ctx = CefRequestContext::GetGlobalContext()) {
    CefString err;
    auto mode_val = CefValue::Create();
    mode_val->SetString("secure");
    ctx->SetPreference("dns_over_https.mode", mode_val, err);

    auto tmpl_val = CefValue::Create();
    tmpl_val->SetString("https://cloudflare-dns.com/dns-query");
    ctx->SetPreference("dns_over_https.templates", tmpl_val, err);
  }

  CefWindowInfo window_info;
  window_info.runtime_style = CEF_RUNTIME_STYLE_CHROME;

  CefBrowserSettings browser_settings;
  CefRefPtr<KestrelClient> client(new KestrelClient(&stats_, &cache_));

  CefBrowserHost::CreateBrowser(window_info, client, "https://example.com",
                                browser_settings, nullptr, nullptr);
}

}  // namespace kestrel
