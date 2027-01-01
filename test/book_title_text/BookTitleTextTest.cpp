#include <gtest/gtest.h>

#include "BookTitleText.h"

TEST(BookTitleText, FoldsOnlyLettersTheMenuFontLacks) {
  EXPECT_EQ(BookTitleText::foldForMenu("Mālik, Muwaṭṭaʾ, Ḥadīth"), "Mālik, Muwatta', Hadīth");
  EXPECT_EQ(BookTitleText::foldForMenu("المنقذ"), "المنقذ");
}

TEST(BookTitleText, SortKeyIgnoresArticlesAndCase) {
  EXPECT_EQ(BookTitleText::sortKey("The Alchemy"), "alchemy");
  EXPECT_EQ(BookTitleText::sortKey("al-Munqidh"), "munqidh");
  EXPECT_EQ(BookTitleText::sortKey("المنقذ"), "منقذ");
  EXPECT_EQ(BookTitleText::sortKey("The "), "the ");
}

TEST(BookTitleText, NameFromPathDropsFolderAndExtension) {
  EXPECT_EQ(BookTitleText::nameFromPath("/Arabic/Kimiya_al-Saada.epub"), "Kimiya al-Saada");
  EXPECT_EQ(BookTitleText::nameFromPath("/v1.2 notes.epub"), "v1.2 notes");
}
