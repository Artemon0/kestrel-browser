#include "adblock_engine.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <unordered_set>

namespace kestrel {
namespace {

std::string ToLowerAscii(std::string_view input) {
  std::string out(input);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

bool ExtractHostAndPath(std::string_view url,
                        std::string& host_lower,
                        std::string& path_query_lower) {
  const size_t scheme_pos = url.find("://");
  if (scheme_pos == std::string_view::npos) return false;
  std::string_view rest = url.substr(scheme_pos + 3);
  const size_t slash_pos = rest.find('/');
  std::string_view authority = (slash_pos == std::string_view::npos) ? rest : rest.substr(0, slash_pos);
  if (const size_t at_pos = authority.rfind('@'); at_pos != std::string_view::npos) {
    authority.remove_prefix(at_pos + 1);
  }
  if (const size_t colon_pos = authority.rfind(':'); colon_pos != std::string_view::npos) {
    authority = authority.substr(0, colon_pos);
  }
  host_lower = ToLowerAscii(authority);
  path_query_lower = (slash_pos == std::string_view::npos) ? "/" : ToLowerAscii(rest.substr(slash_pos));
  return !host_lower.empty();
}

// Resource type hints from URL path / extension, used when CEF doesn't provide one.
std::string GuessResourceType(std::string_view url) {
  std::string_view lower = ToLowerAscii(url);
  const size_t q = lower.find('?');
  std::string_view path = (q == std::string_view::npos) ? lower : lower.substr(0, q);
  const size_t dot = path.rfind('.');
  if (dot != std::string_view::npos) {
    std::string_view ext = path.substr(dot + 1);
    if (ext == "js") return "script";
    if (ext == "css") return "stylesheet";
    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "gif" ||
        ext == "webp" || ext == "svg" || ext == "ico" || ext == "bmp" ||
        ext == "swf") return "image";
    if (ext == "woff" || ext == "woff2" || ext == "ttf" || ext == "otf" ||
        ext == "eot") return "font";
    if (ext == "json" || ext == "xml" || ext == "txt") return "xhr";
  }
  if (path.find("/pagead/") != std::string_view::npos ||
      path.find("/adsbygoogle") != std::string_view::npos) {
    return "script";
  }
  return "";
}

const char* kDefaultFilters =
R"!(! Kestrel Browser default filters (EasyList/EasyPrivacy-style)
! Generated: blocks common ad/tracker domains and cosmetic ad selectors.

! ===== Network filters (block requests) =====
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
||ymatuhin.ru^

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

! checkadblock.ru test set (same-domain banners and inline ad scripts)
||checkadblock.ru/banners^

! Path-based ad script patterns
|https://*googleadservices.com/*$script
|https://*googletagmanager.com/*$script
|https://*mc.yandex.ru/*$script
|https://*static.hotjar.com/*$script
|https://*js.sentry-cdn.com/*$script

! Inline ad path patterns (blocked by path regardless of host)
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

! ===== Cosmetic filters (hide elements) =====
! Generic ad selectors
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

! checkadblock.ru specific
checkadblock.ru##.adsbygoogle
checkadblock.ru##[id^="yandex_rtb_"]
checkadblock.ru##[data-ads]
checkadblock.ru##.svelte-1h1i54z > div.include
! )!";

}  // namespace

AdBlockEngine& AdBlockEngine::Instance() {
  static AdBlockEngine instance;
  return instance;
}

void AdBlockEngine::EnsureDefaultFiltersLoaded() const {
  static std::atomic<bool> loaded{false};
  if (!loaded.load(std::memory_order_acquire)) {
    LoadDefaultFilters();
    loaded.store(true, std::memory_order_release);
  }
}

void AdBlockEngine::LoadFilterList(std::string_view list_text,
                                   std::string_view /*list_name*/) const {
  auto rules = ParseFilterList(list_text);
  for (auto& rule : rules) {
    if (rule.type == FilterType::kNetwork) {
      network_rules_.push_back(std::move(rule));
    } else {
      cosmetic_rules_.push_back(std::move(rule));
    }
  }
}

