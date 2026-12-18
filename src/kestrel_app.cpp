#include "kestrel_app.h"

#include <string>
#include <unordered_map>

#include "adguard_extension.h"
#include "include/cef_browser.h"
#include "include/cef_command_line.h"
#include "include/cef_id_mappers.h"
#include "include/cef_request_context.h"
#include "include/cef_values.h"
#include "include/wrapper/cef_helpers.h"
#include "kestrel_client.h"

namespace kestrel {

    CefRefPtr<CefClient> KestrelApp::GetDefaultClient() {
        // Used by Chrome style for every tab created via the Chrome UI (Ctrl+T, the
        // new-tab button, popups that we redirect to tabs, etc.).
        return new KestrelClient(&cache_);
    }

    void KestrelApp::OnBeforeCommandLineProcessing(const CefString &process_type,
                                                   CefRefPtr<CefCommandLine> command_line) {
        command_line->AppendSwitch("process-per-site");
        command_line->AppendSwitchWithValue("renderer-process-limit", "1");
        command_line->AppendSwitch("disable-background-networking");
        command_line->AppendSwitch("disable-component-update");
        command_line->AppendSwitch("disable-domain-reliability");
        command_line->AppendSwitch("disable-sync");
        command_line->AppendSwitch("no-pings");
        command_line->AppendSwitch("disable-popup-blocking");
        command_line->AppendSwitchWithValue("disable-features",
                                            "MediaRouter,OptimizationHints,BackForwardCache,"
                                            "InterestFeedContentSuggestions,AutofillServerCommunication");

        // Load the bundled AdGuard Browser Extension (MV3) automatically. The
        // extension directory is copied into the user data directory first because
        // Chromium needs write access there for generated declarativeNetRequest
        // ruleset indexes.
        if (process_type.empty()) {
            const std::string adguard_dir = PrepareBundledAdGuardExtension();
            if (!adguard_dir.empty()) {
                const std::string existing = command_line->GetSwitchValue("load-extension").ToString();
                const std::string value = existing.empty() ? adguard_dir : existing + "," + adguard_dir;
                command_line->AppendSwitchWithValue("load-extension", value);
            }
        }

#ifdef _WIN32
        const std::string platform_token = "Windows NT 10.0; Win64; x64";
#else
        const std::string platform_token = "X11; Linux x86_64";
#endif
        command_line->AppendSwitchWithValue("user-agent", "Mozilla/5.0 (" + platform_token +
                                                                  ") AppleWebKit/537.36 (KHTML, like Gecko) "
                                                                  "Kestrel/1.0.0 Safari/537.36");

        // Expose the V8 gc() function to the bundled AdGuard background worker so
        // it can release transient memory from its startup filter parsing instead of
        // holding 50+ MB of garbage until the browser's idle memory reducer runs.
        {
            const std::string existing = command_line->GetSwitchValue("js-flags").ToString();
            const std::string value =
                    existing.empty() ? "--expose-gc"
                                     : (existing.find("--expose-gc") == std::string::npos ? existing + " --expose-gc"
                                                                                          : existing);
            command_line->AppendSwitchWithValue("js-flags", value);
        }
    }

    void KestrelApp::OnContextInitialized() {
        CEF_REQUIRE_UI_THREAD();

        // Enable Cloudflare 1.1.1.1 DNS-over-HTTPS by default.
        if (auto ctx = CefRequestContext::GetGlobalContext()) {
            CefString err;
            auto mode_val = CefValue::Create();
            mode_val->SetString("secure");
            ctx->SetPreference("dns_over_https.mode", mode_val, err);

            auto tmpl_val = CefValue::Create();
            tmpl_val->SetString("https://cloudflare-dns.com/dns-query");
            ctx->SetPreference("dns_over_https.templates", tmpl_val, err);
        }

        // Create the main window with Chromium's own (Chrome style) UI. All visible
        // branding is overridden to Kestrel via the resource bundle handler below.
        CefWindowInfo window_info;
        window_info.runtime_style = CEF_RUNTIME_STYLE_CHROME;
        CefString(&window_info.window_name) = "Kestrel";
#ifdef _WIN32
        window_info.style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VISIBLE;
        window_info.ex_style = 0;
        window_info.bounds = {120, 120, 1280, 820};
#else
        window_info.bounds = {100, 100, 1280, 820};
#endif

        CefBrowserSettings browser_settings;
        browser_settings.background_color = CefColorSetARGB(255, 32, 33, 36);

        std::string start_url = "https://example.com";
        if (auto cmd = CefCommandLine::GetGlobalCommandLine()) {
            CefCommandLine::ArgumentList args;
            cmd->GetArguments(args);
            for (const auto &arg: args) {
                const std::string value = arg.ToString();
                if (!value.empty() && value[0] != '-' && value.find("://") != std::string::npos) {
                    start_url = value;
                    break;
                }
            }
        }

        CefRefPtr<KestrelClient> client(new KestrelClient(&cache_));
        CefBrowserHost::CreateBrowser(window_info, client, start_url, browser_settings, nullptr, nullptr);
    }

