#include "html_sanitizer_filter.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace kestrel {
namespace {

constexpr const char* kInjectedStyle =
    "<style data-kestrel-layout=\"true\">"
    "section,article,footer,main>div{content-visibility:auto;contain-intrinsic-size:auto 500px;}"
    "#onetrust-banner-sdk,.qc-cmp2-container,#CybotCookiebotDialog,.fc-consent-root{display:none!important;}"
    "</style>";

size_t FindCaseInsensitive(std::string_view haystack, std::string_view needle, size_t start = 0) {
  if (needle.empty() || start >= haystack.size()) return std::string_view::npos;
  auto it = std::search(
      haystack.begin() + static_cast<std::ptrdiff_t>(start), haystack.end(),
      needle.begin(), needle.end(),
      [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) ==
               std::tolower(static_cast<unsigned char>(b));
      });
  if (it == haystack.end()) return std::string_view::npos;
  return static_cast<size_t>(it - haystack.begin());
}

struct CosmeticSelector {
  enum class Kind { kClass, kId, kAttr, kAttrPrefix, kAttrContains };
  Kind kind = Kind::kClass;
  std::string value;
};

bool SelectorMatchesAttrs(std::string_view attrs, const CosmeticSelector& sel) {
  switch (sel.kind) {
    case CosmeticSelector::Kind::kClass: {
      // class="...value..."
      static const char kClass[] = "class";
      size_t pos = 0;
      while ((pos = FindCaseInsensitive(attrs, kClass, pos)) != std::string_view::npos) {
        if (pos > 0 && !std::isspace(static_cast<unsigned char>(attrs[pos - 1]))) {
          pos += sizeof(kClass) - 1;
          continue;
        }
        size_t after = pos + sizeof(kClass) - 1;
        while (after < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after])))
          ++after;
        if (after >= attrs.size() || attrs[after] != '=') {
          pos = after;
          continue;
        }
        ++after;
        while (after < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after])))
          ++after;
        if (after >= attrs.size()) return false;
        char quote = '\0';
        if (attrs[after] == '"' || attrs[after] == '\'') quote = attrs[after++];
        size_t val_end;
        if (quote) {
          val_end = attrs.find(quote, after);
          if (val_end == std::string_view::npos) return false;
        } else {
          val_end = attrs.find_first_of(" \t\n\r\f>", after);
          if (val_end == std::string_view::npos) val_end = attrs.size();
        }
        std::string_view class_val = attrs.substr(after, val_end - after);
        if (class_val.find(sel.value) != std::string_view::npos) return true;
        pos = val_end;
      }
      return false;
    }
    case CosmeticSelector::Kind::kId: {
      static const char kId[] = "id";
      size_t pos = 0;
      while ((pos = FindCaseInsensitive(attrs, kId, pos)) != std::string_view::npos) {
        if (pos > 0 && !std::isspace(static_cast<unsigned char>(attrs[pos - 1]))) {
          pos += sizeof(kId) - 1;
          continue;
        }
        size_t after = pos + sizeof(kId) - 1;
        while (after < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after])))
          ++after;
        if (after >= attrs.size() || attrs[after] != '=') {
          pos = after;
          continue;
        }
        ++after;
        while (after < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after])))
          ++after;
        if (after >= attrs.size()) return false;
        char quote = '\0';
        if (attrs[after] == '"' || attrs[after] == '\'') quote = attrs[after++];
        size_t val_end;
        if (quote) {
          val_end = attrs.find(quote, after);
          if (val_end == std::string_view::npos) return false;
        } else {
          val_end = attrs.find_first_of(" \t\n\r\f>", after);
          if (val_end == std::string_view::npos) val_end = attrs.size();
        }
        std::string_view id_val = attrs.substr(after, val_end - after);
        if (id_val == sel.value) return true;
        pos = val_end;
      }
      return false;
    }
    case CosmeticSelector::Kind::kAttr: {
      // [data-ads] -> attribute must be present
      if (FindCaseInsensitive(attrs, sel.value) != std::string_view::npos) return true;
      return false;
    }
    case CosmeticSelector::Kind::kAttrPrefix: {
      // [id^="yandex_rtb_"]
      size_t eq = attrs.find('=');
      if (eq == std::string_view::npos) return false;
      std::string_view attr_name = attrs.substr(0, eq);
      // Trim attr name
      size_t astart = 0;
      while (astart < attr_name.size() && std::isspace(static_cast<unsigned char>(attr_name[astart])))
        ++astart;
      size_t aend = attr_name.size();
      while (aend > astart && std::isspace(static_cast<unsigned char>(attr_name[aend - 1])))
        --aend;
      attr_name = attr_name.substr(astart, aend - astart);
      if (!FindCaseInsensitive(attr_name, sel.value.substr(0, sel.value.find('=')))) return false;
      // Check value starts with prefix
      size_t after_eq = eq + 1;
      while (after_eq < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after_eq])))
        ++after_eq;
      if (after_eq >= attrs.size()) return false;
      char quote = '\0';
      if (attrs[after_eq] == '"' || attrs[after_eq] == '\'') quote = attrs[after_eq++];
      size_t val_start = after_eq;
      size_t val_end;
      if (quote) {
        val_end = attrs.find(quote, val_start);
        if (val_end == std::string_view::npos) return false;
      } else {
        val_end = attrs.find_first_of(" \t\n\r\f>", val_start);
        if (val_end == std::string_view::npos) val_end = attrs.size();
      }
      std::string_view val = attrs.substr(val_start, val_end - val_start);
      std::string prefix = sel.value.substr(sel.value.find('"') + 1);
      prefix = prefix.substr(0, prefix.find('"'));
      if (val.compare(0, prefix.size(), prefix) == 0) return true;
      return false;
    }
    case CosmeticSelector::Kind::kAttrContains: {
      // [class*="yandex_rtb"]
      if (FindCaseInsensitive(attrs, sel.value) != std::string_view::npos) return true;
      return false;
    }
  }
  return false;
}

