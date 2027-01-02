// Reading archives and discs, telling releases apart by contents, and importing a copy.
// Everything here is made in the test (a tiny disc, a tiny zip, a tiny release table); no game
// files are needed.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <filesystem>
#include <string>
#include <vector>

#include "Test.h"
#include "core/CdImage.h"
#include "core/File.h"
#include "core/Sha256.h"
#include "core/Zip.h"
#include "data/Releases.h"
#include "data/Scanner.h"
#include "game/Import.h"
#include "data/Library.h"

using namespace encore;

namespace {

void put16(Bytes& b, std::size_t at, u32 v) { b[at] = static_cast<u8>(v); b[at + 1] = static_cast<u8>(v >> 8); }
void put32(Bytes& b, std::size_t at, u32 v) { put16(b, at, v & 0xffff); put16(b, at + 2, v >> 16); }

Bytes bytesOf(const std::string& s) { return Bytes(s.begin(), s.end()); }

/// A zip of stored (uncompressed) files, with `lead` bytes in front, as an installer has.
Bytes makeZip(const std::vector<std::pair<std::string, Bytes>>& files, std::size_t lead = 0) {
  Bytes out(lead, 0x23);
  std::vector<std::size_t> offsets;
  for (const auto& [name, data] : files) {
    offsets.push_back(out.size() - lead);
    Bytes h(30, 0);
    put32(h, 0, 0x04034b50);
    put32(h, 18, static_cast<u32>(data.size()));
    put32(h, 22, static_cast<u32>(data.size()));
    put16(h, 26, static_cast<u32>(name.size()));
    out.insert(out.end(), h.begin(), h.end());
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), data.begin(), data.end());
  }
  const std::size_t directory = out.size() - lead;
  for (std::size_t i = 0; i < files.size(); ++i) {
    Bytes c(46, 0);
    put32(c, 0, 0x02014b50);
    put32(c, 20, static_cast<u32>(files[i].second.size()));
    put32(c, 24, static_cast<u32>(files[i].second.size()));
    put16(c, 28, static_cast<u32>(files[i].first.size()));
    put32(c, 42, static_cast<u32>(offsets[i]));
    out.insert(out.end(), c.begin(), c.end());
    out.insert(out.end(), files[i].first.begin(), files[i].first.end());
  }
  const std::size_t size = out.size() - lead - directory;
  Bytes e(22, 0);
  put32(e, 0, 0x06054b50);
  put16(e, 10, static_cast<u32>(files.size()));
  put32(e, 12, static_cast<u32>(size));
  put32(e, 16, static_cast<u32>(directory));
  out.insert(out.end(), e.begin(), e.end());
  return out;
}

/// An ISO 9660 disc: a folder `sub` with `inner`, and `top` in the root. `sector` is 2048 for a
/// plain image or 2352 (data after 24 bytes, as a mode 2 rip has it).
Bytes makeDisc(std::size_t sector, std::size_t skip, const std::string& topName, const Bytes& top, const std::string& subName,
               const std::string& innerName, const Bytes& inner) {
  const std::size_t sectors = 32;
  Bytes img(sectors * sector, 0);
  auto at = [&](std::size_t s) { return s * sector + skip; };
  auto record = [&](Bytes& dir, std::size_t& pos, const std::string& name, u32 extent, u32 length, bool folder) {
    const std::size_t len = 33 + name.size() + (name.size() % 2 == 0 ? 1 : 0);
    dir[pos] = static_cast<u8>(len);
    put32(dir, pos + 2, extent);
    put32(dir, pos + 10, length);
    dir[pos + 25] = folder ? 2 : 0;
    dir[pos + 32] = static_cast<u8>(name.size());
    std::memcpy(&dir[pos + 33], name.data(), name.size());
    pos += len;
  };
  // sector 16: the volume descriptor, its root folder record at 156; root at sector 18, `sub` at 19
  img[at(16)] = 1;
  std::memcpy(&img[at(16) + 1], "CD001", 5);
  Bytes root(2048, 0), sub(2048, 0);
  std::size_t p = 0;
  record(root, p, std::string(1, '\0'), 18, 2048, true);
  record(root, p, std::string(1, '\1'), 18, 2048, true);
  record(root, p, subName, 19, 2048, true);
  record(root, p, topName + ";1", 20, static_cast<u32>(top.size()), false);
  p = 0;
  record(sub, p, std::string(1, '\0'), 19, 2048, true);
  record(sub, p, std::string(1, '\1'), 18, 2048, true);
  record(sub, p, innerName + ";1", 22, static_cast<u32>(inner.size()), false);
  Bytes volume(34, 0);
  std::size_t q = 0;
  record(volume, q, std::string(1, '\0'), 18, 2048, true);
  std::memcpy(&img[at(16) + 156], volume.data(), 34);
  std::memcpy(&img[at(18)], root.data(), 2048);
  std::memcpy(&img[at(19)], sub.data(), 2048);
  // a file's sectors follow one another, each with its own header in a raw image
  auto lay = [&](std::size_t first, const Bytes& data) {
    for (std::size_t off = 0, s = first; off < data.size(); off += 2048, ++s)
      std::memcpy(&img[at(s)], data.data() + off, std::min<std::size_t>(2048, data.size() - off));
  };
  lay(20, top);
  lay(22, inner);
  return img;
}