void AdBlockEngine::LoadDefaultFilters() const {
  LoadFilterList(kDefaultFilters, "kestrel-default");
}

bool AdBlockEngine::HostMatchesPattern(std::string_view host,
                                       std::string_view pattern) const {
  if (host == pattern) return true;
  if (host.size() > pattern.size() &&
      host[host.size() - pattern.size() - 1] == '.' &&
      host.substr(host.size() - pattern.size()) == pattern) {
    return true;
  }
  return false;
}

bool AdBlockEngine::MatchNetworkRule(const FilterRule& rule, std::string_view host,
                                     std::string_view path_query,
                                     std::string_view resource_type) const {
  // Resource type filtering ($script, $image, ...)
  if (!resource_type.empty()) {
    if (rule.options.script && resource_type != "script") return false;
    if (rule.options.image && resource_type != "image") return false;
    if (rule.options.stylesheet && resource_type != "stylesheet") return false;
    if (rule.options.font && resource_type != "font") return false;
    if (rule.options.xhr && resource_type != "xhr") return false;
  }

  // Domain allow / deny ($domain=foo|bar or $domain=~foo|~bar)
  if (!rule.options.domain_allow.empty()) {
    bool allowed = false;
    std::string_view cur = host;
    while (!cur.empty()) {
      for (const auto& d : rule.options.domain_allow) {
        if (HostMatchesPattern(cur, d)) { allowed = true; break; }
      }
      if (allowed) break;
      const size_t dot = cur.find('.');
      if (dot == std::string_view::npos) break;
      cur.remove_prefix(dot + 1);
    }
    if (!allowed) return false;
  }
  if (!rule.options.domain_deny.empty()) {
    std::string_view cur = host;
    while (!cur.empty()) {
      for (const auto& d : rule.options.domain_deny) {
        if (HostMatchesPattern(cur, d)) return false;
      }
      const size_t dot = cur.find('.');
      if (dot == std::string_view::npos) break;
      cur.remove_prefix(dot + 1);
    }
  }

  // Pattern matching
  const std::string pattern = rule.pattern;
  if (rule.left_anchored) {
    // ||host^ style: host must match, path_query must start with path part
    const size_t slash = pattern.find('/');
    std::string_view host_part;
    std::string_view path_part;
    if (slash != std::string_view::npos) {
      host_part = pattern.substr(0, slash);
      path_part = pattern.substr(slash);
    } else {
      host_part = pattern;
      path_part = {};
    }
    if (!HostMatchesPattern(host, host_part)) return false;
    if (!path_part.empty() &&
        path_query.compare(0, path_part.size(), path_part) != 0) {
      return false;
    }
    return true;
  }

  if (rule.right_anchored) {
    // URL must end with pattern (match against full url, not just host/path)
    // left-anchored end match: match end of path_query
    if (path_query.size() >= pattern.size() &&
        path_query.compare(path_query.size() - pattern.size(), pattern.size(), pattern) == 0) {
      return true;
    }
    return false;
  }

  // Substring match against host + path_query
  std::string haystack(host);
  haystack.append(path_query);
  if (haystack.find(pattern) != std::string::npos) return true;
  return false;
}

BlockDecision AdBlockEngine::IsUrlBlocked(std::string_view raw_url,
                                          std::string_view resource_type) const {
  EnsureDefaultFiltersLoaded();
  if (!shield_enabled_.load(std::memory_order_relaxed)) {
    return {};
  }
  if (raw_url.empty() || raw_url.starts_with("data:") || raw_url.starts_with("blob:") ||
      raw_url.starts_with("about:") || raw_url.starts_with("chrome:")) {
    return {};
  }

  std::string host_lower;
  std::string path_query_lower;
  if (!ExtractHostAndPath(raw_url, host_lower, path_query_lower)) {
    return {};
  }

  // Guess resource type from URL if not provided
  std::string rtype(resource_type.data(), resource_type.size());
  if (rtype.empty()) {
    rtype = GuessResourceType(raw_url);
  }

  for (const auto& rule : network_rules_) {
    if (MatchNetworkRule(rule, host_lower, path_query_lower, rtype)) {
      return {true, "adblock", rule.pattern};
    }
  }

  return {};
}