CosmeticSelector ParseCosmeticSelector(std::string_view sel) {
  CosmeticSelector cs;
  if (sel.starts_with('.')) {
    cs.kind = CosmeticSelector::Kind::kClass;
    cs.value = std::string(sel.substr(1));
  } else if (sel.starts_with('#')) {
    cs.kind = CosmeticSelector::Kind::kId;
    cs.value = std::string(sel.substr(1));
  } else if (sel.starts_with('[') && sel.ends_with(']')) {
    std::string_view inner = sel.substr(1, sel.size() - 2);
    if (inner.ends_with('*')) {
      cs.kind = CosmeticSelector::Kind::kAttrContains;
      cs.value = std::string(inner.substr(0, inner.size() - 1));
    } else if (inner.find('^=') != std::string_view::npos) {
      cs.kind = CosmeticSelector::Kind::kAttrPrefix;
      cs.value = std::string(inner);
    } else {
      cs.kind = CosmeticSelector::Kind::kAttr;
      cs.value = std::string(inner);
    }
  }
  return cs;
}

bool TagMatchesCosmeticSelectors(std::string_view tag_name,
                                 std::string_view attrs,
                                 const std::vector<CosmeticSelector>& selectors) {
  for (const auto& sel : selectors) {
    if (SelectorMatchesAttrs(attrs, sel)) return true;
  }
  return false;
}

