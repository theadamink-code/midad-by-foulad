#include "LibraryActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <ScriptDetector.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "fontIds.h"
#include "reading/ReadingStatsStore.h"
#include "util/BookTitleText.h"

namespace {
constexpr int kMargin = 18;
constexpr int kInset = 20;
constexpr int kRowHeight = 76;
constexpr int kCornerRadius = 12;
constexpr int kStateWidth = 62;

// A long "Title: Subtitle" reads better as the bare title than cut off mid-word.
std::string fitTitle(const GfxRenderer& renderer, const std::string& title, const int width) {
  const size_t colon = title.find(':');
  if (colon == std::string::npos || colon == 0 ||
      renderer.getTextWidth(UI_12_FONT_ID, title.c_str(), EpdFontFamily::BOLD) <= width) {
    return title;
  }
  return title.substr(0, colon);
}
}  // namespace

void LibraryActivity::onEnter() {
  Activity::onEnter();
  READING_STATS.ensureLoaded();
  {
    RenderLock lock(*this);
    library.loadIndex();
    rebuildRows();
  }
  stage = Stage::Scan;
  requestUpdate();
}

void LibraryActivity::onExit() {
  library.saveIndexIfChanged();
  rows.clear();
  library.clear();
  Activity::onExit();
}

// Callers hold the render lock: render() reads rows from its own task.
void LibraryActivity::rebuildRows() {
  const std::string selectedPath =
      selectorIndex < static_cast<int>(rows.size()) ? rows[selectorIndex].path : std::string();
  const auto& recents = RECENT_BOOKS.getBooks();
  rows.clear();
  rows.reserve(library.books().size());
  for (const LibraryBook& book : library.books()) {
    Row row;
    row.path = book.path;
    row.title = BookTitleText::foldForMenu(book.title);
    row.author = BookTitleText::foldForMenu(book.author);
    BookTitleText::splitAuthor(row.title, row.author);
    row.sortKey = BookTitleText::sortKey(row.title);
    row.recentRank = static_cast<int>(
        std::find_if(recents.begin(), recents.end(), [&book](const RecentBook& r) { return r.path == book.path; }) -
        recents.begin());
    if (const ReadingBookStats* stats = READING_STATS.findBook(book.path)) {
      row.percent = stats->completed ? 100 : std::min<int>(stats->lastProgressPercent, 100);
      row.started = true;
    }
    rows.push_back(std::move(row));
  }
  std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    return a.recentRank != b.recentRank ? a.recentRank < b.recentRank : a.sortKey < b.sortKey;
  });

  // Stay on the same book when titles arriving reorder the list, except at the top.
  if (selectorIndex > 0) {
    const auto it = std::find_if(rows.begin(), rows.end(), [&](const Row& r) { return r.path == selectedPath; });
    selectorIndex = it == rows.end() ? 0 : static_cast<int>(it - rows.begin());
  }
}

void LibraryActivity::updateLibrary() {
  if (stage == Stage::Scan) {
    RenderLock lock(*this);
    if (library.scan()) rebuildRows();
    stage = Stage::ReadTitles;
    requestUpdate();
    return;
  }
  if (library.readNextTitle()) return;
  // Redraw once at the end rather than flashing the screen for every title.
  stage = Stage::Done;
  library.saveIndexIfChanged();
  {
    RenderLock lock(*this);
    rebuildRows();
  }
  requestUpdate();
}

void LibraryActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome(HomeMenuItem::FILE_BROWSER);
    return;
  }
  const int count = static_cast<int>(rows.size());
  if (count > 0) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      const std::string path = rows[selectorIndex].path;
      onSelectBook(path);
      return;
    }
    const int page = rowsPerPage();
    // Front buttons step through the books; the side buttons turn whole pages.
    using Button = MappedInputManager::Button;
    const auto step = [this, count](const bool forward) {
      selectorIndex = forward ? ButtonNavigator::nextIndex(selectorIndex, count)
                              : ButtonNavigator::previousIndex(selectorIndex, count);
      requestUpdate();
    };
    const auto turnPage = [this, count, page, step](const bool forward) {
      const int pages = (count + page - 1) / page;
      if (pages < 2) {
        step(forward);
        return;
      }
      selectorIndex = (selectorIndex / page + (forward ? 1 : pages - 1)) % pages * page;
      requestUpdate();
    };
    buttonNavigator.onRelease({Button::Right}, [step] { step(true); });
    buttonNavigator.onRelease({Button::Left}, [step] { step(false); });
    buttonNavigator.onContinuous({Button::Right}, [step] { step(true); });
    buttonNavigator.onContinuous({Button::Left}, [step] { step(false); });
    buttonNavigator.onRelease({Button::Down}, [turnPage] { turnPage(true); });
    buttonNavigator.onRelease({Button::Up}, [turnPage] { turnPage(false); });
    buttonNavigator.onContinuous({Button::Down}, [turnPage] { turnPage(true); });
    buttonNavigator.onContinuous({Button::Up}, [turnPage] { turnPage(false); });
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenTapped(x, y) && y >= listTop()) {
      const int line = (y - listTop()) / kRowHeight;
      const int index = selectorIndex / page * page + line;
      if (line < page && index < count) {
        const std::string path = rows[index].path;
        onSelectBook(path);
        return;
      }
    }
  }
  if (stage != Stage::Done) updateLibrary();
}

