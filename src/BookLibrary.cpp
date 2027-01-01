#include "BookLibrary.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Serialization.h>

#include <algorithm>
#include <cstring>

#include "FouladEbooksConfig.h"
#include "QuranBook.h"
#include "RecentBooksStore.h"
#include "util/BookTitleText.h"

namespace {
constexpr char INDEX_PATH[] = "/.crosspoint/library.bin";
constexpr uint8_t INDEX_VERSION = 2;
constexpr size_t NAME_BUFFER_SIZE = 500;
constexpr uint16_t MAX_PATH_LENGTH = 600;

void writeText(HalFile& file, const std::string& text) {
  serialization::writePod(file, static_cast<uint16_t>(text.size()));
  file.write(reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

// Length-checked so a damaged index is rejected instead of driving a huge resize.
bool readText(HalFile& file, std::string& text, const uint16_t maxLength) {
  uint16_t length = 0;
  if (file.read(&length, sizeof(length)) != sizeof(length) || length > maxLength) return false;
  text.resize(length);
  return length == 0 || file.read(&text[0], length) == length;
}

// Cuts to maxBytes without splitting a UTF-8 character.
void clip(std::string& text, const size_t maxBytes) {
  if (text.size() <= maxBytes) return;
  size_t end = maxBytes;
  while (end > 0 && (static_cast<uint8_t>(text[end]) & 0xC0) == 0x80) end--;
  text.resize(end);
}

// Folders that hold system files rather than books.
bool isSystemFolder(const char* name, const std::string& path) {
  for (const char* skipped :
       {"System Volume Information", "fonts", "arabic_fonts", "dictionaries", "sleep", "XTCache", "LOST.DIR"}) {
    if (strcasecmp(name, skipped) == 0) return true;
  }
  return path == FOULAD_NEWS_DIR;
}
}  // namespace

void BookLibrary::clear() {
  books_.clear();
  indexStale_ = false;
}

bool BookLibrary::loadIndex() {
  clear();
  if (!Storage.exists(INDEX_PATH)) return false;
  HalFile file;
  if (!Storage.openFileForRead("LIB", INDEX_PATH, file)) return false;
  uint8_t version = 0;
  uint16_t count = 0;
  serialization::readPod(file, version);
  serialization::readPod(file, count);
  if (version != INDEX_VERSION || count > MAX_BOOKS) return false;
  books_.reserve(count);
  for (uint16_t i = 0; i < count; i++) {
    LibraryBook book;
    uint8_t titleRead = 0;
    if (!readText(file, book.path, MAX_PATH_LENGTH) || !readText(file, book.title, MAX_PATH_LENGTH) ||
        !readText(file, book.author, MAX_PATH_LENGTH) ||
        file.read(&book.size, sizeof(book.size)) != sizeof(book.size) || file.read(&titleRead, 1) != 1) {
      LOG_ERR("LIB", "Damaged library index, rebuilding");
      clear();
      return false;
    }
    book.titleRead = titleRead != 0;
    books_.push_back(std::move(book));
  }
  return true;
}

void BookLibrary::saveIndexIfChanged() {
  if (!indexStale_) return;
  HalFile file;
  if (!Storage.openFileForWrite("LIB", INDEX_PATH, file)) {
    LOG_ERR("LIB", "Could not write the library index");
    return;
  }
  serialization::writePod(file, INDEX_VERSION);
  serialization::writePod(file, static_cast<uint16_t>(books_.size()));
  for (const LibraryBook& book : books_) {
    writeText(file, book.path);
    writeText(file, book.title);
    writeText(file, book.author);
    serialization::writePod(file, book.size);
    serialization::writePod(file, static_cast<uint8_t>(book.titleRead && !book.readFailed));
  }
  indexStale_ = false;
}

bool BookLibrary::scan() {
  auto nameBuffer = makeUniqueNoThrow<char[]>(NAME_BUFFER_SIZE);
  if (!nameBuffer) {
    LOG_ERR("LIB", "OOM: name buffer");
    return false;
  }

  std::vector<bool> seen(books_.size(), false);
  const size_t known = books_.size();
  bool changed = false;
  std::vector<std::string> folders;
  folders.reserve(16);
  folders.emplace_back("/");
  for (size_t visited = 0; !folders.empty() && visited < MAX_DIRS; visited++) {
    const std::string folder = std::move(folders.back());
    folders.pop_back();
    auto dir = Storage.open(folder.c_str());
    if (!dir || !dir.isDirectory()) continue;
    dir.rewindDirectory();
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      entry.getName(nameBuffer.get(), NAME_BUFFER_SIZE);
      const char* name = nameBuffer.get();
      if (name[0] == '\0' || name[0] == '.') continue;
      std::string path = folder == "/" ? "/" : folder + "/";
      path += name;
      if (entry.isDirectory()) {
        if (!isSystemFolder(name, path)) folders.push_back(std::move(path));
        continue;
      }
      if (!FsHelpers::hasEpubExtension(path) && !FsHelpers::hasXtcExtension(path)) continue;
      if (path == QuranBook::PATH || path.size() > MAX_PATH_LENGTH) continue;

      const auto size = static_cast<uint32_t>(entry.fileSize());
      size_t i = 0;
      while (i < known && books_[i].path != path) i++;
      if (i < known) {
        seen[i] = true;
        if (books_[i].size == size) continue;
        // Replaced by a different file: its title has to be read again.
        books_[i].size = size;
        books_[i].titleRead = false;
        changed = true;
        continue;
      }
      if (books_.size() >= MAX_BOOKS) continue;
      LibraryBook book;
      book.title = BookTitleText::nameFromPath(path);
      book.path = std::move(path);
      book.size = size;
      books_.push_back(std::move(book));
      changed = true;
    }
  }

  for (size_t i = known; i-- > 0;) {
    if (seen[i]) continue;
    books_.erase(books_.begin() + static_cast<std::ptrdiff_t>(i));
    changed = true;
  }
  indexStale_ |= changed;
  return changed;
}

bool BookLibrary::readNextTitle() {
  const auto it = std::find_if(books_.begin(), books_.end(), [](const LibraryBook& b) { return !b.titleRead; });
  if (it == books_.end()) return false;

  std::string title;
  std::string author;
  if (FsHelpers::hasEpubExtension(it->path)) {
    it->readFailed = !Epub(it->path, "/.crosspoint").readTitleAndAuthor(title, author);
    if (it->readFailed) LOG_ERR("LIB", "Could not read the title of %s", it->path.c_str());
  }
  if (title.empty()) {
    for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
      if (recent.path == it->path) {
        title = recent.title;
        author = recent.author;
      }
    }
  }
  clip(title, MAX_TEXT);
  clip(author, MAX_TEXT);
  if (!title.empty()) it->title = std::move(title);
  // A failed retry keeps the author an earlier visit found.
  if (!author.empty() || !it->readFailed) it->author = std::move(author);
  // Marked even when the book has no usable title, so it is not reopened every visit.
  it->titleRead = true;
  indexStale_ = true;
  return true;
}