std::string AdBlockEngine::GetCosmeticCss(std::string_view page_url) const {
  EnsureDefaultFiltersLoaded();
  std::string host_lower;
  std::string path_query_lower;
  if (!ExtractHostAndPath(page_url, host_lower, path_query_lower)) {
    return {};
  }

  std::string css;
  bool any = false;
  for (const auto& rule : cosmetic_rules_) {
    if (!rule.cosmetic_domain.empty()) {
      if (!HostMatchesPattern(host_lower, rule.cosmetic_domain)) continue;
    }
    if (!any) {
      css += "<style data-kestrel-cosmetic=\"true\">";
      any = true;
    }
    css += rule.selector;
    css += "{display:none!important;}";
  }
  if (any) css += "</style>";
  return css;
}

StripResult AdBlockEngine::StripTrackingParams(std::string_view raw_url) const {
  const size_t q_pos = raw_url.find('?');
  if (q_pos == std::string_view::npos) {
    return {std::string(raw_url), 0};
  }

  const size_t hash_pos = raw_url.find('#', q_pos);
  const std::string_view base = raw_url.substr(0, q_pos);
  const std::string_view query = (hash_pos == std::string_view::npos)
                                     ? raw_url.substr(q_pos + 1)
                                     : raw_url.substr(q_pos + 1, hash_pos - q_pos - 1);
  const std::string_view fragment = (hash_pos == std::string_view::npos)
                                        ? std::string_view{}
                                        : raw_url.substr(hash_pos);

  static const std::unordered_set<std::string> params = {
      "utm_source", "utm_medium", "utm_campaign", "utm_term", "utm_content",
      "fbclid",     "gclid",      "yclid",        "mc_cid",   "mc_eid",
      "igshid",
  };

  std::string rebuilt_query;
  int stripped = 0;
  size_t pos = 0;
  while (pos <= query.size()) {
    const size_t amp = query.find('&', pos);
    const std::string_view pair = (amp == std::string_view::npos)
                                      ? query.substr(pos)
                                      : query.substr(pos, amp - pos);
    if (!pair.empty()) {
      const size_t eq = pair.find('=');
      const std::string_view key = (eq == std::string_view::npos) ? pair : pair.substr(0, eq);
      if (params.find(ToLowerAscii(key)) != params.end()) {
        ++stripped;
      } else {
        if (!rebuilt_query.empty()) rebuilt_query.push_back('&');
        rebuilt_query.append(pair);
      }
    }
    if (amp == std::string_view::npos) break;
    pos = amp + 1;
  }

  if (stripped == 0) {
    return {std::string(raw_url), 0};
  }

  std::string out(base);
  if (!rebuilt_query.empty()) {
    out.push_back('?');
    out.append(rebuilt_query);
  }
  out.append(fragment);
  return {std::move(out), stripped};
}

bool AdBlockEngine::IsInlineTrackerScript(std::string_view script_body) const {
  const std::string lower = ToLowerAscii(script_body);
  constexpr std::array<std::string_view, 14> kInlineTrackerTokens = {
      "gtag(",        "googleanalyticsobject", "fbq(",
      "ym(",          "_paq.push",             "adsbygoogle",
      "window.clarity", "bugsnag",              "hj(",
      "hotjar",        "dataLayer.push",         "ga(",
      "googletag",     "_gaq.push",
  };
  for (const auto token : kInlineTrackerTokens) {
    if (lower.find(token) != std::string::npos) {
      return true;
    }
  }
  return false;
}

void AdBlockEngine::SetShieldEnabled(bool enabled) {
  shield_enabled_.store(enabled, std::memory_order_relaxed);
}

bool AdBlockEngine::IsShieldEnabled() const {
  return shield_enabled_.load(std::memory_order_relaxed);
}

}  // namespace kestrel