/// Writes a file, folders and all, as the importer does.
bool put(const std::filesystem::path& path, const Bytes& data) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  return file::writeAll(path, data);
}

std::filesystem::path scratch(const char* name) {
  const auto dir = std::filesystem::temp_directory_path() / (std::string("encore-test-") + name);
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

}  // namespace

TEST(zip_after_a_stub) {
  const Bytes a = bytesOf("hello"), b = bytesOf("world!!");
  for (const std::size_t lead : {std::size_t{0}, std::size_t{37}, std::size_t{1000}}) {
    const Bytes zip = makeZip({{"x/a.txt", a}, {"b.txt", b}}, lead);
    CHECK(isZip(zip));
    const auto files = readZip(zip);
    CHECK_EQ(files.size(), 2u);
    if (files.size() == 2) {
      CHECK(files[0].name == "x/a.txt" && files[0].data == a);
      CHECK(files[1].name == "b.txt" && files[1].data == b);
    }
    const auto only = readZip(zip, [](const std::string& n, std::size_t) { return n == "b.txt"; });
    CHECK_EQ(only.size(), 1u);
  }
  CHECK(!isZip(bytesOf("not a zip at all, just text")));
  CHECK(readZip(bytesOf("not a zip at all, just text")).empty());
}

TEST(cd_image_layouts) {
  const Bytes top = bytesOf("TOP FILE"), inner = Bytes(5000, 0x5a);
  for (const auto& [sector, skip] : {std::pair<std::size_t, std::size_t>{2048, 0}, {2352, 24}, {2352, 16}}) {
    const Bytes disc = makeDisc(sector, skip, "TOP.DAT", top, "SUB", "IN.DAT", inner);
    CHECK(isCdImage(disc));
    const auto files = readCdImage(disc);
    CHECK_EQ(files.size(), 2u);
    for (const auto& f : files) {
      if (f.name == "TOP.DAT") CHECK(f.data == top);
      else if (f.name == "SUB/IN.DAT") CHECK(f.data == inner);
      else CHECK(false);
    }
    const auto small = readCdImage(disc, [](const std::string&, std::size_t size) { return size < 100; });
    CHECK_EQ(small.size(), 1u);
  }
}

TEST(cd_image_refuses_damage) {
  const Bytes top = bytesOf("TOP FILE"), inner = Bytes(5000, 1);
  Bytes disc = makeDisc(2352, 24, "TOP.DAT", top, "SUB", "IN.DAT", inner);
  // cut short: the file's sectors are not all there
  const Bytes cut(disc.begin(), disc.begin() + static_cast<std::ptrdiff_t>(21 * 2352));
  CHECK(readCdImage(cut).empty());
  // not a disc at all
  CHECK(!isCdImage(Bytes(100000, 0)));
  CHECK(readCdImage(Bytes(100000, 0)).empty());
  // a folder that lists itself must not loop for ever
  put32(disc, 19 * 2352 + 24 + 2, 19);
  put32(disc, 18 * 2352 + 24 + 34 + 34 + 2, 18);  // "sub" now points back at the root
  CHECK(readCdImage(disc).empty() || readCdImage(disc).size() <= 20000);
}

TEST(safe_paths) {
  CHECK(file::safeRelativePath("TABLE1.PRG"));
  CHECK(file::safeRelativePath("PFD/FANTASY/TABLE1.PRG"));
  CHECK(!file::safeRelativePath(""));
  CHECK(!file::safeRelativePath("/etc/passwd"));
  CHECK(!file::safeRelativePath("../x"));
  CHECK(!file::safeRelativePath("a/../../x"));
  CHECK(!file::safeRelativePath("a\\b"));
  CHECK(!file::safeRelativePath("C:/x"));
  CHECK(!file::safeRelativePath("a//b"));
  CHECK(!file::safeRelativePath("__MACOSX/a"));
  CHECK(!file::safeRelativePath(".hidden"));
}