std::string ExtractAttr(std::string_view attrs, std::string_view attr_name) {
  size_t pos = 0;
  while (pos < attrs.size()) {
    size_t found = FindCaseInsensitive(attrs, attr_name, pos);
    if (found == std::string_view::npos) return {};
    if (found > 0 && !std::isspace(static_cast<unsigned char>(attrs[found - 1]))) {
      pos = found + attr_name.size();
      continue;
    }
    size_t after = found + attr_name.size();
    while (after < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after]))) ++after;
    if (after >= attrs.size() || attrs[after] != '=') {
      pos = after;
      continue;
    }
    ++after;
    while (after < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[after]))) ++after;
    if (after >= attrs.size()) return {};
    if (attrs[after] == '"' || attrs[after] == '\'') {
      char quote = attrs[after++];
      size_t end = attrs.find(quote, after);
      if (end == std::string_view::npos) return {};
      return std::string(attrs.substr(after, end - after));
    }
    size_t end = after;
    while (end < attrs.size() && !std::isspace(static_cast<unsigned char>(attrs[end])) &&
           attrs[end] != '>') {
      ++end;
    }
    return std::string(attrs.substr(after, end - after));
  }
  return {};
}

std::string ResolveUrl(std::string_view ref, std::string_view base) {
  if (ref.empty()) return {};
  if (ref.find("://") != std::string_view::npos || ref.starts_with("data:") ||
      ref.starts_with("blob:")) {
    return std::string(ref);
  }
  const size_t scheme_pos = base.find("://");
  if (scheme_pos == std::string_view::npos) return std::string(ref);
  if (ref.starts_with("//")) {
    return std::string(base.substr(0, scheme_pos + 1)) + std::string(ref);
  }
  const size_t host_start = scheme_pos + 3;
  const size_t path_start = base.find('/', host_start);
  std::string_view origin = (path_start == std::string_view::npos)
                                ? base
                                : base.substr(0, path_start);
  if (ref.starts_with("/")) {
    return std::string(origin) + std::string(ref);
  }
  const size_t last_slash = base.rfind('/');
  if (last_slash != std::string_view::npos && last_slash >= host_start) {
    return std::string(base.substr(0, last_slash + 1)) + std::string(ref);
  }
  return std::string(origin) + "/" + std::string(ref);
}

bool IsTinyDimension(std::string_view val) {
  return val == "0" || val == "1" || val == "0px" || val == "1px";
}

}  // namespace

HtmlSanitizerFilter::HtmlSanitizerFilter(std::string page_url, ShieldStats* stats)
    : page_url_(std::move(page_url)), stats_(stats) {}

bool HtmlSanitizerFilter::InitFilter() {
  return true;
}

CefResponseFilter::FilterStatus HtmlSanitizerFilter::Filter(
    void* data_in,
    size_t data_in_size,
    size_t& data_in_read,
    void* data_out,
    size_t data_out_size,
    size_t& data_out_written) {
  data_in_read = 0;
  data_out_written = 0;

  if (data_in_size > 0 && data_in != nullptr) {
    // Guard against unbounded buffering on huge non-standard streams (cap at 8 MB)
    if (buffer_.size() + data_in_size <= 8 * 1024 * 1024) {
      buffer_.append(static_cast<const char*>(data_in), data_in_size);
      data_in_read = data_in_size;
      return RESPONSE_FILTER_NEED_MORE_DATA;
    }
  }

  if (!finalized_) {
    sanitized_ = SanitizeHtml(buffer_, page_url_, stats_);
    buffer_.clear();
    buffer_.shrink_to_fit();
    finalized_ = true;
  }

  const size_t remaining = sanitized_.size() - out_offset_;
  if (remaining > 0 && data_out_size > 0 && data_out != nullptr) {
    const size_t to_copy = std::min(remaining, data_out_size);
    std::memcpy(data_out, sanitized_.data() + out_offset_, to_copy);
    out_offset_ += to_copy;
    data_out_written = to_copy;
  }

  if (out_offset_ < sanitized_.size()) {
    return RESPONSE_FILTER_NEED_MORE_DATA;
  }
  return RESPONSE_FILTER_DONE;
}