int LibraryActivity::listTop() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing / 2;
}

int LibraryActivity::rowsPerPage() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return std::max(1, (renderer.getScreenHeight() - metrics.buttonHintsHeight - listTop()) / kRowHeight);
}

// One line of text, ellipsized to the width and right-aligned under an RTL interface.
void LibraryActivity::drawLabel(const int fontId, const int x, const int width, const int y, const std::string& text,
                                const bool black, const bool bold) const {
  // Arabic titles use a real bold face, set on the same baseline as the Latin one.
  const bool arabicTitle = bold && ScriptDetector::containsArabic(text.c_str());
  const int font = !arabicTitle ? fontId : fontId == UI_12_FONT_ID ? TAJAWAL_BOLD_12_FONT_ID : TAJAWAL_BOLD_18_FONT_ID;
  const auto style = bold && !arabicTitle ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int top = y + renderer.getFontAscenderSize(fontId) - renderer.getFontAscenderSize(font);
  const std::string line = renderer.truncatedText(font, text.c_str(), width, style);
  const int left = I18N.isRtl() ? x + width - renderer.getTextWidth(font, line.c_str(), style) : x;
  renderer.drawText(font, left, top, line.c_str(), black, style);
}

void LibraryActivity::drawRow(const Row& row, const int y, const bool selected) const {
  const bool black = !selected;
  const int x = kMargin + kInset;
  const int width = renderer.getScreenWidth() - 2 * x;
  if (selected) {
    renderer.fillRoundedRect(kMargin, y + 2, renderer.getScreenWidth() - 2 * kMargin, kRowHeight - 4, kCornerRadius,
                             Color::Black);
  } else {
    renderer.drawLine(x, y + kRowHeight - 1, x + width, y + kRowHeight - 1, true);
  }

  const bool rtl = I18N.isRtl();
  int titleWidth = width;
  if (row.started) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", row.percent);
    const char* state = row.percent >= 100 ? tr(STR_DONE) : percent;
    const int stateWidth = renderer.getTextWidth(UI_10_FONT_ID, state);
    renderer.drawText(UI_10_FONT_ID, rtl ? x : x + width - stateWidth, y + 13, state, black);
    titleWidth -= std::max(stateWidth + 12, kStateWidth);
  }
  drawLabel(UI_12_FONT_ID, rtl ? x + width - titleWidth : x, titleWidth, y + (row.author.empty() ? 23 : 9),
            fitTitle(renderer, row.title, titleWidth), black, true);
  if (!row.author.empty()) drawLabel(UI_10_FONT_ID, x, width, y + 41, row.author, black, false);
}

void LibraryActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int count = static_cast<int>(rows.size());
  const int page = rowsPerPage();
  const int first = selectorIndex / page * page;

  char position[16] = "";
  if (count > page) snprintf(position, sizeof(position), "%d / %d", first / page + 1, (count + page - 1) / page);
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_ALL_BOOKS), position);

  if (rows.empty()) {
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2 - 20,
                              stage == Stage::Scan ? tr(STR_LOADING) : tr(STR_NO_BOOKS_ON_CARD));
  }
  for (int i = first; i < std::min(first + page, count); i++) {
    drawRow(rows[i], listTop() + (i - first) * kRowHeight, i == selectorIndex);
  }

  const auto hints = mappedInput.mapLabels(tr(STR_BACK), rows.empty() ? "" : tr(STR_OPEN), tr(STR_DIR_UP),
                                           tr(STR_DIR_DOWN), /*rtlSwap=*/false);
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}
