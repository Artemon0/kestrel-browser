#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "filter_list.h"

namespace kestrel {

struct ShieldStats {
  std::atomic<bool> shield_enabled{true};
  std::atomic<uint64_t> blocked_count{0};
  std::atomic<uint64_t> bytes_saved{0};
  std::atomic<uint64_t> cache_hits{0};
};

struct BlockDecision {
  bool blocked = false;
  std::string category;
  std::string rule;
};

struct StripResult {
  std::string clean_url;
  int stripped_count = 0;
};

class AdBlockEngine {
 public:
  static AdBlockEngine& Instance();

  // Load an Adblock Plus filter list from text.
  void LoadFilterList(std::string_view list_text, std::string_view list_name) const;

  // Load built-in default filters (EasyList/EasyPrivacy-style rules covering
  // common ad/tracker domains and the checkadblock.ru test set).
  void LoadDefaultFilters() const;

   // Returns true if the URL should be blocked. resource_type is one of
   // "", "script", "image", "stylesheet", "font", "xhr".
   BlockDecision IsUrlBlocked(std::string_view raw_url,
                              std::string_view resource_type = "") const;

   // CSS rules to inject into the page for cosmetic (element-hiding) filters
   // that match this page's URL.
   std::string GetCosmeticCss(std::string_view page_url) const;

   // Ensures default filters are loaded (lazy init, safe to call from const
   // methods).
   void EnsureDefaultFiltersLoaded() const;

   StripResult StripTrackingParams(std::string_view raw_url) const;
  bool IsInlineTrackerScript(std::string_view script_body) const;

  void SetShieldEnabled(bool enabled);
  bool IsShieldEnabled() const;

 private:
  AdBlockEngine() = default;

  bool MatchNetworkRule(const FilterRule& rule, std::string_view host,
                        std::string_view path_query,
                        std::string_view resource_type) const;
  bool HostMatchesPattern(std::string_view host, std::string_view pattern) const;

  mutable std::vector<FilterRule> network_rules_;
  mutable std::vector<FilterRule> cosmetic_rules_;
  std::atomic<bool> shield_enabled_{true};
};

}  // namespace kestrel
