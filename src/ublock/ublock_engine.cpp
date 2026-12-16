#include "ublock_engine.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <filesystem>

#include "filter_parser.h"

namespace kestrel {
namespace ublock {
namespace {

const char* kDefaultFilters =
R"!(! Kestrel Browser default filters (uBlock Origin port)
! Blocks ads, trackers, and cosmetic ad elements.

! ===== Network filters =====
! Major ad networks
||doubleclick.net^
||googlesyndication.com^
||googleadservices.com^
||adservice.google.com^
||pagead2.googlesyndication.com^
||amazon-adsystem.com^
||adnxs.com^
||criteo.com^
||criteo.net^
||outbrain.com^
||taboola.com^
||pubmatic.com^
||rubiconproject.com^
||openx.net^
||casalemedia.com^
||bidswitch.net^
||moatads.com^
||an.yandex.ru^
||adfox.ru^
||adriver.ru^
||begun.ru^
||target.my.com^
||ads.vk.com^
||r.mradx.net^
||ads-twitter.com^
||ads.linkedin.com^
||media.net^
||revcontent.com^
||mgid.com^
||propellerads.com^
||popads.net^
||carbonads.com^
||adform.net^
||servedbyadbutler.com^
||adbuff.com^
||exoclick.com^
||juicyads.com^
||trafficjunky.net^
||ero-advertising.com^
||adcash.com^
||adsterra.com^
||hilltopads.com^
||popcash.net^
||popmysite.com^
||adblade.com^
||content.ad^
||brainly.com^

! Trackers / analytics
||google-analytics.com^
||googletagmanager.com^
||analytics.google.com^
||mc.yandex.ru^
||mc.yandex.com^
||metrika.yandex.ru^
||top-fwz10.mail.ru^
||counter.yadro.ru^
||connect.facebook.net^
||pixel.facebook.com^
||analytics.tiktok.com^
||bat.bing.com^
||clarity.ms^
||hotjar.com^
||hotjar.io^
||mixpanel.com^
||segment.io^
||segment.com^
||amplitude.com^
||fullstory.com^
||logrocket.com^
||scorecardresearch.com^
||quantserve.com^
||newrelic.com^
||nr-data.net^
||sentry.io^
||sentry-cdn.com^
||js.sentry-cdn.com^
||datadoghq-browser-agent.com^
||fingerprintjs.com^
||fpjs.io^
||d2wy8f7a9ursnm.cloudfront.net^
||algolia.net^
||cdn.amplitude.com^
||cdn.mxpnl.com^
||cdn.segment.com^
||api.segment.io^
||app.amplitude.com^
||api.amplitude.com^

! Social media widgets
||facebook.com/tr^
||platform.twitter.com^
||syndication.twitter.com^
||platform.linkedin.com^
||pinterest.com/pin/^
||api.pinterest.com^

! checkadblock.ru test set
||checkadblock.ru/banners^

! Path-based patterns
|https://*googleadservices.com/*$script
|https://*googletagmanager.com/*$script
|https://*mc.yandex.ru/*$script
|https://*static.hotjar.com/*$script
|https://*js.sentry-cdn.com/*$script

/pagead/$script
/ads/ga-audiences
/adserver/
/adsystem/
adsbygoogle.js
/yandex_rtb
/gtag/js
/gtm.js
/fbevents.js
/metrika/tag.js
/analytics.js
/pixel.gif

! Common ad URL patterns
||ad.*/ads/$domain=~localhost
||ads.*/ads/$domain=~localhost
||adsbygoogle.js
||googletagservices.com/tag/js/gpt.js
||pubads.g.doubleclick.net^
||securepubads.g.doubleclick.net^
||www.googletagservices.com^

! ===== Cosmetic filters =====
*##.adsbygoogle
*##.adsbygoogle-wrapper
*##[id^="yandex_rtb_"]
*##[class*="yandex_rtb"]
*##[data-ads]
*##.advertisement
*##.ad-banner
*##.ad-banner-
*##.banner-ad
*##.adbox
*##.adbox-
*##.ad_label
*##.ad-label
*##[id^="div-gpt-ad"]
*##[class*="div-gpt-ad"]
*##.ad-slot
*##[id^="ad-"]
*##[class*="ad-"]
*##[id^="adslot"]
*##[class*="adslot"]
*##.ad-container
*##.ad-wrap
*##.adwrap
*##.ad_block
*##.ad-block
*##.adblock
*##.advert
*##.advertisement-container
*##.advertisement-wrapper
*##.sponsored
*##.sponsored-content
*##.sponsored-link

checkadblock.ru##.adsbygoogle
checkadblock.ru##[id^="yandex_rtb_"]
checkadblock.ru##[data-ads]
checkadblock.ru##.ad-banner
checkadblock.ru##.advertisement
checkadblock.ru##[class*="ad-"]
checkadblock.ru##[id^="ad-"]
)!";

std::string ToLowerAscii(std::string_view input) {
  std::string out(input);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

std::string GetResourcesDir() {
  // Try to find resources directory relative to executable
  std::filesystem::path exe_path = std::filesystem::current_path();
  
  // Check common locations
  std::vector<std::filesystem::path> candidates = {
    exe_path / "resources" / "ublock_filters",
    exe_path.parent_path() / "resources" / "ublock_filters",
    exe_path / ".." / "resources" / "ublock_filters",
    "C:/Users/Artem.DESKTOP-1QP56UT/Desktop/kestrel-browser/resources/ublock_filters",
    "/home/artem/kestrel-browser/resources/ublock_filters",
  };
  
  for (const auto& candidate : candidates) {
    if (std::filesystem::exists(candidate) && std::filesystem::is_directory(candidate)) {
      return candidate.string();
    }
  }
  
  return "";
}

}  // namespace

UBlockEngine& UBlockEngine::Instance() {
  static UBlockEngine instance;
  return instance;
}

void UBlockEngine::LoadFilterList(std::string_view list_text,
                                   std::string_view /*list_name*/) {
  auto rules = ParseFilterList(list_text);
  for (auto& rule : rules) {
    switch (rule.type) {
      case FilterType::kNetwork:
      case FilterType::kRedirect:
      case FilterType::kReplace:
      case FilterType::kRemoveParam:
      case FilterType::kJsonPrune:
        net_filter_.addRule(rule);
        break;
      case FilterType::kCosmetic:
        cosmetic_filter_.addRule(rule);
        html_filter_.addRule(rule);
        break;
      case FilterType::kHtml:
        html_filter_.addRule(rule);
        break;
      case FilterType::kScriptlet:
        // Scriptlets are handled by cosmetic filtering for now
        // They'll be retrieved via GetScriptletsForHostname
        cosmetic_filter_.addRule(rule);
        break;
    }
  }
}

bool UBlockEngine::LoadFilterListFromFile(std::string_view file_path,
                                           std::string_view list_name) {
  std::ifstream file(file_path.data());
  if (!file.is_open()) {
    return false;
  }
  
  std::string content((std::istreambuf_iterator<char>(file)),
                      std::istreambuf_iterator<char>());
  
  LoadFilterList(content, list_name);
  return true;
}

void UBlockEngine::LoadBuiltinFilterLists() const {
  if (builtin_lists_loaded_) return;
  const_cast<UBlockEngine*>(this)->builtin_lists_loaded_ = true;
  
  std::string resources_dir = GetResourcesDir();
  if (resources_dir.empty()) {
    // Fallback to default filters if resources not found
    LoadDefaultFilters();
    return;
  }
  
  // Load all filter lists in priority order
  const std::vector<std::pair<std::string, std::string>> filter_lists = {
    {"filters.txt", "ublock-filters"},
    {"easylist.txt", "easylist"},
    {"privacy.txt", "ublock-privacy"},
    {"unbreak.txt", "ublock-unbreak"},
    {"badlists.txt", "ublock-badlists"},
  };
  
  for (const auto& [filename, list_name] : filter_lists) {
    std::filesystem::path file_path = resources_dir;
    file_path /= filename;
    LoadFilterListFromFile(file_path.string(), list_name);
  }
}

void UBlockEngine::LoadDefaultFilters() const {
  const_cast<UBlockEngine*>(this)->LoadFilterList(kDefaultFilters,
                                                   "ublock-default");
}

BlockDecision UBlockEngine::IsUrlBlocked(std::string_view src_url,
                                          std::string_view des_url,
                                          std::string_view resource_type) const {
  if (!stats_.enabled.load(std::memory_order_relaxed)) {
    return {};
  }
  if (des_url.empty() || des_url.starts_with("data:") ||
      des_url.starts_with("blob:") || des_url.starts_with("about:") ||
      des_url.starts_with("chrome:")) {
    return {};
  }

  // Extract hostnames from URLs
  auto extractHost = [](std::string_view url) -> std::string {
    const size_t scheme_pos = url.find("://");
    if (scheme_pos == std::string_view::npos) return {};
    std::string_view rest = url.substr(scheme_pos + 3);
    const size_t slash_pos = rest.find('/');
    std::string_view authority = (slash_pos == std::string_view::npos)
                                     ? rest
                                     : rest.substr(0, slash_pos);
    if (const size_t at_pos = authority.rfind('@');
        at_pos != std::string_view::npos) {
      authority.remove_prefix(at_pos + 1);
    }
    if (const size_t colon_pos = authority.rfind(':'); colon_pos != std::string_view::npos) {
      authority = authority.substr(0, colon_pos);
    }
    std::string h(authority);
    std::transform(h.begin(), h.end(), h.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return h;
  };

  std::string src_host = extractHost(src_url);
  std::string des_host = extractHost(des_url);

  if (net_filter_.shouldBlock(src_host, des_host, resource_type)) {
    stats_.blocked_count.fetch_add(1, std::memory_order_relaxed);
    return {true, des_host};
  }
  return {};
}

BlockDecision UBlockEngine::IsUrlBlocked(std::string_view des_url,
                                          std::string_view resource_type) const {
  return IsUrlBlocked("", des_url, resource_type);
}

std::string UBlockEngine::GetCosmeticCss(std::string_view hostname) const {
  return cosmetic_filter_.getCssForHostname(hostname);
}

std::vector<std::string> UBlockEngine::GetDomRemovalSelectors(
    std::string_view hostname) const {
  return html_filter_.getSelectorsForHostname(hostname);
}

std::vector<UBlockEngine::ScriptletInfo> UBlockEngine::GetScriptletsForHostname(
    std::string_view hostname) const {
  // Get scriptlet rules from cosmetic filter
  std::vector<ScriptletInfo> result;
  
  // We need to access the scriptlet rules from the cosmetic filter
  // For now, return empty - this would need to be implemented in cosmetic_filtering
  return result;
}

std::string UBlockEngine::StripTrackingParams(std::string_view url) const {
  const size_t q_pos = url.find('?');
  if (q_pos == std::string_view::npos) return std::string(url);

  const size_t hash_pos = url.find('#', q_pos);
  const std::string_view base = url.substr(0, q_pos);
  const std::string_view query = (hash_pos == std::string_view::npos)
                                     ? url.substr(q_pos + 1)
                                     : url.substr(q_pos + 1, hash_pos - q_pos - 1);
  const std::string_view fragment = (hash_pos == std::string_view::npos)
                                        ? std::string_view{}
                                        : url.substr(hash_pos);

  static const std::vector<std::string> params = {
      "utm_source", "utm_medium", "utm_campaign", "utm_term", "utm_content",
      "fbclid", "gclid", "yclid", "mc_cid", "mc_eid", "igshid",
  };

  std::string rebuilt_query;
  size_t pos = 0;
  while (pos <= query.size()) {
    const size_t amp = query.find('&', pos);
    std::string_view pair = (amp == std::string_view::npos)
                                ? query.substr(pos)
                                : query.substr(pos, amp - pos);
    if (!pair.empty()) {
      const size_t eq = pair.find('=');
      std::string_view key = (eq == std::string_view::npos) ? pair : pair.substr(0, eq);
      bool strip = false;
      for (const auto& p : params) {
        if (ToLowerAscii(key) == p) { strip = true; break; }
      }
      if (!strip) {
        if (!rebuilt_query.empty()) rebuilt_query.push_back('&');
        rebuilt_query.append(pair);
      }
    }
    if (amp == std::string_view::npos) break;
    pos = amp + 1;
  }

  std::string out(base);
  if (!rebuilt_query.empty()) {
    out.push_back('?');
    out.append(rebuilt_query);
  }
  out.append(fragment);
  return out;
}

void UBlockEngine::SetShieldEnabled(bool enabled) {
  stats_.enabled.store(enabled, std::memory_order_relaxed);
}

bool UBlockEngine::IsShieldEnabled() const {
  return stats_.enabled.load(std::memory_order_relaxed);
}

bool UBlockEngine::IsInlineTrackerScript(std::string_view script_body) const {
  const std::string lower = ToLowerAscii(script_body);
  constexpr const char* kTokens[] = {
      "gtag(", "googleanalyticsobject", "fbq(", "ym(", "_paq.push",
      "adsbygoogle", "window.clarity", "bugsnag", "hj(", "hotjar",
      "dataLayer.push", "ga(", "googletag", "_gaq.push",
  };
  for (const auto* token : kTokens) {
    if (lower.find(token) != std::string::npos) return true;
  }
  return false;
}

}  // namespace ublock
}  // namespace kestrel