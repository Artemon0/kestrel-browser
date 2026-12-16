#pragma once

#include <string>
#include "ublock/ublock_engine.h"
#include "include/cef_response_filter.h"

namespace kestrel {

// Streaming HTML sanitizer running in C++ inside Chromium's network pipeline
// before Blink tokenizes DOM or V8 allocates heap.
class HtmlSanitizerFilter : public CefResponseFilter {
 public:
  HtmlSanitizerFilter(std::string page_url, ublock::ShieldStats* stats);

  bool InitFilter() override;
  FilterStatus Filter(void* data_in,
                      size_t data_in_size,
                      size_t& data_in_read,
                      void* data_out,
                      size_t data_out_size,
                      size_t& data_out_written) override;

  static std::string SanitizeHtml(const std::string& raw_html,
                                  const std::string& page_url,
                                   ublock::ShieldStats* stats);

 private:
  std::string page_url_;
  ublock::ShieldStats* stats_;
  std::string buffer_;
  std::string sanitized_;
  size_t out_offset_ = 0;
  bool finalized_ = false;

  IMPLEMENT_REFCOUNTING(HtmlSanitizerFilter);
};

}  // namespace kestrel
