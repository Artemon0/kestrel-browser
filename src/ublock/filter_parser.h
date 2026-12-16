#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace kestrel {
namespace ublock {

enum class FilterType {
  kNetwork,
  kCosmetic,
  kHtml,
  kScriptlet,      // ##+js(...) procedural cosmetic filters
  kRedirect,       // $redirect= network redirect
  kReplace,        // $replace= response body replacement
  kRemoveParam,    // $removeparam= URL parameter removal
  kJsonPrune,      // $jsonprune= JSON response pruning
};

enum class FilterOption {
  kNone,
  kScript,
  kImage,
  kStylesheet,
  kFont,
  kXhr,
  kThirdParty,
  kDocument,
  kFrame,
  kSubdocument,
  kPing,
  kXmlHttpRequest,
  kWebsocket,
  kMedia,
  kFontResource,
  kOther,
  kPopup,
  kGenerichide,
  kGenericblock,
  kMatchCase,
  kImportant,
  kBadFilter,
  kAll,
  kFirstParty,
  kThirdParty,
  kCsp,
  kCspReport,
  kCookie,
  kDnl,
  kHsts,
  kRedirect,
  kReplace,
  kRemoveParam,
  kJsonPrune,
};

struct FilterRule {
  FilterType type = FilterType::kNetwork;

  // Network fields
  std::string pattern;          // match pattern
  bool left_anchored = false;   // pattern starts with '|'
  bool right_anchored = false;  // pattern ends with '|'
  bool is_regex = false;        // pattern is /regex/
  FilterOption option = FilterOption::kNone;

  // Domain scope ($domain=...)
  std::vector<std::string> domain_allow;
  std::vector<std::string> domain_deny;

  // Cosmetic/HTML fields
  std::string selector;         // CSS selector
  std::string cosmetic_domain;  // domain scope (empty = all domains)

  // Scriptlet filter fields (##+js(name, args...))
  std::string scriptlet_name;
  std::vector<std::string> scriptlet_args;

  // Redirect filter fields ($redirect=resource)
  std::string redirect_resource;

  // Replace filter fields ($replace=pattern/replacement/)
  std::string replace_pattern;
  std::string replace_replacement;

  // RemoveParam filter fields ($removeparam=param1|param2)
  std::vector<std::string> removeparam_params;

  // JSON Prune filter fields ($jsonprune=path1 path2 ...)
  std::vector<std::string> jsonprune_paths;

  // CSP filter fields ($csp=...)
  std::string csp_value;

  // Cookie filter fields ($cookie=...)
  std::string cookie_value;

  // General options
  bool is_exception = false;    // @@ exception filter
  bool is_important = false;    // $important option
  bool match_case = false;      // $match-case option
  bool first_party = false;     // $1p / $first-party
  bool third_party = false;     // $3p / $third-party
};

// Parses Adblock Plus / uBlock Origin filter list text into rules.
std::vector<FilterRule> ParseFilterList(std::string_view list_text);

}  // namespace ublock
}  // namespace kestrel
