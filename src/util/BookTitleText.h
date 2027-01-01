#pragma once

#include <Utf8.h>

#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

// Pure text helpers for showing and sorting book titles in the menus.
// Unit-tested in test/book_title_text.
namespace BookTitleText {

// The menu fonts have no dotted transliteration letters and no ayn/hamza marks, so
// "Muwaṭṭaʾ" would show gaps. Maps those to the nearest letter they do have;
// macron vowels and everything else pass through.
inline std::string foldForMenu(const std::string& text) {
  struct Fold {
    uint16_t from;
    char to;
  };
  static constexpr Fold FOLDS[] = {
      {0x02BB, '\''}, {0x02BC, '\''}, {0x02BE, '\''}, {0x02BF, '\''}, {0x1E0C, 'D'}, {0x1E0D, 'd'}, {0x1E0E, 'D'},
      {0x1E0F, 'd'},  {0x1E24, 'H'},  {0x1E25, 'h'},  {0x1E2A, 'H'},  {0x1E2B, 'h'}, {0x1E32, 'K'}, {0x1E33, 'k'},
      {0x1E37, 'l'},  {0x1E43, 'm'},  {0x1E47, 'n'},  {0x1E5B, 'r'},  {0x1E62, 'S'}, {0x1E63, 's'}, {0x1E6C, 'T'},
      {0x1E6D, 't'},  {0x1E6E, 'T'},  {0x1E6F, 't'},  {0x1E92, 'Z'},  {0x1E93, 'z'}, {0x1E95, 'z'}, {0x1E96, 'h'},
  };
  std::string out;
  out.reserve(text.size());
  const auto* p = reinterpret_cast<const unsigned char*>(text.c_str());
  while (const uint32_t cp = utf8NextCodepoint(&p)) {
    char plain = 0;
    for (const Fold& fold : FOLDS) {
      if (fold.from == cp) plain = fold.to;
    }
    if (plain) {
      out.push_back(plain);
    } else {
      utf8AppendCodepoint(cp, out);
    }
  }
  return out;
}

// Alphabetical key: ignores case, marks around the text, and a leading article in
// English (The/A/An), transliterated Arabic (al-) or Arabic (ال).
inline std::string sortKey(const std::string& title) {
  std::string key = foldForMenu(title);
  for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  size_t start = 0;
  while (start < key.size() && (key[start] == '\'' || key[start] == '"' || key[start] == ' ' || key[start] == '(')) {
    start++;
  }
  for (const char* article : {"the ", "a ", "an ", "al-", "\xD8\xA7\xD9\x84"}) {
    const size_t len = std::strlen(article);
    if (key.size() > start + len && key.compare(start, len, article) == 0) {
      start += len;
      break;
    }
  }
  return key.substr(start);
}

// Filename without directory or extension, with underscores read as spaces.
inline std::string nameFromPath(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  const size_t start = slash == std::string::npos ? 0 : slash + 1;
  const size_t dot = path.find_last_of('.');
  std::string name = path.substr(start, (dot == std::string::npos || dot <= start ? path.size() : dot) - start);
  for (char& c : name) {
    if (c == '_') c = ' ';
  }
  return name;
}

// Some files carry "Title - Author" as the title (or only as the filename). Moves the
// author part to its own field, or drops it when the author is already known. Dashes
// without spaces around them ("al-Munqidh") are left alone.
inline void splitAuthor(std::string& title, std::string& author) {
  // "Title -- Author -- Publisher -- ..." names list the author second.
  constexpr char LIST_SEPARATOR[] = " -- ";
  const size_t listAt = title.find(LIST_SEPARATOR);
  if (listAt != std::string::npos && listAt > 0) {
    const size_t start = listAt + std::strlen(LIST_SEPARATOR);
    if (author.empty()) author = title.substr(start, title.find(LIST_SEPARATOR, start) - start);
    title.resize(listAt);
    return;
  }

  size_t at = std::string::npos;
  size_t length = 0;
  for (const char* separator : {" - ", " \xE2\x80\x93 ", " \xE2\x80\x94 "}) {
    const size_t found = title.rfind(separator);
    if (found == std::string::npos || (at != std::string::npos && found < at)) continue;
    at = found;
    length = std::strlen(separator);
  }
  if (at == std::string::npos || at == 0 || at + length >= title.size()) return;
  std::string tail = title.substr(at + length);
  if (author.empty()) {
    author = std::move(tail);
  } else if (tail != author) {
    return;
  }
  title.resize(at);
}

}  // namespace BookTitleText
