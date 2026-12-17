#include "platform/platform.h"

#include <X11/Xlib.h>
#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace kestrel::platform {
namespace {

std::filesystem::path GetHomeDir() {
  if (const char* home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
    return std::filesystem::path(home);
  }
  return std::filesystem::current_path();
}

std::filesystem::path GetDataHome() {
  if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg != nullptr && xdg[0] != '\0') {
    return std::filesystem::path(xdg);
  }
  return GetHomeDir() / ".local" / "share";
}

std::filesystem::path GetExecutableDir() {
  char buffer[4096];
  const ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
  if (len > 0) {
    buffer[len] = '\0';
    return std::filesystem::path(buffer).parent_path();
  }
  return std::filesystem::current_path();
}

Display* GetXDisplay() {
  static Display* display = XOpenDisplay(nullptr);
  return display;
}

// Reads the parent pid of a process from /proc/<pid>/stat.
bool ReadParentPid(pid_t pid, pid_t& ppid) {
  std::ifstream in("/proc/" + std::to_string(pid) + "/stat");
  if (!in) return false;
  std::string line;
  std::getline(in, line);
  // Format: pid (comm) state ppid ... where comm may contain spaces/parens.
  const size_t rparen = line.rfind(')');
  if (rparen == std::string::npos) return false;
  std::istringstream rest(line.substr(rparen + 1));
  char state = 0;
  int parent = 0;
  if (!(rest >> state >> parent)) return false;
  ppid = static_cast<pid_t>(parent);
  return true;
}

uint64_t ReadRssBytes(pid_t pid) {
  std::ifstream in("/proc/" + std::to_string(pid) + "/status");
  if (!in) return 0;
  std::string key;
  while (in >> key) {
    if (key == "VmRSS:") {
      uint64_t kb = 0;
      std::string unit;
      in >> kb >> unit;
      return kb * 1024ULL;
    }
    std::string line;
    std::getline(in, line);
  }
  return 0;
}

}  // namespace

std::string UserDataDir() {
  const std::filesystem::path dir =
      GetDataHome() / "KestrelBrowser" / "UserData";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return dir.string();
}

std::string HistoryFilePath() {
  const std::filesystem::path dir = GetDataHome() / "KestrelBrowser";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return (dir / "history.tsv").string();
}

std::string FilterListsDir() {
  const std::filesystem::path exe_dir = GetExecutableDir();
  const std::filesystem::path cwd = std::filesystem::current_path();
  const std::vector<std::filesystem::path> candidates = {
      exe_dir / "resources" / "ublock_filters",
      exe_dir / ".." / "resources" / "ublock_filters",
      exe_dir / ".." / "share" / "kestrel" / "resources" / "ublock_filters",
      cwd / "resources" / "ublock_filters",
      "/usr/share/kestrel/resources/ublock_filters",
  };
  for (const auto& candidate : candidates) {
    std::error_code ec;
    if (std::filesystem::exists(candidate, ec) &&
        std::filesystem::is_directory(candidate, ec)) {
      return std::filesystem::weakly_canonical(candidate, ec).string();
    }
  }
  return {};
}

void ConfigureProcess() {
  // No global process configuration needed on Linux.
}

uint64_t NowMs() {
  using namespace std::chrono;
  return static_cast<uint64_t>(
      duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::string ProcessTreeMemoryLabel() {
  const pid_t root_pid = getpid();

  // Collect all processes and their parents.
  std::unordered_map<pid_t, pid_t> parent_of;
  DIR* dir = opendir("/proc");
  if (dir != nullptr) {
    while (dirent* entry = readdir(dir)) {
      const char* name = entry->d_name;
      if (name[0] < '0' || name[0] > '9') continue;
      const pid_t pid = static_cast<pid_t>(std::atoi(name));
      pid_t ppid = 0;
      if (pid > 0 && ReadParentPid(pid, ppid)) {
        parent_of[pid] = ppid;
      }
    }
    closedir(dir);
  }

  // Walk the process tree rooted at this process.
  std::unordered_set<pid_t> tree{root_pid};
  bool added = true;
  while (added) {
    added = false;
    for (const auto& [pid, ppid] : parent_of) {
      if (tree.count(ppid) && !tree.count(pid)) {
        tree.insert(pid);
        added = true;
      }
    }
  }

  uint64_t total_bytes = 0;
  for (pid_t pid : tree) {
    total_bytes += ReadRssBytes(pid);
  }

  const double mb = static_cast<double>(total_bytes) / (1024.0 * 1024.0);
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.1f MB - %zu proc", mb, tree.size());
  return buf;
}

void ShowChildWindow(NativeHandle child, bool show) {
  if (!child) return;
  Display* display = GetXDisplay();
  if (display == nullptr) return;
  if (show) {
    XMapWindow(display, static_cast<Window>(child));
  } else {
    XUnmapWindow(display, static_cast<Window>(child));
  }
  XFlush(display);
}

void MoveChildWindow(NativeHandle child, int x, int y, int width, int height) {
  if (!child) return;
  Display* display = GetXDisplay();
  if (display == nullptr) return;
  XMoveResizeWindow(display, static_cast<Window>(child), x, y,
                    static_cast<unsigned int>(std::max(1, width)),
                    static_cast<unsigned int>(std::max(1, height)));
  XFlush(display);
}

}  // namespace kestrel::platform
