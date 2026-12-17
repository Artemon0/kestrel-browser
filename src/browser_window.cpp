#include "browser_window.h"

namespace kestrel {

BrowserWindow::BrowserWindow(ublock::ShieldStats* stats, FastAssetCache* cache)
    : stats_(stats), cache_(cache) {}

BrowserWindow::~BrowserWindow() {
  history_.Save();
  DestroyPlatformUi();
  tab_engine_.reset();
}

void BrowserWindow::InitTabEngine() {
  tab_engine_ = std::make_unique<TabEngine>(
      [this]() { return GetContentArea(); }, stats_, cache_,
      [this]() { OnTabStateChanged(); }, [this]() { RequestClose(); });
}

void BrowserWindow::OnTabStateChanged() {
  if (!tab_engine_) return;
  if (const TabInfo* active = tab_engine_->ActiveTab()) {
    if (!active->is_loading && !active->url.empty()) {
      history_.RecordVisit(active->url, active->title);
    }
  }
  SyncOmniboxWithActiveTab();
  NotifyUiChanged();
}

void BrowserWindow::UpdateRamMetrics() {
  ram_text_ = platform::ProcessTreeMemoryLabel();
}

void BrowserWindow::NewTab(const std::string& url) {
  if (tab_engine_) tab_engine_->CreateTab(url);
}

void BrowserWindow::CloseTab(int tab_id) {
  if (tab_engine_) tab_engine_->CloseTab(tab_id);
}

void BrowserWindow::ActivateTab(int tab_id) {
  if (tab_engine_) tab_engine_->ActivateTab(tab_id);
}

void BrowserWindow::NavigateActive(const std::string& raw_input) {
  if (tab_engine_) tab_engine_->NavigateActive(raw_input);
}

void BrowserWindow::GoBack() {
  if (tab_engine_) tab_engine_->GoBack();
}

void BrowserWindow::GoForward() {
  if (tab_engine_) tab_engine_->GoForward();
}

void BrowserWindow::Reload() {
  if (tab_engine_) tab_engine_->Reload();
}

void BrowserWindow::ToggleShield() {
  if (!stats_) return;
  stats_->enabled.store(!stats_->enabled.load(std::memory_order_relaxed),
                        std::memory_order_relaxed);
  NotifyUiChanged();
}

bool BrowserWindow::shield_on() const {
  return stats_ && stats_->enabled.load(std::memory_order_relaxed);
}

uint64_t BrowserWindow::blocked_count() const {
  return stats_ ? stats_->blocked_count.load(std::memory_order_relaxed) : 0;
}

}  // namespace kestrel