std::string HtmlSanitizerFilter::SanitizeHtml(const std::string& raw_html,
                                              const std::string& page_url,
                                              ShieldStats* stats) {
  auto& adblock = AdBlockEngine::Instance();
  adblock.EnsureDefaultFiltersLoaded();

  std::string out;
  out.reserve(raw_html.size() + 256);

  uint64_t local_blocked = 0;
  bool style_injected = false;
  bool cosmetic_injected = false;
  std::string cosmetic_css = adblock.GetCosmeticCss(page_url);
  size_t pos = 0;
  const std::string_view view(raw_html);

  // Inject cosmetic CSS right at the very start of the document so it
  // applies before the page renders (uBlock Origin injects at document_start).
  if (!cosmetic_css.empty()) {
    out.append(cosmetic_css);
    cosmetic_injected = true;
  }

  // Parse cosmetic selectors into matchers so we can remove matching
  // elements from the DOM during sanitization (uBlock Origin html-filtering).
  std::vector<CosmeticSelector> cosmetic_selectors;
  {
    size_t cpos = 0;
    while (cpos < cosmetic_css.size()) {
      size_t obrace = cosmetic_css.find('{', cpos);
      if (obrace == std::string_view::npos) break;
      std::string_view sel = cosmetic_css.substr(cpos, obrace - cpos);
      // Trim trailing whitespace/comma
      while (!sel.empty() && std::isspace(static_cast<unsigned char>(sel.back())))
        sel.remove_suffix(1);
      if (!sel.empty()) {
        CosmeticSelector cs = ParseCosmeticSelector(sel);
        if (cs.kind != CosmeticSelector::Kind::kClass ||
            !cs.value.empty()) {
          cosmetic_selectors.push_back(std::move(cs));
        }
      }
      size_t cbrace = cosmetic_css.find('}', obrace);
      if (cbrace == std::string_view::npos) break;
      cpos = cbrace + 1;
    }
  }

  while (pos < view.size()) {
    const size_t lt = view.find('<', pos);
    if (lt == std::string_view::npos) {
      out.append(view.substr(pos));
      break;
    }
    out.append(view.substr(pos, lt - pos));

    // General element removal for cosmetic selectors (uBlock Origin style
    // html-filtering): remove any element whose attributes match a cosmetic
    // selector, e.g. <ins class="adsbygoogle">, <div id="yandex_rtb_...">.
    bool removed_by_cosmetic = false;
    if (!cosmetic_selectors.empty() && lt + 1 < view.size() &&
        view[lt + 1] != '/' && view[lt + 1] != '!' && view[lt + 1] != '?') {
      const size_t gt = view.find('>', lt);
      if (gt != std::string_view::npos) {
        std::string_view tag_content = view.substr(lt + 1, gt - (lt + 1));
        // Extract tag name
        size_t tname_end = tag_content.find_first_of(" \t\n\r\f/>");
        std::string_view tag_name = (tname_end == std::string_view::npos)
                                        ? tag_content
                                        : tag_content.substr(0, tname_end);
        std::string_view attrs = (tname_end == std::string_view::npos)
                                     ? std::string_view{}
                                     : tag_content.substr(tname_end);
        // Skip self-closing tags
        bool self_closing = false;
        if (!attrs.empty() && attrs.back() == '/') self_closing = true;
        if (TagMatchesCosmeticSelectors(tag_name, attrs, cosmetic_selectors)) {
          ++local_blocked;
          if (self_closing) {
            pos = gt + 1;
          } else {
            // Find closing tag
            std::string close_tag = "</";
            close_tag.append(tag_name);
            close_tag.push_back('>');
            const size_t close = FindCaseInsensitive(view, close_tag, gt + 1);
            if (close != std::string_view::npos) {
              pos = close + close_tag.size();
            } else {
              pos = gt + 1;
            }
          }
          removed_by_cosmetic = true;
        }
      }
    }
    if (removed_by_cosmetic) continue;

    // Handle <script ...>...</script>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(8, view.size() - lt)), "<script") == 0 &&
        (lt + 7 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 7])) ||
         view[lt + 7] == '>')) {
      const size_t open_end = view.find('>', lt);
      const size_t close_tag = FindCaseInsensitive(view, "</script>", lt);
      if (open_end != std::string_view::npos && close_tag != std::string_view::npos) {
        const std::string_view attrs = view.substr(lt + 7, open_end - (lt + 7));
        const std::string_view body = view.substr(open_end + 1, close_tag - (open_end + 1));
        const std::string src = ExtractAttr(attrs, "src");
        bool drop = false;
        if (!src.empty()) {
          const std::string abs = ResolveUrl(src, page_url);
          if (adblock.IsUrlBlocked(abs, "script").blocked) drop = true;
        } else if (adblock.IsInlineTrackerScript(body)) {
          drop = true;
        }

        if (drop) {
          ++local_blocked;
          pos = close_tag + 9;
          continue;
        }
        out.append(view.substr(lt, (close_tag + 9) - lt));
        pos = close_tag + 9;
        continue;
      }
    }

    // Handle <iframe ...>...</iframe>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(8, view.size() - lt)), "<iframe") == 0 &&
        (lt + 7 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 7])) ||
         view[lt + 7] == '>')) {
      const size_t open_end = view.find('>', lt);
      const size_t close_tag = FindCaseInsensitive(view, "</iframe>", lt);
      if (open_end != std::string_view::npos && close_tag != std::string_view::npos) {
        const std::string_view attrs = view.substr(lt + 7, open_end - (lt + 7));
        const std::string src = ExtractAttr(attrs, "src");
        if (!src.empty() && adblock.IsUrlBlocked(ResolveUrl(src, page_url)).blocked) {
          ++local_blocked;
          pos = close_tag + 9;
          continue;
        }
      }
    }

    // Handle <img ...>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(5, view.size() - lt)), "<img") == 0 &&
        (lt + 4 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 4])) ||
         view[lt + 4] == '>')) {
      const size_t end = view.find('>', lt);
      if (end != std::string_view::npos) {
        const std::string_view attrs = view.substr(lt + 4, end - (lt + 4));
        const std::string src = ExtractAttr(attrs, "src");
        const bool is_tiny =
            IsTinyDimension(ExtractAttr(attrs, "width")) &&
            IsTinyDimension(ExtractAttr(attrs, "height"));
        if (!src.empty() &&
            (is_tiny || adblock.IsUrlBlocked(ResolveUrl(src, page_url), "image").blocked)) {
          ++local_blocked;
          pos = end + 1;
          continue;
        }
        out.append("<img");
        out.append(attrs);
        if (FindCaseInsensitive(attrs, "loading") == std::string_view::npos) {
          out.append(" loading=\"lazy\"");
        }
        if (FindCaseInsensitive(attrs, "decoding") == std::string_view::npos) {
          out.append(" decoding=\"async\"");
        }
        out.push_back('>');
        pos = end + 1;
        continue;
      }
    }

    // Handle <object ...>...</object>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(8, view.size() - lt)), "<object") == 0 &&
        (lt + 7 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 7])) ||
         view[lt + 7] == '>')) {
      const size_t open_end = view.find('>', lt);
      const size_t close_tag = FindCaseInsensitive(view, "</object>", lt);
      if (open_end != std::string_view::npos && close_tag != std::string_view::npos) {
        const std::string_view attrs = view.substr(lt + 7, open_end - (lt + 7));
        const std::string data = ExtractAttr(attrs, "data");
        const bool blocked = !data.empty() &&
            adblock.IsUrlBlocked(ResolveUrl(data, page_url), "image").blocked;
        if (blocked) {
          ++local_blocked;
          pos = close_tag + 9;
          continue;
        }
        out.append(view.substr(lt, (close_tag + 9) - lt));
        pos = close_tag + 9;
        continue;
      }
    }

    // Handle <embed ...>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(6, view.size() - lt)), "<embed") == 0 &&
        (lt + 6 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 6])))) {
      const size_t end = view.find('>', lt);
      if (end != std::string_view::npos) {
        const std::string_view attrs = view.substr(lt + 6, end - (lt + 6));
        const std::string src = ExtractAttr(attrs, "src");
        if (!src.empty() &&
            adblock.IsUrlBlocked(ResolveUrl(src, page_url), "image").blocked) {
          ++local_blocked;
          pos = end + 1;
          continue;
        }
      }
    }

    // Handle <noscript>...</noscript>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(9, view.size() - lt)), "<noscript") == 0 &&
        (lt + 9 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 9])) ||
         view[lt + 9] == '>')) {
      const size_t open_end = view.find('>', lt);
      const size_t close_tag = FindCaseInsensitive(view, "</noscript>", lt);
      if (open_end != std::string_view::npos && close_tag != std::string_view::npos) {
        const std::string_view inner = view.substr(open_end + 1, close_tag - (open_end + 1));
        bool drop_noscript = false;
        // Check for blocked img inside noscript
        size_t ip = 0;
        while ((ip = inner.find('<', ip)) != std::string_view::npos) {
          std::string_view tag = inner.substr(ip, std::min<size_t>(5, inner.size() - ip));
          if (FindCaseInsensitive(tag, "<img") == 0) {
            const size_t tgt = inner.find('>', ip);
            if (tgt != std::string_view::npos) {
              const std::string_view iattrs = inner.substr(ip + 4, tgt - (ip + 4));
              const std::string isrc = ExtractAttr(iattrs, "src");
              if (!isrc.empty() &&
                  adblock.IsUrlBlocked(ResolveUrl(isrc, page_url), "image").blocked) {
                drop_noscript = true;
                break;
              }
            }
          }
          ++ip;
        }
        if (drop_noscript) {
          ++local_blocked;
          pos = close_tag + 11;
          continue;
        }
      }
    }

    // Handle <link ... rel="prefetch|prerender" ...>
    if (FindCaseInsensitive(view.substr(lt, std::min<size_t>(6, view.size() - lt)), "<link") == 0 &&
        (lt + 5 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 5])))) {
      const size_t end = view.find('>', lt);
      if (end != std::string_view::npos) {
        const std::string_view attrs = view.substr(lt + 5, end - (lt + 5));
        const std::string rel = ExtractAttr(attrs, "rel");
        if (FindCaseInsensitive(rel, "prefetch") != std::string_view::npos ||
            FindCaseInsensitive(rel, "prerender") != std::string_view::npos) {
          pos = end + 1;
          continue;
        }
      }
    }

    // Inject optimization style right after <head...>
    if (!style_injected &&
        FindCaseInsensitive(view.substr(lt, std::min<size_t>(6, view.size() - lt)), "<head") == 0 &&
        (lt + 5 >= view.size() || std::isspace(static_cast<unsigned char>(view[lt + 5])) ||
         view[lt + 5] == '>')) {
      const size_t end = view.find('>', lt);
      if (end != std::string_view::npos) {
        out.append(view.substr(lt, end - lt + 1));
        out.append(kInjectedStyle);
        if (!cosmetic_css.empty() && !cosmetic_injected) {
          out.append(cosmetic_css);
          cosmetic_injected = true;
        }
        style_injected = true;
        pos = end + 1;
        continue;
      }
    }

    out.push_back('<');
    pos = lt + 1;
  }

  if (stats != nullptr) {
    stats->blocked_count.fetch_add(local_blocked, std::memory_order_relaxed);
    if (raw_html.size() > out.size()) {
      stats->bytes_saved.fetch_add(raw_html.size() - out.size(), std::memory_order_relaxed);
    }
  }

  return out;
}

}  // namespace kestrel
