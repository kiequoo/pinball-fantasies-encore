// The long list of best scores: its places, its floor, what is chased, and its file.
#include "Test.h"
#include "core/File.h"
#include "game/ScoreList.h"

using namespace encore;

namespace {
ScoreEntry e(std::string_view score, const char* name = "ABC", const char* date = "2026-12-31") {
  return {Bcd::of(score), {static_cast<u8>(name[0]), static_cast<u8>(name[1]), static_cast<u8>(name[2])}, date};
}
ScoreList filled(int n) {  // n, n-1 ... 1 thousand (at most ten fit)
  ScoreList l;
  for (int i = n; i >= 1; --i) addScore(l, e(std::to_string(i * 1000)));
  return l;
}
}  // namespace

TEST(scorelist_keeps_order_and_puts_equal_scores_after_the_older) {
  ScoreList l;
  CHECK_EQ(addScore(l, e("500", "AAA")), 0);
  CHECK_EQ(addScore(l, e("700", "BBB")), 0);
  CHECK_EQ(addScore(l, e("500", "CCC")), 2);
  CHECK_EQ(addScore(l, e("600", "DDD")), 1);
  CHECK_EQ(l.size(), std::size_t{4});
  CHECK(l[2].name[0] == 'A' && l[3].name[0] == 'C');
  CHECK_EQ(addScore(l, e("0")), -1);
}

TEST(scorelist_keeps_ten_and_floors_at_the_tenth) {
  ScoreList l = filled(9);
  CHECK(scoreFloor(l).isZero());  // room left: any score above nought is kept
  CHECK_EQ(addScore(l, e("500")), 9);
  CHECK_EQ(l.size(), kScoreListSize);
  CHECK(scoreFloor(l) == Bcd::of("500"));
  CHECK_EQ(addScore(l, e("400")), -1);  // below the tenth: not kept
  CHECK_EQ(addScore(l, e("500")), -1);  // equal to it: the older stays
  CHECK_EQ(addScore(l, e("1500")), 8);
  CHECK_EQ(l.size(), kScoreListSize);
  CHECK(l.back().score == Bcd::of("1000"));  // the 500 fell off
}

TEST(scorelist_chase_gives_the_lowest_of_the_places_above) {
  const ScoreList l = filled(10);  // 10000 ... 1000
  const auto below = chaseScore(l, Bcd::of("100"));
  CHECK(below && below->rank == 10 && below->score == Bcd::of("1000"));
  const auto shallow = chaseScore(l, Bcd::of("100"), 5);  // (only the first five count)
  CHECK(shallow && shallow->rank == 5 && shallow->score == Bcd::of("6000"));
  const auto between = chaseScore(l, Bcd::of("5500"));
  CHECK(between && between->rank == 5 && between->score == Bcd::of("6000"));
  CHECK(!chaseScore(l, Bcd::of("10000")));  // past the top: nothing above it
  const auto equal = chaseScore(l, Bcd::of("1000"));  // level with the 10th: the 9th is the one above
  CHECK(equal && equal->rank == 9 && equal->score == Bcd::of("2000"));
}

TEST(scorelist_chase_with_fewer_than_ten) {
  const ScoreList l = filled(3);
  const auto c = chaseScore(l, Bcd::of("1500"));
  CHECK(c && c->rank == 2);
  CHECK(!chaseScore(l, Bcd::of("3000")));
  CHECK(!chaseScore(ScoreList{}, Bcd::of("1")));
}

TEST(scorebook_text_round_trips_and_keeps_the_lists_apart) {
  ScoreBook b;
  addScore(b.list(0, false), e("123456", "RDX"));
  addScore(b.list(0, true), e("999", "A B", ""));
  addScore(b.list(7, false), e("42", "ZZZ"));
  const ScoreBook r = ScoreBook::fromText(b.toText());
  CHECK(r.list(0, false) == b.list(0, false));
  CHECK(r.list(0, true) == b.list(0, true));
  CHECK(r.list(7, false) == b.list(7, false));
  CHECK(r.list(0, true)[0].name[1] == ' ' && r.list(0, true)[0].date.empty());
  CHECK(r.list(1, false).empty());
}

TEST(scorebook_passes_over_what_it_cannot_read) {
  const ScoreBook r = ScoreBook::fromText("# a note\n9 PC 000000000001 \"ABC\" -\n1 PC 12 \"ABC\" -\nnonsense\n2 PC 000000000007 \"ABC\" 2026-01-02\r\n");
  CHECK(r.list(1, false).size() == 1 && r.list(1, false)[0].date == "2026-01-02");
  CHECK(r.list(0, false).empty());
}

TEST(scorebook_first_run_begins_with_the_four_of_each_table) {
  const auto dir = std::filesystem::temp_directory_path() / "encore-scorelist-test";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  Config config = Config::defaults();
  config.highScores[0][3].score = Bcd::of("5000001");
  ScoreBook b = ScoreBook::load(dir, config);
  CHECK_EQ(b.list(0, false).size(), std::size_t{4});
  CHECK_EQ(b.list(4, false).size(), std::size_t{4});
  CHECK(b.list(0, false)[3].score == Bcd::of("5000001"));
  // (the Amiga list begins with the built-in four, not with the player's own scores from the PC's file)
  CHECK_EQ(b.list(0, true).size(), std::size_t{4});
  CHECK(b.list(0, true)[3].score == Config::defaults().highScores[0][3].score);
  addScore(b.list(0, false), e("1"));
  b.save(dir);
  const ScoreBook again = ScoreBook::load(dir, config);  // the file wins over TABLEn.HI from now on
  CHECK(again.list(0, false) == b.list(0, false));
  CHECK(again.list(0, true) == b.list(0, true));
  std::filesystem::remove_all(dir);
}

TEST(a_games_scores_go_in_with_their_names_or_dashes) {
  ScoreList l = filled(3);  // 3000, 2000, 1000
  const std::vector<Bcd> scores = {Bcd::of("2500"), Bcd::of("10"), Bcd::of("0")};
  const std::vector<std::array<u8, 3>> names = {{'R', 'D', 'X'}};  // (the others typed none)
  CHECK_EQ(addGameScores(l, scores, names, "2026-12-31"), 2);  // nought is never kept
  CHECK_EQ(l.size(), std::size_t{5});
  CHECK(l[1].score == Bcd::of("2500") && l[1].name[0] == 'R' && l[1].date == "2026-12-31");
  CHECK((l[4].name == std::array<u8, 3>{'-', '-', '-'}));
}
