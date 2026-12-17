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
  std::atomic<uint64_t> cache_hits{0};
  std::atomic<bool> enabled{true};
};

struct BlockDecision {
  bool blocked = false;
  std::string rule;
  std::string redirect_url;    // For $redirect= rules
  std::string replace_pattern; // For $replace= rules
  std::string replace_replacement;
  std::vector<std::string> removeparams; // For $removeparam= rules
  std::vector<std::string> jsonprune_paths; // For $jsonprune= rules
  std::string scriptlet_name;  // For ##+js() rules
  std::vector<std::string> scriptlet_args;
};

// UBlockEngine - main uBlock Origin port facade.
// Combines network filtering, cosmetic filtering, and HTML filtering.
class UBlockEngine {
 public:
  static UBlockEngine& Instance();

  // Load filter list text (Adblock Plus / uBlock Origin syntax).
  void LoadFilterList(std::string_view list_text,
                      std::string_view list_name = "user") const;

  // Load filter list from file.
  bool LoadFilterListFromFile(std::string_view file_path,
                              std::string_view list_name = "file") const;

  // Load all built-in uBlock filter lists from resources directory.
  void LoadBuiltinFilterLists() const;

  // Load built-in default filters (legacy minimal set).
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

  // Scriptlets to execute for this hostname (procedural cosmetic filters).
  struct ScriptletInfo {
    std::string name;
    std::vector<std::string> args;
    std::string domain;
  };
  std::vector<ScriptletInfo> GetScriptletsForHostname(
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

  mutable DynamicNetFiltering net_filter_;
  mutable CosmeticFiltering cosmetic_filter_;
  mutable HtmlFiltering html_filter_;
  mutable ShieldStats stats_;
  
  // Track which built-in lists have been loaded
  mutable bool builtin_lists_loaded_ = false;
};

}  // namespace ublock
}  // namespace kestrel