TEST(scanner_finds_a_release_whatever_holds_it) {
  const Bytes a = bytesOf("first file of the tiny game"), b = bytesOf("the second, a little longer than the first");
  const std::string sa = sha256Hex(a), sb = sha256Hex(b);
  const std::vector<Release> releases = {Release{"tiny", "Tiny Game", "Tiny", "TINY", Status::Playable,
                                                 {{"A.DAT", a.size(), sa.c_str(), true},
                                                  {"SUB/B.DAT", b.size(), sb.c_str(), true},
                                                  {"NOTE.TXT", 0, "", false}}}};
  const Bytes note = bytesOf("beside them");

  // a disc inside a zip behind a stub, holding the files under other names than the table's
  const Bytes disc = makeDisc(2352, 24, "WHATEVER.BIN", a, "ELSE", "OTHER.BIN", b);
  const Bytes installer = makeZip({{"data/game.gog", disc}, {"data/music.ogg", Bytes(300, 7)}}, 55);
  {
    const std::vector<Release> plain = {Release{"tiny", "Tiny Game", "Tiny", "TINY", Status::Playable,
                                                {{"A.DAT", a.size(), sa.c_str(), true}, {"SUB/B.DAT", b.size(), sb.c_str(), true}}}};
    Scanner s(plain);
    s.addFile("installer.sh", installer);
    const auto r = s.result();
    CHECK_EQ(r.found.size(), 1u);
    if (r.found.size() == 1) {
      CHECK(r.found[0].files.at("A.DAT") == a);
      CHECK(r.found[0].files.at("SUB/B.DAT") == b);
    }
  }
  // a release that wants a file by name is not whole without it
  {
    Scanner s(releases);
    s.addFile("installer.sh", installer);
    CHECK(s.result().found.empty());
  }
  // loose files, with the by-name one beside them, and another by that name elsewhere
  {
    Scanner s(releases);
    s.addFile("other/NOTE.TXT", bytesOf("not mine"));
    s.addFile("mine/anything.bin", a);
    s.addFile("mine/more.bin", b);
    s.addFile("mine/note.txt", note);
    const auto r = s.result();
    CHECK_EQ(r.found.size(), 1u);
    if (r.found.size() == 1) CHECK(r.found[0].files.at("NOTE.TXT") == note);
  }
  // one file changed: nothing found whole, the closest named, the file said
  {
    Scanner s(releases);
    Bytes bad = b;
    bad[3] ^= 1;
    s.addFile("x/A.DAT", a);
    s.addFile("x/B.DAT", bad);
    const auto r = s.result();
    CHECK(r.found.empty());
    CHECK(r.closest == "Tiny Game");
    CHECK(!r.missing.empty() && r.missing[0] == "SUB/B.DAT");
    CHECK(!r.differing.empty() && r.differing[0] == "SUB/B.DAT");
  }
  // nothing known
  {
    Scanner s(releases);
    s.addFile("y/random.bin", bytesOf("nothing to see"));
    const auto r = s.result();
    CHECK(r.found.empty() && r.closest.empty());
  }
}

TEST(scanner_reads_a_folder_and_an_installed_game) {
  const Bytes a = bytesOf("first file of the tiny game"), b = bytesOf("the second, a little longer than the first");
  const std::string sa = sha256Hex(a), sb = sha256Hex(b);
  const std::vector<Release> releases = {Release{"tiny", "Tiny Game", "Tiny", "TINY", Status::Playable,
                                                 {{"A.DAT", a.size(), sa.c_str(), true}, {"SUB/B.DAT", b.size(), sb.c_str(), true}}}};
  // as GOG installs it: the disc image sits in the folder under a name of its own, with other files
  const auto dir = scratch("installed");
  std::filesystem::create_directories(dir / "game" / "data");
  const Bytes disc = makeDisc(2352, 24, "A_.BIN", a, "SUB", "B_.BIN", b);
  CHECK(file::writeAll(dir / "game" / "data" / "image.dat", disc));  // (not called .gog: a name is not what is looked at)
  CHECK(file::writeAll(dir / "game" / "start.sh", bytesOf("#!/bin/sh\necho hi\n")));
  Scanner s(releases);
  s.addPath(dir);
  const auto r = s.result();
  CHECK_EQ(r.found.size(), 1u);
  std::filesystem::remove_all(dir);
}

