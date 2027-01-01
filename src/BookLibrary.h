#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct LibraryBook {
  std::string path;
  std::string title;  // filename until the book's own title has been read
  std::string author;
  uint32_t size = 0;
  bool titleRead = false;
  bool readFailed = false;  // not saved as read, so the next visit tries again
};

// Every book on the SD card with its real title and author.
//
// Titles are read out of each book once and kept in an index file, so opening the
// Books screen costs one small read plus a directory walk.
class BookLibrary {
 public:
  // Fills the list from the index alone; false when there is none yet.
  bool loadIndex();
  // Walks the card and reconciles the list with it. True if anything changed.
  bool scan();
  // Reads one more title. False when every book has one.
  bool readNextTitle();
  void saveIndexIfChanged();
  void clear();

  const std::vector<LibraryBook>& books() const { return books_; }

 private:
  static constexpr size_t MAX_BOOKS = 200;
  static constexpr size_t MAX_DIRS = 192;
  static constexpr size_t MAX_TEXT = 120;  // stored bytes of a title or author

  std::vector<LibraryBook> books_;
  bool indexStale_ = false;
};
