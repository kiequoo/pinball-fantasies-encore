#include "game/ScoreList.h"

#include <algorithm>
#include <charconv>
#include <ctime>

#include "core/File.h"

namespace encore {

namespace {

constexpr std::string_view kFile = "scores.txt";

bool plainName(u8 c) { return c >= 0x20 && c < 0x7f && c != '"'; }

}  // namespace

int addScore(ScoreList& list, const ScoreEntry& entry) {
  if (entry.score.isZero()) return -1;
  std::size_t at = 0;
  while (at < list.size() && !(entry.score > list[at].score)) ++at;
  if (at >= kScoreListSize) return -1;
  list.insert(list.begin() + static_cast<std::ptrdiff_t>(at), entry);
  if (list.size() > kScoreListSize) list.resize(kScoreListSize);
  return static_cast<int>(at);
}

int addGameScores(ScoreList& list, const std::vector<Bcd>& scores, const std::vector<std::array<u8, 3>>& names, const std::string& date) {
  int kept = 0;
  for (std::size_t p = 0; p < scores.size(); ++p) {
    ScoreEntry e;
    e.score = scores[p];
    e.name = {'-', '-', '-'};
    if (p < names.size() && names[p] != std::array<u8, 3>{}) e.name = names[p];
    e.date = date;
    kept += addScore(list, e) >= 0;
  }
  return kept;
}

Bcd scoreFloor(const ScoreList& list) { return list.size() < kScoreListSize ? Bcd{} : list.back().score; }

std::optional<Chase> chaseScore(const ScoreList& list, const Bcd& own, int depth) {
  const int n = std::min<int>(depth, static_cast<int>(list.size()));
  for (int i = n - 1; i >= 0; --i)
    if (list[static_cast<std::size_t>(i)].score > own) return Chase{list[static_cast<std::size_t>(i)].score, i + 1};
  return std::nullopt;
}

std::string today() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[16];
  std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
  return buf;
}

std::string ScoreBook::toText() const {
  std::string out =
      "# Best scores: table (1-8), list (PC or AMIGA), score, \"initials\", date. Twenty a list; edit with the game closed.\n";
  for (const bool amiga : {false, true})
    for (std::size_t t = 0; t < kTables; ++t)
      for (const ScoreEntry& e : (amiga ? amiga_ : pc_)[t]) {
        out += std::to_string(t + 1) + (amiga ? " AMIGA " : " PC ");
        for (u8 c : e.score.digits) out += static_cast<char>('0' + c);
        out += " \"";
        for (u8 c : e.name) out += plainName(c) ? static_cast<char>(c) : ' ';
        out += "\" " + (e.date.empty() ? std::string("-") : e.date) + "\n";
      }
  return out;
}

ScoreBook ScoreBook::fromText(std::string_view text) {
  ScoreBook book;
  while (!text.empty()) {
    const std::size_t eol = text.find('\n');
    std::string_view line = text.substr(0, eol);
    text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    // table, list, 12 digits, "abc", date
    const std::size_t q1 = line.find('"');
    if (q1 == std::string_view::npos || q1 + 4 >= line.size() || line[q1 + 4] != '"') continue;
    int table = 0;
    std::string_view head = line.substr(0, q1);
    const auto [p, ec] = std::from_chars(head.data(), head.data() + head.size(), table);
    if (ec != std::errc{} || table < 1 || table > static_cast<int>(kTables)) continue;
    head.remove_prefix(static_cast<std::size_t>(p - head.data()));
    while (!head.empty() && head.front() == ' ') head.remove_prefix(1);
    bool amiga = false;
    if (head.starts_with("AMIGA")) amiga = true, head.remove_prefix(5);
    else if (head.starts_with("PC")) head.remove_prefix(2);
    else continue;
    while (!head.empty() && head.front() == ' ') head.remove_prefix(1);
    while (!head.empty() && head.back() == ' ') head.remove_suffix(1);
    if (head.size() != Bcd::kDigits || !std::all_of(head.begin(), head.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
    ScoreEntry e;
    for (std::size_t i = 0; i < Bcd::kDigits; ++i) e.score.digits[i] = static_cast<u8>(head[i] - '0');
    for (std::size_t i = 0; i < 3; ++i) e.name[i] = static_cast<u8>(line[q1 + 1 + i]);
    std::string_view date = line.substr(q1 + 5);
    while (!date.empty() && date.front() == ' ') date.remove_prefix(1);
    while (!date.empty() && date.back() == ' ') date.remove_suffix(1);
    if (date != "-") e.date = std::string(date);
    ScoreList& list = amiga ? book.amiga_[static_cast<std::size_t>(table - 1)] : book.pc_[static_cast<std::size_t>(table - 1)];
    // (the file is in order; a hand-edited one is put in order, as the game would have it)
    addScore(list, e);
  }
  return book;
}

ScoreBook ScoreBook::load(const std::filesystem::path& dir, const Config& config) {
  if (const auto raw = file::readAll(dir / std::string(kFile))) {
    return fromText(std::string_view(reinterpret_cast<const char*>(raw->data()), raw->size()));
  }
  ScoreBook book;
  const Config builtIn = Config::defaults();
  for (std::size_t t = 0; t < kTables; ++t) {
    for (const HighScore& h : config.highScores[t]) addScore(book.pc_[t], ScoreEntry{h.score, h.name, {}});
    // (the Amiga's physics have no TABLEn.HI: they begin with the four the game is made with, never a player's own PC scores)
    for (const HighScore& h : builtIn.highScores[t]) addScore(book.amiga_[t], ScoreEntry{h.score, h.name, {}});
  }
  return book;
}

void ScoreBook::save(const std::filesystem::path& dir) const {
  const std::string text = toText();
  file::writeAll(dir / std::string(kFile), ByteView(reinterpret_cast<const u8*>(text.data()), text.size()));
}

}  // namespace encore