TEST(import_copies_a_playable_release_and_is_idempotent) {
  const Bytes a = bytesOf("first file of the tiny game"), b = bytesOf("the second, a little longer than the first");
  const std::string sa = sha256Hex(a), sb = sha256Hex(b);
  const std::vector<Release> releases = {
      Release{"tiny", "Tiny Game", "Tiny", "TINY", Status::Playable,
              {{"A.DAT", a.size(), sa.c_str(), true}, {"SUB/B.DAT", b.size(), sb.c_str(), true}}},
      Release{"later", "Later Game", "Later", "", Status::RecognisedOnly, {{"L.DAT", 4, "", true}}}};
  const auto src = scratch("import-src"), prefs = scratch("import-prefs");

  // nothing known in the source: nothing written, and it says so
  CHECK(file::writeAll(src / "junk.bin", bytesOf("junk")));
  const ImportResult none = importGame(src, prefs, releases);
  CHECK(!none.imported && !none.changed);
  CHECK(none.message.find("Nothing in") != std::string::npos);
  CHECK(none.lines.empty() && none.closest.empty());
  CHECK(!std::filesystem::exists(prefs / "TINY"));

  // a folder holding the release under other names (inside a disc image): imported under the table's
  CHECK(put(src / "d" / "image.bin", makeDisc(2352, 24, "X.BIN", a, "Y", "Z.BIN", b)));
  const ImportResult first = importGame(src, prefs, releases);
  CHECK(first.imported && first.changed);
  CHECK(first.lines.size() == 1 && first.lines[0].outcome == ImportOutcome::Imported && first.lines[0].title == "Tiny Game");
  CHECK(file::readAll(prefs / "TINY" / "A.DAT") == std::optional<Bytes>(a));
  CHECK(file::readAll(prefs / "TINY" / "SUB" / "B.DAT") == std::optional<Bytes>(b));

  // again: already in place, nothing rewritten
  const ImportResult again = importGame(src, prefs, releases);
  CHECK(again.imported && !again.changed);
  CHECK(again.message.find("already in place") != std::string::npos);
  CHECK(again.lines.size() == 1 && again.lines[0].outcome == ImportOutcome::AlreadyThere);

  // the folder holds something else of the game: left alone, and said
  std::filesystem::remove_all(prefs);
  CHECK(put(prefs / "TINY" / "A.DAT", bytesOf("something else")));
  const ImportResult blocked = importGame(src, prefs, releases);
  CHECK(!blocked.imported && !blocked.changed);
  CHECK(file::readAll(prefs / "TINY" / "A.DAT") == std::optional<Bytes>(bytesOf("something else")));
  CHECK(blocked.message.find("already holds other files") != std::string::npos);
  CHECK(blocked.lines.size() == 1 && blocked.lines[0].outcome == ImportOutcome::FolderTaken);

  std::filesystem::remove_all(src);
  std::filesystem::remove_all(prefs);
}

TEST(import_names_a_release_it_cannot_play_yet) {
  const Bytes l = bytesOf("LATE");
  const std::string sl = sha256Hex(l);
  const std::vector<Release> releases = {Release{"later", "Later Game", "Later", "", Status::RecognisedOnly, {{"L.DAT", l.size(), sl.c_str(), true}}}};
  const auto src = scratch("later-src"), prefs = scratch("later-prefs");
  CHECK(file::writeAll(src / "whatever.bin", l));
  const ImportResult r = importGame(src, prefs, releases);
  CHECK(!r.imported && !r.changed);
  CHECK(r.message.find("Later Game") != std::string::npos);
  CHECK(r.message.find("cannot be played yet") != std::string::npos);
  CHECK(r.lines.size() == 1 && r.lines[0].outcome == ImportOutcome::NotPlayable);
  CHECK(std::filesystem::is_empty(prefs));
  std::filesystem::remove_all(src);
  std::filesystem::remove_all(prefs);
}

// With the real installers (ENCORE_GOG: a folder holding GOG's .sh files, or the folders they
// installed): each is told apart by its contents. Skipped without them, as the tests that need the
// game's own files are.
TEST(gog_installers_are_recognised) {
  const char* dir = std::getenv("ENCORE_GOG");
  if (!dir) {
    std::printf("  (skipped: ENCORE_GOG is not set)\n");
    return;
  }
  Scanner scanner;
  scanner.addPath(dir);
  const auto result = scanner.result();
  std::vector<std::string> ids;
  for (const auto& found : result.found) ids.push_back(found.release->id);
  auto has = [&](const char* id) { return std::find(ids.begin(), ids.end(), std::string(id)) != ids.end(); };
  CHECK(has("fantasies-deluxe-gog"));
  CHECK(has("dreams-deluxe-gog"));
  CHECK(has("illusions-gog"));
  for (const auto& found : result.found)
    for (const auto& file : found.release->files) CHECK(found.files.count(file.path) == 1);
}

