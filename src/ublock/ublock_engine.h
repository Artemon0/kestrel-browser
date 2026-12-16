#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ublock/cosmetic_filtering.h"
#include "ublock/dynamic_net_filtering.h"
#include "ublock/html_filtering.h"

namespace kestrel {
namespace ublock {

struct ShieldStats {
  std::atomic<uint64_t> blocked_count{0};
  std::atomic<uint64_t> bytes_saved{0};
  std::atomic<bool> enabled{true};
};

struct BlockDecision {
  bool blocked = false;
  std::string rule;
};

// UBlockEngine - main uBlock Origin port facade.
// Combines network filtering, cosmetic filtering, and HTML filtering.
class UBlockEngine {
 public:
  static UBlockEngine& Instance();

  // Load filter list text (Adblock Plus / uBlock Origin syntax).
  void LoadFilterList(std::string_view list_text,
                      std::string_view list_name = "user");

  // Load built-in default filters.
  void LoadDefaultFilters() const;

  // Network filtering: returns true if the URL should be blocked.
  BlockDecision IsUrlBlocked(std::string_view src_url,
                             std::string_view des_url,
                             std::string_view resource_type = "") const;

  // Network filtering with just destination URL (when source is unknown).
  BlockDecision IsUrlBlocked(std::string_view des_url,
                             std::string_view resource_type = "") const;

  // Cosmetic CSS to inject into a page for this hostname.
  std::string GetCosmeticCss(std::string_view hostname) const;

  // Selectors to remove from DOM for this hostname.
  std::vector<std::string> GetDomRemovalSelectors(
      std::string_view hostname) const;

  // Strip tracking parameters from URL.
  std::string StripTrackingParams(std::string_view url) const;

  // Check if inline script body contains known tracker patterns.
  bool IsInlineTrackerScript(std::string_view script_body) const;

  void SetShieldEnabled(bool enabled);
  bool IsShieldEnabled() const;

  const ShieldStats& stats() const { return stats_; }

 private:
  UBlockEngine() = default;

  DynamicNetFiltering net_filter_;
  CosmeticFiltering cosmetic_filter_;
  HtmlFiltering html_filter_;
  mutable ShieldStats stats_;
};

}  // namespace ublock
}  // namespace kestrel
