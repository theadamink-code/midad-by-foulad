#include <gtest/gtest.h>

#include <map>

#include "ArabicMarkLayout.h"

using ArabicShaper::GlyphBox;
using ArabicShaper::PlacedGlyph;

namespace {
constexpr uint32_t BEH = 0xFE91, LAM = 0xFEDF, ALEF = 0xFE8D;
constexpr uint32_t FATHA = 0x064E, KASRA = 0x0650, SHADDA = 0x0651, DAGGER = 0x0670;

const std::map<uint32_t, GlyphBox> kFont = {
    {BEH, {true, 0, 12, 10, 16, 12}},  // dot reaches 6px below the baseline
    {LAM, {true, 0, 8, 26, 26, 8}},   {ALEF, {true, 1, 3, 24, 24, 5}},  {FATHA, {true, 0, 9, 30, 4, 0}},
    {KASRA, {true, 0, 9, -1, 4, 0}},  {SHADDA, {true, 0, 9, 25, 7, 0}}, {DAGGER, {true, 0, 3, 30, 8, 0}},
};

std::map<uint32_t, PlacedGlyph> run(const std::vector<uint32_t>& cps) {
  std::map<uint32_t, PlacedGlyph> result;
  for (const auto& g : ArabicShaper::layoutArabicMarks(cps, 2, [](uint32_t cp) {
         const auto it = kFont.find(cp);
         return it == kFont.end() ? GlyphBox{} : it->second;
       })) {
    result[g.cp] = g;
  }
  return result;
}
}  // namespace

TEST(ArabicMarkLayout, KasraClearsTheDotBelow) { EXPECT_EQ(run({KASRA, BEH})[KASRA].top, -8); }

TEST(ArabicMarkLayout, FathaFollowsLetterHeight) {
  EXPECT_EQ(run({FATHA, BEH})[FATHA].top, 10 + 2 + 4);
  EXPECT_EQ(run({FATHA, LAM})[FATHA].top, 26 + 2 + 4);
}

TEST(ArabicMarkLayout, VowelStacksOutsideShaddaInEitherOrder) {
  for (const auto& cps : {std::vector<uint32_t>{FATHA, SHADDA, BEH}, std::vector<uint32_t>{SHADDA, FATHA, BEH}}) {
    auto r = run(cps);
    EXPECT_EQ(r[SHADDA].top, 19);
    EXPECT_EQ(r[FATHA].top, 24);
  }
}

TEST(ArabicMarkLayout, DaggerAlefStandsLeftOfFatha) {
  auto r = run({DAGGER, FATHA, BEH});
  EXPECT_EQ(r[DAGGER].x + 3 + 1, r[FATHA].x);
}

TEST(ArabicMarkLayout, MarkClearsTallNeighbour) {
  // The fatha on the narrow alef overhangs the lam beside it.
  EXPECT_GE(run({LAM, FATHA, ALEF})[FATHA].top, 26 + 2 + 4);
}

TEST(ArabicMarkLayout, MarkWithoutLetterKeepsFontPosition) { EXPECT_EQ(run({FATHA})[FATHA].top, 30); }

TEST(ArabicMarkLayout, MissingGlyphsAreSkipped) { EXPECT_EQ(run({0x06D6, 0x1234, BEH}).size(), 1u); }
