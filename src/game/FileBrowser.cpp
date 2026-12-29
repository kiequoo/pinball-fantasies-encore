#include "game/FileBrowser.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <system_error>

namespace encore {
namespace {

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool isFolder(const std::filesystem::path& p) {
  std::error_code ec;
  return std::filesystem::is_directory(p, ec) && !ec;
}

}  // namespace

std::string displayText(std::string_view text) {
  std::string out;
  bool inRun = false;  // in the bytes of one letter that is not ASCII
  for (const char ch : text) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c >= 0x80) {
      if (!inRun) out += '?';
      inRun = true;
      continue;
    }
    inRun = false;
    if (std::isalnum(c)) out += static_cast<char>(std::toupper(c));
    else if (c == '.' || c == ':' || c == '-' || c == '>' || c == ' ' || c == '?') out += ch;
    else if (c == '/' || c == '\\') out += '>';
    else if (c == '_') out += '-';
    else if (c == '(') out += ' ';  // (a bracket is not in the letters; what it holds is still read)
    else if (c == ')') continue;
    else out += '?';
  }
  return out;
}

std::string fitText(const std::string& text, std::size_t width, bool keepEnd) {
  if (text.size() <= width) return text;
  if (width <= 2) return text.substr(0, width);
  return keepEnd ? ".." + text.substr(text.size() - (width - 2)) : text.substr(0, width - 2) + "..";
}

bool couldHoldAGame(const std::filesystem::path& file) {
  const std::string ext = lower(file.extension().string());
  for (const char* e : {".sh", ".exe", ".zip", ".iso", ".bin", ".img", ".cue", ".gog"})
    if (ext == e) return true;
  return false;
}

std::vector<Place> importPlaces(const std::filesystem::path& last, const std::filesystem::path& downloads,
                                const std::filesystem::path& own) {
  std::vector<Place> places;
  const auto add = [&](const std::string& label, const std::filesystem::path& path) {
    if (path.empty() || !isFolder(path)) return;
    for (const Place& p : places) {
      std::error_code ec2;
      if (std::filesystem::equivalent(p.path, path, ec2) && !ec2) return;
    }
    places.push_back({label, path});
  };
  const auto env = [](const char* name) -> std::string {
    const char* v = std::getenv(name);
    return v ? v : "";
  };
  add("LAST FOLDER", last);
#ifdef _WIN32
  const std::filesystem::path home = env("USERPROFILE");
#else
  const std::filesystem::path home = env("HOME");
#endif
  add("HOME", home);
  add("DOWNLOADS", downloads);
  if (!home.empty()) add("DOWNLOADS", home / "Downloads");  // (when the system names none)
  if (!home.empty()) add("GOG GAMES", home / "GOG Games");
#ifdef _WIN32
  add("GOG GAMES", "C:\\GOG Games");
  add("GOG GALAXY GAMES", "C:\\Program Files (x86)\\GOG Galaxy\\Games");
  for (char letter = 'C'; letter <= 'Z'; ++letter) {
    const std::string drive = std::string(1, letter) + ":\\";
    add(std::string("DRIVE ") + letter, drive);
  }
#else
  // Discs and cards the desktop has mounted, a folder for each.
  std::vector<std::filesystem::path> mounts;
#ifdef __APPLE__
  mounts = {"/Volumes"};
#else
  const std::string user = !env("USER").empty() ? env("USER") : env("LOGNAME");
  if (!user.empty()) {
    mounts.push_back(std::filesystem::path("/run/media") / user);
    mounts.push_back(std::filesystem::path("/media") / user);
  }
#endif
  for (const auto& mount : mounts) {
    std::error_code ec;
    std::vector<std::filesystem::path> found;
    for (std::filesystem::directory_iterator it(mount, std::filesystem::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec))
      found.push_back(it->path());
    std::sort(found.begin(), found.end());
    for (const auto& p : found) add(fitText(displayText(p.filename().string()), 24, false), p);
  }
#endif
  add("GAME FOLDER", own);
  return places;
}

FileBrowser::FileBrowser(std::filesystem::path folder) : top_(folder) { open(folder); }

void FileBrowser::open(const std::filesystem::path& folder, const std::string& select) {
  folder_ = folder;
  rows_.clear();
  rows_.push_back({RowKind::ImportHere, {}});
  if (folder_.has_parent_path() && folder_.parent_path() != folder_ && folder_ != top_)
    rows_.push_back({RowKind::Up, {}});
  std::vector<Row> folders, files;
  std::error_code ec;
  readable_ = true;
  for (std::filesystem::directory_iterator it(folder_, std::filesystem::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (name.empty() || name[0] == '.') continue;
    if (isFolder(it->path())) folders.push_back({RowKind::Folder, name});
    else if (couldHoldAGame(it->path())) {
      std::error_code fec;
      if (std::filesystem::is_regular_file(it->path(), fec) && !fec) files.push_back({RowKind::File, name});
    }
  }
  if (ec) readable_ = false;
  const auto byName = [](const Row& a, const Row& b) {
    const std::string x = lower(a.name), y = lower(b.name);
    return x != y ? x < y : a.name < b.name;
  };
  std::sort(folders.begin(), folders.end(), byName);
  std::sort(files.begin(), files.end(), byName);
  rows_.insert(rows_.end(), folders.begin(), folders.end());
  rows_.insert(rows_.end(), files.begin(), files.end());
  cursor_ = scroll_ = 0;
  if (!select.empty())
    for (std::size_t i = 0; i < rows_.size(); ++i)
      if (rows_[i].kind == RowKind::Folder && rows_[i].name == select) cursor_ = i;
}

void FileBrowser::move(int by) {
  const int n = static_cast<int>(rows_.size());
  cursor_ = static_cast<std::size_t>(((static_cast<int>(cursor_) + by) % n + n) % n);
}

void FileBrowser::page(int direction, std::size_t visible) {
  const long step = static_cast<long>(std::max<std::size_t>(visible, 1)) * (direction < 0 ? -1 : 1);
  const long to = std::clamp(static_cast<long>(cursor_) + step, 0L, static_cast<long>(rows_.size()) - 1);
  cursor_ = static_cast<std::size_t>(to);
}

std::size_t FileBrowser::firstRow(std::size_t visible) {
  visible = std::max<std::size_t>(visible, 1);
  if (cursor_ < scroll_) scroll_ = cursor_;
  if (cursor_ >= scroll_ + visible) scroll_ = cursor_ + 1 - visible;
  if (scroll_ + visible > rows_.size()) scroll_ = rows_.size() > visible ? rows_.size() - visible : 0;
  return scroll_;
}

FileBrowser::Taken FileBrowser::take() {
  const Row row = rows_[cursor_];
  switch (row.kind) {
    case RowKind::ImportHere: return {Taken::Kind::Import, folder_};
    case RowKind::Up: back(); return {Taken::Kind::Opened, folder_};
    case RowKind::Folder: open(folder_ / row.name); return {Taken::Kind::Opened, folder_};
    case RowKind::File: return {Taken::Kind::Import, folder_ / row.name};
  }
  return {};
}

bool FileBrowser::back() {
  if (folder_ == top_ || !folder_.has_parent_path() || folder_.parent_path() == folder_) return false;
  const std::string left = folder_.filename().string();
  open(folder_.parent_path(), left);
  return true;
}

}  // namespace encore
