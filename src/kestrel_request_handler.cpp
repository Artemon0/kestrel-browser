#include "kestrel_request_handler.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include "html_sanitizer_filter.h"
#include "ublock/ublock_engine.h"
#include "include/cef_resource_handler.h"

namespace kestrel {
namespace {

std::string ToLowerAscii(std::string_view input) {
  std::string out(input);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

std::string ResourceTypeToString(CefRequest::ResourceType type) {
  const int t = static_cast<int>(type);
  switch (t) {
    case 0: return "main_frame";
    case 1: return "sub_frame";
    case 2: return "stylesheet";
    case 3: return "script";
    case 4: return "image";
    case 5: return "font";
    case 6: return "xhr";
    default: return "";
  }
}

class CachedResourceHandler : public CefResourceHandler {
 public:
  explicit CachedResourceHandler(CachedAsset asset) : asset_(std::move(asset)) {}

  bool Open(CefRefPtr<CefRequest> /*request*/,
            bool& handle_request,
            CefRefPtr<CefCallback> /*callback*/) override {
    handle_request = true;
    return true;
  }

  void GetResponseHeaders(CefRefPtr<CefResponse> response,
                          int64_t& response_length,
                          CefString& /*redirectUrl*/) override {
    response->SetStatus(asset_.status_code);
    response->SetStatusText(asset_.status_text);
    response->SetMimeType(asset_.mime_type.empty() ? "application/octet-stream"
                                                   : asset_.mime_type);
    response_length = static_cast<int64_t>(asset_.body.size());
  }

  bool Read(void* data_out,
            int bytes_to_read,
            int& bytes_read,
            CefRefPtr<CefResourceReadCallback> /*callback*/) override {
    if (offset_ >= asset_.body.size()) {
      bytes_read = 0;
      return false;
    }
    const size_t remaining = asset_.body.size() - offset_;
    const size_t to_copy =
        std::min(remaining, static_cast<size_t>(std::max(0, bytes_to_read)));
    std::memcpy(data_out, asset_.body.data() + offset_, to_copy);
    offset_ += to_copy;
    bytes_read = static_cast<int>(to_copy);
    return true;
  }

  void Cancel() override {}

 private:
  CachedAsset asset_;
  size_t offset_ = 0;

  IMPLEMENT_REFCOUNTING(CachedResourceHandler);
};

class CacheCaptureFilter : public CefResponseFilter {
 public:
  CacheCaptureFilter(std::string url,
                     std::string mime_type,
                     int status_code,
                     std::string status_text,
                     FastAssetCache* cache)
      : url_(std::move(url)),
        mime_type_(std::move(mime_type)),
        status_code_(status_code),
        status_text_(std::move(status_text)),
        cache_(cache) {}

  bool InitFilter() override { return true; }

  FilterStatus Filter(void* data_in,
                      size_t data_in_size,
                      size_t& data_in_read,
                      void* data_out,
                      size_t data_out_size,
                      size_t& data_out_written) override {
    const size_t to_copy = std::min(data_in_size, data_out_size);
    if (to_copy > 0 && data_in != nullptr && data_out != nullptr) {
      std::memcpy(data_out, data_in, to_copy);
      if (capturing_ && captured_.size() + to_copy <= 2 * 1024 * 1024) {
        const auto* bytes = static_cast<const uint8_t*>(data_in);
        captured_.insert(captured_.end(), bytes, bytes + to_copy);
      } else {
        capturing_ = false;
        captured_.clear();
      }
    }
    data_in_read = to_copy;
    data_out_written = to_copy;

    if (data_in_size == 0) {
      if (capturing_ && !captured_.empty() && cache_ != nullptr) {
        cache_->Put(url_, CachedAsset{std::move(captured_), mime_type_, status_code_,
                                      status_text_});
      }
      return RESPONSE_FILTER_DONE;
    }
    return RESPONSE_FILTER_NEED_MORE_DATA;
  }

 private:
  std::string url_;
  std::string mime_type_;
  int status_code_;
  std::string status_text_;
  FastAssetCache* cache_;
  std::vector<uint8_t> captured_;
  bool capturing_ = true;

  IMPLEMENT_REFCOUNTING(CacheCaptureFilter);
};

}  // namespace

KestrelResourceRequestHandler::KestrelResourceRequestHandler(ublock::ShieldStats* stats,
                                                             FastAssetCache* cache)
    : stats_(stats), cache_(cache) {}

CefResourceRequestHandler::ReturnValue
KestrelResourceRequestHandler::OnBeforeResourceLoad(
    CefRefPtr<CefBrowser> /*browser*/,
    CefRefPtr<CefFrame> frame,
    CefRefPtr<CefRequest> request,
    CefRefPtr<CefCallback> /*callback*/) {
  if (stats_ == nullptr || !stats_->enabled.load(std::memory_order_relaxed)) {
    return RV_CONTINUE;
  }

  const std::string url = request->GetURL().ToString();
  const auto& adblock = ublock::UBlockEngine::Instance();

  const std::string rtype = ResourceTypeToString(request->GetResourceType());

  if (adblock.IsUrlBlocked("", url, rtype).blocked) {
    stats_->blocked_count.fetch_add(1, std::memory_order_relaxed);
    stats_->bytes_saved.fetch_add(28672, std::memory_order_relaxed);
    return RV_CANCEL;
  }

  if (frame && frame->IsMain() && request->GetResourceType() == RT_MAIN_FRAME) {
    const std::string stripped = adblock.StripTrackingParams(url);
    if (stripped != url) {
      stats_->blocked_count.fetch_add(1, std::memory_order_relaxed);
      request->SetURL(stripped);
    }
  }

  return RV_CONTINUE;
}

CefRefPtr<CefResourceHandler> KestrelResourceRequestHandler::GetResourceHandler(
    CefRefPtr<CefBrowser> /*browser*/,
    CefRefPtr<CefFrame> /*frame*/,
    CefRefPtr<CefRequest> request) {
  if (cache_ == nullptr || request->GetMethod().ToString() != "GET") {
    return nullptr;
  }

  const std::string url = request->GetURL().ToString();
  if (auto cached = cache_->Get(url); cached.has_value()) {
    if (stats_ != nullptr) {
      stats_->cache_hits.store(cache_->Hits(), std::memory_order_relaxed);
    }
    return new CachedResourceHandler(std::move(*cached));
  }
  return nullptr;
}

CefRefPtr<CefResponseFilter> KestrelResourceRequestHandler::GetResourceResponseFilter(
    CefRefPtr<CefBrowser> /*browser*/,
    CefRefPtr<CefFrame> /*frame*/,
    CefRefPtr<CefRequest> request,
    CefRefPtr<CefResponse> response) {
  if (request->GetMethod().ToString() != "GET" || response->GetStatus() != 200) {
    return nullptr;
  }

  const std::string mime = ToLowerAscii(response->GetMimeType().ToString());
  const std::string url = request->GetURL().ToString();

  if (mime.find("text/html") != std::string::npos) {
    if (stats_ != nullptr && stats_->enabled.load(std::memory_order_relaxed)) {
      return new HtmlSanitizerFilter(url, stats_);
    }
    return nullptr;
  }

  const std::string cache_control =
      ToLowerAscii(response->GetHeaderByName("cache-control").ToString());
  if (cache_ != nullptr &&
      (cache_control.find("immutable") != std::string::npos ||
       cache_control.find("max-age=") != std::string::npos)) {
    return new CacheCaptureFilter(url, response->GetMimeType().ToString(),
                                  response->GetStatus(),
                                  response->GetStatusText().ToString(), cache_);
  }

  return nullptr;
}

KestrelRequestHandler::KestrelRequestHandler(ublock::ShieldStats* stats,
                                             FastAssetCache* cache,
                                             TabObserver* observer,
                                             int tab_id)
    : resource_handler_(new KestrelResourceRequestHandler(stats, cache)),
      observer_(observer),
      tab_id_(tab_id) {}

CefRefPtr<CefResourceRequestHandler> KestrelRequestHandler::GetResourceRequestHandler(
    CefRefPtr<CefBrowser> /*browser*/,
    CefRefPtr<CefFrame> /*frame*/,
    CefRefPtr<CefRequest> /*request*/,
    bool /*is_navigation*/,
    bool /*is_download*/,
    const CefString& /*request_initiator*/,
    bool& /*disable_default_handling*/) {
  return resource_handler_;
}

bool KestrelRequestHandler::OnOpenURLFromTab(
    CefRefPtr<CefBrowser> /*browser*/,
    CefRefPtr<CefFrame> /*frame*/,
    const CefString& target_url,
    WindowOpenDisposition target_disposition,
    bool /*user_gesture*/) {
  const bool wants_new_tab =
      target_disposition == CEF_WOD_NEW_FOREGROUND_TAB ||
      target_disposition == CEF_WOD_NEW_BACKGROUND_TAB ||
      target_disposition == CEF_WOD_NEW_POPUP ||
      target_disposition == CEF_WOD_NEW_WINDOW ||
      target_disposition == CEF_WOD_SINGLETON_TAB;
  if (!wants_new_tab || observer_ == nullptr) {
    return false;
  }
  std::string url = target_url.ToString();
  if (url.empty()) url = "about:blank";
  observer_->OnOpenNewTab(url);
  return true;
}

}  // namespace kestrel
