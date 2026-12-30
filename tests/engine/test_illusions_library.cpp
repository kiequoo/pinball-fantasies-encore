// The resource library inside Pinball Illusions' ILLUSION.EXE (data/PmaxLibrary): its directory and its packing. Needs the
// game's folder (ENCORE_ILLUSIONS, holding ILLUSION.EXE); skipped without it.
#include <cstdlib>

#include "Test.h"
#include "data/PmaxLibrary.h"

using namespace encore;

namespace {
std::optional<PmaxLibrary> library() {
  const char* d = std::getenv("ENCORE_ILLUSIONS");
  if (!d) return std::nullopt;
  return PmaxLibrary::open(d);
}
}  // namespace

TEST(illusions_library_lists_its_125_files) {
  const auto lib = library();
  if (!std::getenv("ENCORE_ILLUSIONS")) return;
  CHECK(lib.has_value());
  if (!lib) return;
  CHECK_EQ(lib->entries().size(), std::size_t{125});
  CHECK(lib->find("data\\s001\\stage.m") != nullptr);
  CHECK(lib->find("ILLUSION.386") != nullptr);
}

TEST(illusions_library_unpacks_files_that_are_what_they_should_be) {
  const auto lib = library();
  if (!lib) return;
  // five bytes, "EMPTY"
  const auto empty = lib->read("DATA\\S003\\SPECIAL\\VM_DATA.MGL");
  CHECK(empty.has_value());
  if (empty) CHECK(std::string(empty->begin(), empty->end()) == "EMPTY");
  // a ColoRIX picture, and a ProTracker module
  const auto rix = lib->read("CHOOSER\\TUBE.RIX");
  CHECK(rix.has_value());
  if (rix) CHECK(std::string(rix->begin(), rix->begin() + 4) == "RIX3");
  const auto mod = lib->read("DATA\\S001\\MUSIC2.MOD");
  CHECK(mod.has_value());
  if (mod && mod->size() > 1084) CHECK(std::string(mod->begin() + 1080, mod->begin() + 1084) == "M.K.");
  // a table's picture: 8 planes of 48 bytes by 600 rows, and its palette
  const auto stage = lib->read("DATA\\S001\\STAGE.M");
  const auto palette = lib->read("DATA\\S001\\STAGE.C");
  CHECK(stage.has_value() && stage->size() == 48u * 600u * 8u);
  CHECK(palette.has_value() && palette->size() == 768u);
}

TEST(illusions_library_unpacks_every_file_to_its_size) {
  const auto lib = library();
  if (!lib) return;
  int bad = 0;
  for (const auto& e : lib->entries()) {
    const auto data = lib->read(e.name);
    if (!data || data->size() != e.size) bad++;
  }
  CHECK_EQ(bad, 0);
}
