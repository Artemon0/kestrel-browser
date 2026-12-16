#include "filter_parser.h"

#include <algorithm>
#include <cctype>

namespace kestrel {
namespace ublock {
namespace {

std::string Trim(std::string_view s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return std::string(s.substr(a, b - a));
}

std::string ToLowerAscii(std::string_view input) {
  std::string out(input);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

// uBlock Origin filter options mapping
FilterOption ParseOption(std::string_view opt) {
  if (opt == "script") return FilterOption::kScript;
  if (opt == "image") return FilterOption::kImage;
  if (opt == "stylesheet") return FilterOption::kStylesheet;
  if (opt == "font") return FilterOption::kFont;
  if (opt == "xhr") return FilterOption::kXhr;
  if (opt == "xmlhttprequest") return FilterOption::kXmlHttpRequest;
  if (opt == "third-party") return FilterOption::kThirdParty;
  if (opt == "document") return FilterOption::kDocument;
  if (opt == "frame") return FilterOption::kFrame;
  if (opt == "subdocument") return FilterOption::kSubdocument;
  if (opt == "ping") return FilterOption::kPing;
  if (opt == "websocket") return FilterOption::kWebsocket;
  if (opt == "media") return FilterOption::kMedia;
  if (opt == "font") return FilterOption::kFontResource;
  if (opt == "other") return FilterOption::kOther;
  if (opt == "popup") return FilterOption::kPopup;
  if (opt == "generichide") return FilterOption::kGenerichide;
  if (opt == "genericblock") return FilterOption::kGenericblock;
  if (opt == "match-case") return FilterOption::kMatchCase;
  if (opt == "important") return FilterOption::kImportant;
  if (opt == "badfilter") return FilterOption::kBadFilter;
  if (opt == "all") return FilterOption::kAll;
  if (opt == "first-party" || opt == "1p") return FilterOption::kFirstParty;
  if (opt == "third-party" || opt == "3p") return FilterOption::kThirdParty;
  if (opt.starts_with("csp=")) return FilterOption::kCsp;
  if (opt.starts_with("csp-report=")) return FilterOption::kCspReport;
  if (opt.starts_with("cookie=")) return FilterOption::kCookie;
  if (opt.starts_with("dnl=")) return FilterOption::kDnl;
  if (opt.starts_with("hsts=")) return FilterOption::kHsts;
  if (opt.starts_with("redirect=")) return FilterOption::kRedirect;
  if (opt.starts_with("replace=")) return FilterOption::kReplace;
  if (opt.starts_with("removeparam=")) return FilterOption::kRemoveParam;
  if (opt.starts_with("jsonprune=")) return FilterOption::kJsonPrune;
  return FilterOption::kNone;
}

void ParseDomainOption(std::string_view opt,
                       std::vector<std::string>& allow,
                       std::vector<std::string>& deny) {
  const size_t eq = opt.find('=');
  if (eq == std::string_view::npos) return;
  std::string_view values = opt.substr(eq + 1);
  bool in_deny = false;
  size_t pos = 0;
  while (pos <= values.size()) {
    size_t pipe = values.find('|', pos);
    std::string_view token =
        (pipe == std::string_view::npos) ? values.substr(pos)
                                         : values.substr(pos, pipe - pos);
    if (!token.empty()) {
      if (token.starts_with('~')) {
        in_deny = true;
        deny.emplace_back(ToLowerAscii(token.substr(1)));
      } else {
        if (in_deny) {
          deny.emplace_back(ToLowerAscii(token));
        } else {
          allow.emplace_back(ToLowerAscii(token));
        }
      }
    }
    if (pipe == std::string_view::npos) break;
    pos = pipe + 1;
  }
}

// Parse scriptlet arguments (comma-separated, respecting quotes and parentheses)
std::vector<std::string> ParseScriptletArgs(std::string_view args) {
  std::vector<std::string> result;
  std::string current;
  bool in_single_quote = false;
  bool in_double_quote = false;
  bool in_regex = false;
  int paren_depth = 0;
  int bracket_depth = 0;

  for (size_t i = 0; i < args.size(); ++i) {
    char c = args[i];
    
    // Handle escape sequences
    if (c == '\\' && i + 1 < args.size()) {
      current += c;
      current += args[i + 1];
      ++i;
      continue;
    }
    
    if (c == '\'' && !in_double_quote && !in_regex) {
      in_single_quote = !in_single_quote;
      current += c;
    } else if (c == '"' && !in_single_quote && !in_regex) {
      in_double_quote = !in_double_quote;
      current += c;
    } else if (c == '/' && !in_single_quote && !in_double_quote && i + 1 < args.size() && args[i + 1] != '/' && args[i + 1] != '*') {
      // Likely start of regex
      in_regex = true;
      current += c;
    } else if (c == '/' && in_regex && !in_single_quote && !in_double_quote) {
      // End of regex
      in_regex = false;
      current += c;
    } else if (c == '(' && !in_single_quote && !in_double_quote && !in_regex) {
      paren_depth++;
      current += c;
    } else if (c == ')' && !in_single_quote && !in_double_quote && !in_regex) {
      paren_depth--;
      current += c;
    } else if (c == '[' && !in_single_quote && !in_double_quote && !in_regex) {
      bracket_depth++;
      current += c;
    } else if (c == ']' && !in_single_quote && !in_double_quote && !in_regex) {
      bracket_depth--;
      current += c;
    } else if (c == ',' && !in_single_quote && !in_double_quote && !in_regex && paren_depth == 0 && bracket_depth == 0) {
      // Split argument
      result.push_back(Trim(current));
      current.clear();
    } else {
      current += c;
    }
  }
  
  if (!current.empty()) {
    result.push_back(Trim(current));
  }
  
  return result;
}

// Parse $replace=pattern/replacement/ options
void ParseReplaceOption(std::string_view opt, FilterRule& rule) {
  // Format: replace=/pattern/replacement/ or replace=pattern/replacement/
  const size_t eq = opt.find('=');
  if (eq == std::string_view::npos) return;
  std::string_view value = opt.substr(eq + 1);
  
  // Find the delimiter (first non-escaped slash after pattern)
  if (value.empty()) return;
  
  char delim = value[0];
  if (delim != '/' && delim != '|' && delim != '@' && delim != '#' && delim != '~') {
    delim = '/'; // Default
    value = '/' + std::string(value); // Add leading delimiter
  }
  
  size_t pos = 1;
  bool escaped = false;
  size_t pattern_end = std::string_view::npos;
  
  while (pos < value.size()) {
    if (value[pos] == '\\' && !escaped) {
      escaped = true;
    } else if (value[pos] == delim && !escaped) {
      pattern_end = pos;
      break;
    } else {
      escaped = false;
    }
    ++pos;
  }
  
  if (pattern_end == std::string_view::npos) return;
  
  rule.replace_pattern = std::string(value.substr(1, pattern_end - 1));
  
  // Find replacement end
  ++pos; // Skip delimiter
  size_t replacement_start = pos;
  escaped = false;
  size_t replacement_end = std::string_view::npos;
  
  while (pos < value.size()) {
    if (value[pos] == '\\' && !escaped) {
      escaped = true;
    } else if (value[pos] == delim && !escaped) {
      replacement_end = pos;
      break;
    } else {
      escaped = false;
    }
    ++pos;
  }
  
  if (replacement_end != std::string_view::npos) {
    rule.replace_replacement = std::string(value.substr(replacement_start, replacement_end - replacement_start));
  }
}

// Parse $removeparam=param1|param2|...
void ParseRemoveParamOption(std::string_view opt, FilterRule& rule) {
  const size_t eq = opt.find('=');
  if (eq == std::string_view::npos) return;
  std::string_view values = opt.substr(eq + 1);
  
  size_t pos = 0;
  while (pos <= values.size()) {
    size_t pipe = values.find('|', pos);
    std::string_view token =
        (pipe == std::string_view::npos) ? values.substr(pos)
                                         : values.substr(pos, pipe - pos);
    if (!token.empty()) {
      rule.removeparam_params.emplace_back(ToLowerAscii(token));
    }
    if (pipe == std::string_view::npos) break;
    pos = pipe + 1;
  }
}

// Parse $jsonprune=path1 path2 ...
void ParseJsonPruneOption(std::string_view opt, FilterRule& rule) {
  const size_t eq = opt.find('=');
  if (eq == std::string_view::npos) return;
  std::string_view values = opt.substr(eq + 1);
  
  size_t pos = 0;
  while (pos <= values.size()) {
    size_t space = values.find(' ', pos);
    std::string_view token =
        (space == std::string_view::npos) ? values.substr(pos)
                                          : values.substr(pos, space - pos);
    if (!token.empty()) {
      rule.jsonprune_paths.emplace_back(std::string(token));
    }
    if (space == std::string_view::npos) break;
    pos = space + 1;
  }
}

}  // namespace

std::vector<FilterRule> ParseFilterList(std::string_view list_text) {
  std::vector<FilterRule> rules;
  size_t pos = 0;
  while (pos <= list_text.size()) {
    size_t nl = list_text.find('\n', pos);
    std::string_view line =
        (nl == std::string_view::npos) ? list_text.substr(pos)
                                       : list_text.substr(pos, nl - pos);
    if (nl == std::string_view::npos) {
      pos = list_text.size() + 1;
    } else {
      pos = nl + 1;
    }

    line = Trim(line);
    if (line.empty()) continue;
    if (line.starts_with('!') || line.starts_with('[')) continue;

    // Exception filter (@@)
    bool is_exception = false;
    if (line.starts_with("@@")) {
      is_exception = true;
      line = line.substr(2);
      line = Trim(line);
    }

    // Cosmetic/procedural filter: ##selector, *##selector, domain.com##selector,
    // ###id, *###id, domain.com###id, ##+js(name, args...)
    const size_t hash_pos = line.find("##");
    if (hash_pos != std::string_view::npos) {
      FilterRule rule;
      rule.is_exception = is_exception;
      
      std::string_view before_hash = line.substr(0, hash_pos);
      std::string_view after_hash = line.substr(hash_pos + 2);

      // ###id shorthand
      if (after_hash.starts_with('#')) {
        after_hash.remove_prefix(1);
        std::string id_val = Trim(after_hash);
        if (!id_val.empty()) {
          rule.selector = "[id=\"" + id_val + "\"]";
        }
        rule.type = FilterType::kCosmetic;
      } else if (after_hash.starts_with("+js(")) {
        // Scriptlet filter: ##+js(name, arg1, arg2...)
        after_hash.remove_prefix(4); // Remove "+js("
        const size_t closing_paren = after_hash.rfind(')');
        if (closing_paren != std::string_view::npos) {
          std::string_view scriptlet_content = after_hash.substr(0, closing_paren);
          auto args = ParseScriptletArgs(scriptlet_content);
          if (!args.empty()) {
            rule.scriptlet_name = args[0];
            if (args.size() > 1) {
              rule.scriptlet_args = std::vector<std::string>(args.begin() + 1, args.end());
            }
            rule.type = FilterType::kScriptlet;
          }
        }
      } else {
        // Regular cosmetic filter
        rule.selector = std::string(Trim(after_hash));
        rule.type = FilterType::kCosmetic;
      }

      std::string_view domain_part = Trim(before_hash);
      if (!domain_part.empty() && domain_part != "*") {
        rule.cosmetic_domain = ToLowerAscii(std::string(domain_part));
      }

      if (!rule.selector.empty() || !rule.scriptlet_name.empty()) {
        rules.push_back(std::move(rule));
      }
      continue;
    }

    // Network filter
    std::string_view pattern, options;
    size_t dollar = line.find('$');
    if (dollar == std::string_view::npos) {
      pattern = line;
      options = {};
    } else {
      pattern = line.substr(0, dollar);
      options = line.substr(dollar + 1);
    }
    pattern = Trim(pattern);
    if (pattern.empty()) continue;

    FilterRule rule;
    rule.is_exception = is_exception;
    rule.type = FilterType::kNetwork;

    // Parse options
    if (!options.empty()) {
      size_t opt_pos = 0;
      while (opt_pos <= options.size()) {
        size_t comma = options.find(',', opt_pos);
        std::string_view opt =
            (comma == std::string_view::npos) ? options.substr(opt_pos)
                                              : options.substr(opt_pos, comma - opt_pos);
        opt = Trim(opt);
        if (!opt.empty()) {
          if (opt.starts_with("domain")) {
            ParseDomainOption(opt, rule.domain_allow, rule.domain_deny);
          } else if (opt.starts_with("redirect=")) {
            const size_t eq = opt.find('=');
            if (eq != std::string_view::npos) {
              rule.redirect_resource = std::string(opt.substr(eq + 1));
              rule.type = FilterType::kRedirect;
            }
          } else if (opt.starts_with("replace=")) {
            ParseReplaceOption(opt, rule);
            rule.type = FilterType::kReplace;
          } else if (opt.starts_with("removeparam=")) {
            ParseRemoveParamOption(opt, rule);
            rule.type = FilterType::kRemoveParam;
          } else if (opt.starts_with("jsonprune=")) {
            ParseJsonPruneOption(opt, rule);
            rule.type = FilterType::kJsonPrune;
          } else if (opt.starts_with("csp=")) {
            const size_t eq = opt.find('=');
            if (eq != std::string_view::npos) {
              rule.csp_value = std::string(opt.substr(eq + 1));
            }
          } else if (opt.starts_with("csp-report=")) {
            const size_t eq = opt.find('=');
            if (eq != std::string_view::npos) {
              rule.csp_value = std::string(opt.substr(eq + 1));
            }
          } else if (opt.starts_with("cookie=")) {
            const size_t eq = opt.find('=');
            if (eq != std::string_view::npos) {
              rule.cookie_value = std::string(opt.substr(eq + 1));
            }
          } else {
            FilterOption parsed_opt = ParseOption(opt);
            if (parsed_opt == FilterOption::kMatchCase) {
              rule.match_case = true;
            } else if (parsed_opt == FilterOption::kImportant) {
              rule.is_important = true;
            } else if (parsed_opt == FilterOption::kFirstParty) {
              rule.first_party = true;
            } else if (parsed_opt == FilterOption::kThirdParty) {
              rule.third_party = true;
            } else {
              rule.option = parsed_opt;
            }
          }
        }
        if (comma == std::string_view::npos) break;
        opt_pos = comma + 1;
      }
    }

    // Parse pattern anchors
    std::string_view p = pattern;
    if (p.starts_with("||")) {
      p.remove_prefix(2);
      const size_t caret = p.find('^');
      std::string_view host_path =
          (caret == std::string_view::npos) ? p : p.substr(0, caret);
      const size_t slash = host_path.find('/');
      if (slash != std::string_view::npos) {
        rule.pattern = std::string(host_path.substr(0, slash));
        rule.pattern += host_path.substr(slash);
      } else {
        rule.pattern = std::string(host_path);
      }
      rule.left_anchored = true;
    } else if (p.starts_with("|")) {
      p.remove_prefix(1);
      rule.pattern = std::string(p);
      rule.left_anchored = true;
    } else if (p.ends_with("|")) {
      p.remove_suffix(1);
      rule.pattern = std::string(p);
      rule.right_anchored = true;
    } else if (p.starts_with('/') && p.size() > 1 && p.ends_with('/')) {
      rule.pattern = std::string(p.substr(1, p.size() - 2));
      rule.is_regex = true;
    } else {
      rule.pattern = std::string(p);
    }

    rules.push_back(std::move(rule));
  }
  return rules;
}

}  // namespace ublock
}  // namespace kestrel