// A folder of other things must not be read into memory: a scan of somebody's downloads met an
// 8 GB disc image and a zip as big, and the program died of it. (Sparse files: no disk is used.)
TEST(scanner_does_not_read_huge_files) {
  const auto dir = scratch("huge");
  for (const char* name : {"big.zip", "big.iso", "big.sh"}) {
    std::ofstream(dir / name, std::ios::binary).put('x');
    std::error_code ec;
    std::filesystem::resize_file(dir / name, 600ull << 20, ec);
    if (ec) {
      std::printf("  (skipped: no sparse files here)\n");
      std::filesystem::remove_all(dir);
      return;
    }
  }
  Scanner s;
  s.addPath(dir);
  const auto r = s.result();
  CHECK(r.found.empty());
  std::filesystem::remove_all(dir);
}

// Which games are installed: Dreams is found by PD.EXE, a --dreams folder is taken as given, and
// a folder of other things is not a game.
TEST(library_finds_dreams_by_its_files) {
  const auto root = scratch("library");
  const auto dreams = root / "DREAMS";
  std::filesystem::create_directories(dreams);
  const auto other = root / "OTHER";
  std::filesystem::create_directories(other);
  CHECK(!findDreams(std::nullopt, root / "FANTASY", root / "PREFS").has_value());
  CHECK(findDreams(other, root / "FANTASY", root / "PREFS") == std::optional<std::filesystem::path>(other));
  std::ofstream(dreams / "PD.EXE", std::ios::binary).put('x');
  CHECK(findDreams(std::nullopt, root / "FANTASY", root / "PREFS") == std::optional<std::filesystem::path>(dreams));
  const Library none;
  CHECK(none.empty() && !none.has(GameId::Fantasies) && !none.has(GameId::Dreams));
  std::filesystem::remove_all(root);
}

// Pinball Dreams 2 is a release of its own: it is found only where its own folder holds PD2.EXE, never made out of Pinball
// Dreams' files, and Pinball Dreams stays as it is beside it.
TEST(library_finds_dreams_2_only_by_its_own_folder) {
  const auto root = scratch("library2");
  const auto prefs = root / "PREFS";
  std::filesystem::create_directories(prefs / "DREAMS");
  // 1993's Pinball Dreams alone
  std::ofstream(prefs / "DREAMS" / "PD.EXE", std::ios::binary).put('x');
  CHECK(findDreams(std::nullopt, {}, prefs).has_value());
  CHECK(!findDreams2({}, prefs).has_value());
  // Deluxe's Pinball Dreams (DREAMS1 imported as DREAMS) without DREAMS2: the same
  std::filesystem::create_directories(prefs / "DREAMS");
  std::ofstream(prefs / "DREAMS" / "SELECT.VGA", std::ios::binary).put('x');
  CHECK(!findDreams2({}, prefs).has_value());
  // a DREAMS2 without its program is not one
  std::filesystem::create_directories(prefs / "DREAMS2");
  CHECK(!findDreams2({}, prefs).has_value());
  // with it, whether Pinball Dreams is there or not
  std::ofstream(prefs / "DREAMS2" / "PD2.EXE", std::ios::binary).put('x');
  CHECK(findDreams2({}, prefs) == std::optional<std::filesystem::path>(prefs / "DREAMS2"));
  CHECK(findDreams(std::nullopt, {}, prefs).has_value());
  std::filesystem::remove(prefs / "DREAMS" / "PD.EXE");
  CHECK(!findDreams(std::nullopt, {}, prefs).has_value());
  CHECK(findDreams2({}, prefs).has_value());
  Library only2;
  only2.dreams2 = prefs / "DREAMS2";
  CHECK(!only2.empty() && only2.has(GameId::Dreams2) && !only2.has(GameId::Dreams));
  std::filesystem::remove_all(root);
}

// (with ENCORE_DREAMS2, GOG's DREAMS2 folder) it is imported as Pinball Dreams 2, read back, and played from.
TEST(dreams_2_folder_is_imported_and_found) {
  const char* from = std::getenv("ENCORE_DREAMS2");
  if (!from) return;
  const auto root = scratch("import2");
  const ImportResult r = importGame(from, root / "PREFS");
  CHECK(r.imported && r.changed);
  CHECK(std::filesystem::exists(root / "PREFS" / "DREAMS2" / "PD2.EXE"));
  CHECK(std::filesystem::exists(root / "PREFS" / "DREAMS2" / "TBLDETHI.UND"));
  const auto found = findDreams2({}, root / "PREFS");
  CHECK(found.has_value());
  const ImportResult again = importGame(from, root / "PREFS");
  CHECK(again.imported && !again.changed);
  std::filesystem::remove_all(root);
}