    bool KestrelApp::GetLocalizedString(int string_id, CefString &string) {
        struct BrandedString {
            const char *name;
            const char *value;
        };
        static const BrandedString kBrandedStrings[] = {
                {"IDS_PRODUCT_NAME", "Kestrel"},
                {"IDS_SHORT_PRODUCT_NAME", "Kestrel"},
                {"IDS_PRODUCT_DESCRIPTION", "Kestrel Browser"},
                {"IDS_ACCNAME_APP", "Kestrel"},
                {"IDS_WELCOME_TO_CHROME", "Welcome to Kestrel"},
                {"IDS_APP_MENU_YOUR_CHROME_HEADER", "Kestrel"},
                {"IDS_BROWSER_WINDOW_TITLE_FORMAT", "$1 - Kestrel"},
                {"IDS_CAPTIVE_PORTAL_BROWSER_WINDOW_TITLE_FORMAT", "$1 - Kestrel"},
                {"IDS_ACCESSIBLE_BROWSER_WINDOW_TITLE_FORMAT", "$1 - Kestrel"},
                {"IDS_ACCESSIBLE_BETA_BROWSER_WINDOW_TITLE_FORMAT", "$1 - Kestrel"},
                {"IDS_ACCESSIBLE_DEV_BROWSER_WINDOW_TITLE_FORMAT", "$1 - Kestrel"},
                {"IDS_ACCESSIBLE_CANARY_BROWSER_WINDOW_TITLE_FORMAT", "$1 - Kestrel"},
                {"IDS_ABOUT_VERSION_COMPANY_NAME", "Kestrel"},
                {"IDS_ABOUT_VERSION_COPYRIGHT", "Copyright Kestrel Browser"},
                {"IDS_PRODUCT_LOGO_ENTERPRISE_ALT_TEXT", "Kestrel"},
                {"IDS_SHORT_PRODUCT_LOGO_ALT_TEXT", "Kestrel"},
                {"IDS_TASK_MANAGER_TITLE", "Kestrel Task Manager"},
                {"IDS_SETTINGS_ABOUT_PROGRAM", "About Kestrel"},
                {"IDS_SETTINGS_GET_HELP_USING_CHROME", "Get help with Kestrel"},
                {"IDS_SETTINGS_CUSTOMIZE_YOUR_CHROME_PROFILE", "Customize your Kestrel profile"},
                {"IDS_SETTINGS_SIGNIN_CHROME_SIGNIN_OPTIONS_TITLE", "Kestrel sign-in options"},
                {"IDS_SETTINGS_SIGNIN_CHROME_SIGNIN_OPTIONS_DESC", "Sign-in options for Kestrel."},
                {"IDS_UNINSTALL_CHROME", "Uninstall Kestrel"},
                {"IDS_NEW_TAB_TITLE", "New Tab"},
        };

        static const std::unordered_map<int, std::string> kResolved = [] {
            std::unordered_map<int, std::string> map;
            for (const auto &entry: kBrandedStrings) {
                const int id = cef_id_for_pack_string_name(entry.name);
                if (id != 0) {
                    map.emplace(id, entry.value);
                }
            }
            return map;
        }();

        const auto it = kResolved.find(string_id);
        if (it == kResolved.end()) {
            return false;
        }
        string = CefString(it->second);
        return true;
    }

    bool KestrelApp::GetDataResource(int /*resource_id*/, void *& /*data*/, size_t & /*data_size*/) { return false; }

    bool KestrelApp::GetDataResourceForScale(int /*resource_id*/, ScaleFactor /*scale_factor*/, void *& /*data*/,
                                             size_t & /*data_size*/) {
        return false;
    }

} // namespace kestrel
