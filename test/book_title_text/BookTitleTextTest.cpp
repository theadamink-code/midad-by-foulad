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

TEST(BookTitleText, SplitAuthorMovesTheAuthorOutOfTheTitle) {
  const auto split = [](std::string title, std::string author) {
    BookTitleText::splitAuthor(title, author);
    return title + "|" + author;
  };
  EXPECT_EQ(split("Letters from a Stoic - Seneca", ""), "Letters from a Stoic|Seneca");
  EXPECT_EQ(split("Letters – Part One – Seneca", ""), "Letters – Part One|Seneca");
  EXPECT_EQ(split("المنقذ - الغزالي", ""), "المنقذ|الغزالي");
  EXPECT_EQ(split("Meditations -- Marcus Aurelius -- Penguin -- 2006", ""), "Meditations|Marcus Aurelius");
  EXPECT_EQ(split("Meditations - Marcus Aurelius", "Marcus Aurelius"), "Meditations|Marcus Aurelius");
  EXPECT_EQ(split("Rome - A History", "Mary Beard"), "Rome - A History|Mary Beard");
  EXPECT_EQ(split("al-Munqidh min al-Dalal", ""), "al-Munqidh min al-Dalal|");
  EXPECT_EQ(split("Title - ", ""), "Title - |");
}
