#include "filter_list.h"

#include <algorithm>
#include <cctype>

namespace kestrel {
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

// Splits a filter line into pattern and options at the first unescaped '$'.
void SplitPatternOptions(std::string_view line,
                         std::string_view& pattern,
                         std::string_view& options) {
  size_t dollar = line.find('$');
  if (dollar == std::string_view::npos) {
    pattern = line;
    options = {};
    return;
  }
  pattern = line.substr(0, dollar);
  options = line.substr(dollar + 1);
}

bool ParseOptionFlag(std::string_view opt, NetworkOptions& out) {
  if (opt == "script") { out.script = true; return true; }
  if (opt == "image") { out.image = true; return true; }
  if (opt == "stylesheet") { out.stylesheet = true; return true; }
  if (opt == "font") { out.font = true; return true; }
  if (opt == "xhr") { out.xhr = true; return true; }
  if (opt == "third-party") { out.third_party = true; return true; }
  return false;
}

void ParseDomainOption(std::string_view opt, NetworkOptions& out) {
  // $domain=foo|bar  -> allow list
  // $domain=~foo|~bar -> deny list
  const size_t eq = opt.find('=');
  if (eq == std::string_view::npos) return;
  std::string_view values = opt.substr(eq + 1);
  bool deny = false;
  size_t pos = 0;
  while (pos <= values.size()) {
    size_t pipe = values.find('|', pos);
    std::string_view token = (pipe == std::string_view::npos)
                                 ? values.substr(pos)
                                 : values.substr(pos, pipe - pos);
    if (!token.empty()) {
      if (token.starts_with('~')) {
        deny = true;
        out.domain_deny.emplace_back(ToLowerAscii(token.substr(1)));
      } else {
        if (deny) {
          out.domain_deny.emplace_back(ToLowerAscii(token));
        } else {
          out.domain_allow.emplace_back(ToLowerAscii(token));
        }
      }
    }
    if (pipe == std::string_view::npos) break;
    pos = pipe + 1;
  }
}

bool MatchesHostPattern(std::string_view host, std::string_view pattern) {
  // pattern is like "example.com" or "example.com/path"
  // host matches if equal or subdomain (ends with ".pattern")
  if (host == pattern) return true;
  if (host.size() > pattern.size() &&
      host[host.size() - pattern.size() - 1] == '.' &&
      host.substr(host.size() - pattern.size()) == pattern) {
    return true;
  }
  return false;
}

}  // namespace

std::vector<FilterRule> ParseFilterList(std::string_view list_text) {
  std::vector<FilterRule> rules;
  size_t pos = 0;
  while (pos <= list_text.size()) {
    size_t nl = list_text.find('\n', pos);
    std::string_view line = (nl == std::string_view::npos)
                                ? list_text.substr(pos)
                                : list_text.substr(pos, nl - pos);
    if (nl == std::string_view::npos) {
      pos = list_text.size() + 1;
    } else {
      pos = nl + 1;
    }

    line = Trim(line);
    if (line.empty()) continue;
    if (line.starts_with('!') || line.starts_with('[')) continue;

    // Cosmetic filter: '##selector', '*##selector', 'domain.com##selector',
    // '###id', '*###id', 'domain.com###id'
    const size_t hash_pos = line.find("##");
    if (hash_pos != std::string_view::npos) {
      FilterRule rule;
      rule.type = FilterType::kCosmetic;

      // Everything before '##' is the domain scope (may be empty or '*')
      std::string_view before_hash = line.substr(0, hash_pos);
      std::string_view after_hash = line.substr(hash_pos + 2);

      // Handle ###id shorthand: '###id' -> '##[id="id"]'
      if (after_hash.starts_with('#')) {
        after_hash.remove_prefix(1);
        std::string id_val = std::string(Trim(after_hash));
        if (!id_val.empty()) {
          rule.selector = "[id=\"" + id_val + "\"]";
        }
      } else {
        rule.selector = std::string(Trim(after_hash));
      }

      // Domain scope
      std::string_view domain_part = Trim(before_hash);
      if (!domain_part.empty() && domain_part != "*") {
        rule.cosmetic_domain = ToLowerAscii(std::string(domain_part));
      }

      if (!rule.selector.empty()) {
        rules.push_back(std::move(rule));
      }
      continue;
    }

    // Network filter
    std::string_view pattern, options;
    SplitPatternOptions(line, pattern, options);
    pattern = Trim(pattern);
    if (pattern.empty()) continue;

    FilterRule rule;
    rule.type = FilterType::kNetwork;

    // Parse options
    if (!options.empty()) {
      size_t opt_pos = 0;
      while (opt_pos <= options.size()) {
        size_t comma = options.find(',', opt_pos);
        std::string_view opt = (comma == std::string_view::npos)
                                   ? options.substr(opt_pos)
                                   : options.substr(opt_pos, comma - opt_pos);
        opt = Trim(opt);
        if (!opt.empty()) {
          if (opt.starts_with("domain")) {
            ParseDomainOption(opt, rule.options);
          } else {
            ParseOptionFlag(opt, rule.options);
          }
        }
        if (comma == std::string_view::npos) break;
        opt_pos = comma + 1;
      }
    }

    // Parse pattern anchors
    std::string_view p = pattern;
    if (p.starts_with("||")) {
      // ||host^ or ||host/path^  -> host match, optional path prefix
      p.remove_prefix(2);
      const size_t caret = p.find('^');
      std::string_view host_path = (caret == std::string_view::npos) ? p : p.substr(0, caret);
      const size_t slash = host_path.find('/');
      if (slash != std::string_view::npos) {
        rule.pattern = std::string(host_path.substr(0, slash));
        rule.pattern += host_path.substr(slash);  // keep "/path" part
      } else {
        rule.pattern = std::string(host_path);
      }
      rule.left_anchored = true;
    } else if (p.starts_with("|")) {
      // |http://...  -> anchor to start of URL
      p.remove_prefix(1);
      rule.pattern = std::string(p);
      rule.left_anchored = true;
    } else if (p.ends_with("|")) {
      p.remove_suffix(1);
      rule.pattern = std::string(p);
      rule.right_anchored = true;
    } else {
      rule.pattern = std::string(p);
    }

    rules.push_back(std::move(rule));
  }
  return rules;
}

}  // namespace kestrel
