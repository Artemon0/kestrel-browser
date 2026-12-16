#include "html_sanitizer_filter.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "ublock/ublock_engine.h"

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

HtmlSanitizerFilter::HtmlSanitizerFilter(std::string page_url,
                                         ublock::ShieldStats* stats)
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
                                               ublock::ShieldStats* stats) {
  auto& adblock = ublock::UBlockEngine::Instance();
  adblock.LoadDefaultFilters();

  // Extract hostname from page URL for cosmetic filter scoping.
  std::string hostname;
  {
    const size_t scheme_pos = page_url.find("://");
    if (scheme_pos != std::string::npos) {
      std::string_view rest = page_url.substr(scheme_pos + 3);
      const size_t slash_pos = rest.find('/');
      std::string_view authority = (slash_pos == std::string::npos)
                                       ? rest
                                       : rest.substr(0, slash_pos);
      if (const size_t at_pos = authority.rfind('@');
          at_pos != std::string_view::npos) {
        authority.remove_prefix(at_pos + 1);
      }
      if (const size_t colon_pos = authority.rfind(':');
          colon_pos != std::string_view::npos) {
        authority = authority.substr(0, colon_pos);
      }
      hostname.assign(authority);
      std::transform(hostname.begin(), hostname.end(), hostname.begin(),
                     [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    }
  }

  std::string out;
  out.reserve(raw_html.size() + 256);

  uint64_t local_blocked = 0;
  bool cosmetic_injected = false;
  std::string cosmetic_css = adblock.GetCosmeticCss(hostname);
  size_t pos = 0;
  const std::string_view view(raw_html);

  // Inject cosmetic CSS right at the very start of the document so it
  // applies before the page renders (uBlock Origin injects at document_start).
  if (!cosmetic_css.empty()) {
    out.append(cosmetic_css);
    cosmetic_injected = true;
  }

  // Get DOM removal selectors for this hostname (uBlock Origin html-filtering).
  std::vector<std::string> dom_selectors =
      adblock.GetDomRemovalSelectors(hostname);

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
    if (!dom_selectors.empty() && lt + 1 < view.size() &&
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
        // Check against DOM removal selectors
        bool matched = false;
        for (const auto& sel : dom_selectors) {
          // Simple selector matching: .class, #id, [attr], [attr^=val], [attr*=val]
          bool sel_match = false;
          if (sel.starts_with('.')) {
            // class match
            std::string_view class_val = sel.substr(1);
            if (FindCaseInsensitive(attrs, "class") != std::string_view::npos) {
              // Check if class attribute contains the value
              size_t cpos = FindCaseInsensitive(attrs, "class");
              if (cpos != std::string_view::npos) {
                size_t after = cpos + 5;
                while (after < attrs.size() &&
                       std::isspace(static_cast<unsigned char>(attrs[after])))
                  ++after;
                if (after < attrs.size() && attrs[after] == '=') {
                  ++after;
                  while (after < attrs.size() &&
                         std::isspace(static_cast<unsigned char>(attrs[after])))
                    ++after;
                  if (after < attrs.size() &&
                      (attrs[after] == '"' || attrs[after] == '\'')) {
                    char quote = attrs[after++];
                    size_t end = attrs.find(quote, after);
                    if (end != std::string_view::npos) {
                      std::string_view class_content =
                          attrs.substr(after, end - after);
                      if (class_content.find(class_val) !=
                          std::string_view::npos) {
                        sel_match = true;
                      }
                    }
                  }
                }
              }
            }
          } else if (sel.starts_with('#')) {
            // id match
            std::string_view id_val = sel.substr(1);
            size_t ipos = FindCaseInsensitive(attrs, "id");
            if (ipos != std::string_view::npos) {
              size_t after = ipos + 2;
              while (after < attrs.size() &&
                     std::isspace(static_cast<unsigned char>(attrs[after])))
                ++after;
              if (after < attrs.size() && attrs[after] == '=') {
                ++after;
                while (after < attrs.size() &&
                       std::isspace(static_cast<unsigned char>(attrs[after])))
                  ++after;
                if (after < attrs.size() &&
                    (attrs[after] == '"' || attrs[after] == '\'')) {
                  char quote = attrs[after++];
                  size_t end = attrs.find(quote, after);
                  if (end != std::string_view::npos) {
                    std::string_view id_content =
                        attrs.substr(after, end - after);
                    if (id_content == id_val) sel_match = true;
                  }
                }
              }
            }
          } else if (sel.starts_with('[') && sel.ends_with(']')) {
            // attribute match
            std::string_view inner = sel.substr(1, sel.size() - 2);
            if (inner.ends_with('*')) {
              // [attr*=val] contains
              std::string_view attr_name = inner.substr(0, inner.size() - 1);
              size_t eq = attr_name.find('=');
              if (eq != std::string_view::npos) {
                attr_name = attr_name.substr(0, eq);
                std::string_view val = inner.substr(eq + 1, inner.size() - eq - 2);
                // trim quotes
                if (!val.empty() && (val.front() == '"' || val.front() == '\''))
                  val.remove_prefix(1);
                if (!val.empty() && (val.back() == '"' || val.back() == '\''))
                  val.remove_suffix(1);
                if (FindCaseInsensitive(attrs, val) != std::string_view::npos)
                  sel_match = true;
              }
            } else if (inner.find("^=") != std::string_view::npos) {
              // [attr^=val] starts with
              size_t eq = inner.find("^=");
              std::string_view attr_name = inner.substr(0, eq);
              std::string_view val = inner.substr(eq + 2);
              if (!val.empty() && (val.front() == '"' || val.front() == '\''))
                val.remove_prefix(1);
              if (!val.empty() && (val.back() == '"' || val.back() == '\''))
                val.remove_suffix(1);
              // Check if any attribute starts with val
              size_t apos = 0;
              while ((apos = attrs.find('=', apos)) != std::string_view::npos) {
                size_t vstart = apos + 1;
                while (vstart < attrs.size() &&
                       std::isspace(static_cast<unsigned char>(attrs[vstart])))
                  ++vstart;
                if (vstart < attrs.size() &&
                    (attrs[vstart] == '"' || attrs[vstart] == '\'')) {
                  char quote = attrs[vstart++];
                  size_t vend = attrs.find(quote, vstart);
                  if (vend != std::string_view::npos) {
                    std::string_view vcontent =
                        attrs.substr(vstart, vend - vstart);
                    if (vcontent.compare(0, val.size(), val) == 0) {
                      sel_match = true;
                      break;
                    }
                  }
                }
                apos++;
              }
            } else {
              // [attr] presence
              if (FindCaseInsensitive(attrs, inner) != std::string_view::npos)
                sel_match = true;
            }
          }
          if (sel_match) { matched = true; break; }
        }
        if (matched) {
          ++local_blocked;
          if (self_closing) {
            pos = gt + 1;
          } else {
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
          if (adblock.IsUrlBlocked("", abs, "script").blocked) drop = true;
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
            (is_tiny || adblock.IsUrlBlocked("", ResolveUrl(src, page_url), "image").blocked)) {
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
            adblock.IsUrlBlocked("", ResolveUrl(data, page_url), "image").blocked;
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
            adblock.IsUrlBlocked("", ResolveUrl(src, page_url), "image").blocked) {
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
                  adblock.IsUrlBlocked("", ResolveUrl(isrc, page_url), "image").blocked) {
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
