#include "HomeActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <ScriptDetector.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "MidadAppSettings.h"
#include "QuranBook.h"
#include "activities/ActivityManager.h"
#include "components/themes/BaseTheme.h"
#include "fontIds.h"
#include "reading/ReadingStatsStore.h"
#include "util/BookTitleText.h"

namespace {
constexpr int kMargin = 18;
constexpr int kInset = 20;  // text inset inside the current-book panel; list rows line up with it
constexpr int kStatusHeight = 44;
constexpr int kPanelHeight = 160;
constexpr int kPanelGap = 10;
constexpr int kRowHeight = 76;
constexpr int kButtonHeight = 58;
constexpr int kButtonGap = 10;
constexpr int kBottomGap = 14;
constexpr int kCornerRadius = 12;
constexpr int kBarHeight = 10;
constexpr int kBatteryWidth = 15;
constexpr int kBatteryHeight = 12;
constexpr int kPercentWidth = 70;

// A long "Title: Subtitle" reads better as the bare title than cut off mid-word.
std::string fitTitle(const GfxRenderer& renderer, const int fontId, const std::string& title, const int width) {
  const size_t colon = title.find(':');
  if (colon == std::string::npos || colon == 0 ||
      renderer.getTextWidth(fontId, title.c_str(), EpdFontFamily::BOLD) <= width) {
    return title;
  }
  return title.substr(0, colon);
}
}  // namespace

void HomeActivity::loadRows() {
  rows.clear();
  rows.reserve(kMaxListRows + 1);
  READING_STATS.ensureLoaded();
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (static_cast<int>(rows.size()) > visibleListRows()) break;  // current book + list
    if (book.path == QuranBook::PATH) continue;                    // has its own button
    Row row;
    row.path = book.path;
    row.title = book.title.empty() ? BookTitleText::nameFromPath(book.path) : book.title;
    row.title = BookTitleText::foldForMenu(row.title);
    row.author = BookTitleText::foldForMenu(book.author);
    BookTitleText::splitAuthor(row.title, row.author);
    if (const ReadingBookStats* stats = READING_STATS.findBook(book.path)) {
      row.percent = stats->completed ? 100 : std::min<int>(stats->lastProgressPercent, 100);
      row.started = true;
    }
    rows.push_back(std::move(row));
  }
}

void HomeActivity::onEnter() {
  Activity::onEnter();

  if (RECENT_BOOKS.pruneMissing() && !RECENT_BOOKS.saveToFile()) {
    LOG_ERR("HOME", "Failed to persist pruned recent books");
  }
  loadRows();

  switch (initialMenuItem) {
    case HomeMenuItem::SETTINGS_MENU:
      selectorIndex = buttonIndex(Button::Settings);
      break;
    case HomeMenuItem::FILE_BROWSER:
      selectorIndex = buttonIndex(Button::AllBooks);
      break;
    default:
      selectorIndex = 0;
      break;
  }

  lockNextBackRelease = mappedInput.isPressed(MappedInputManager::Button::Back);
  lastIdleWhitenMs = millis();
  requestUpdate();
}

int HomeActivity::buttonsTop() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - metrics.buttonHintsHeight - kBottomGap - kButtonHeight;
}

int HomeActivity::visibleListRows() const {
  const int space = buttonsTop() - (kStatusHeight + kPanelHeight + kPanelGap);
  return std::clamp(space / kRowHeight, 0, kMaxListRows);
}

Rect HomeActivity::itemRect(const int index) const {
  const int width = renderer.getScreenWidth() - 2 * kMargin;
  const int bookCount = static_cast<int>(rows.size());
  if (index >= bookCount) {
    const int slot = I18N.isRtl() ? kButtonCount - 1 - (index - bookCount) : index - bookCount;
    const int buttonWidth = (width - (kButtonCount - 1) * kButtonGap) / kButtonCount;
    return Rect{kMargin + slot * (buttonWidth + kButtonGap), buttonsTop(), buttonWidth, kButtonHeight};
  }
  if (index == 0) return Rect{kMargin, kStatusHeight, width, kPanelHeight};
  return Rect{kMargin, kStatusHeight + kPanelHeight + kPanelGap + (index - 1) * kRowHeight, width, kRowHeight};
}

int HomeActivity::itemAt(const int x, const int y) const {
  for (int i = 0; i < itemCount(); i++) {
    const Rect r = itemRect(i);
    if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) return i;
  }
  return -1;
}

void HomeActivity::openQuran() {
  if (MIDAD_APP_SETTINGS.quranEnabled == 0) {
    MIDAD_APP_SETTINGS.quranEnabled = 1;
    MIDAD_APP_SETTINGS.saveToFile();
  }
  if (!QuranBook::ensureExtracted() && !Storage.exists(QuranBook::PATH)) {
    LOG_ERR("HOME", "Could not copy the Quran to the SD card");
    return;
  }
  activityManager.goToReader(QuranBook::PATH);
}

void HomeActivity::activate(const int index) {
  const int bookCount = static_cast<int>(rows.size());
  if (index < bookCount) {
    activityManager.goToReader(rows[index].path);
    return;
  }
  switch (static_cast<Button>(index - bookCount)) {
    case Button::AllBooks:
      activityManager.goToLibrary();
      break;
    case Button::Quran:
      openQuran();
      break;
    case Button::Settings:
      activityManager.goToSettings();
      break;
  }
}

void HomeActivity::loop() {
  constexpr unsigned long kIdleWhitenIntervalMs = 3UL * 60UL * 1000UL;
  if (millis() - lastIdleWhitenMs >= kIdleWhitenIntervalMs) {
    lastIdleWhitenMs = millis();
    idleWhitenPending = true;
    requestUpdate();
  }

  const auto moveNext = [this] {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, itemCount());
    requestUpdate();
  };
  const auto movePrevious = [this] {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, itemCount());
    requestUpdate();
  };
  buttonNavigator.onNextPress(moveNext);
  buttonNavigator.onPreviousPress(movePrevious);
  buttonNavigator.onNextContinuous(moveNext);
  buttonNavigator.onPreviousContinuous(movePrevious);

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    moveNext();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    movePrevious();
    return;
  }

  // Back goes straight to the current book, wherever the selection is.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    const bool locked = lockNextBackRelease;
    lockNextBackRelease = false;
    if (!locked && !rows.empty()) {
      activate(0);
      return;
    }
  }

  int touchX = 0;
  int touchY = 0;
  if (mappedInput.wasScreenTapped(touchX, touchY)) {
    const int index = itemAt(touchX, touchY);
    if (index >= 0) {
      selectorIndex = index;
      activate(index);
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate(selectorIndex);
  }
}

// One line of text, ellipsized to the rect and mirrored under an RTL interface.
void HomeActivity::drawLabel(const int fontId, const Rect& rect, const int y, const std::string& text, const bool black,
                             const bool bold) const {
  // Arabic titles use a real bold face, set on the same baseline as the Latin one.
  const bool arabicTitle = bold && ScriptDetector::containsArabic(text.c_str());
  const int font = !arabicTitle ? fontId : fontId == UI_12_FONT_ID ? TAJAWAL_BOLD_12_FONT_ID : TAJAWAL_BOLD_18_FONT_ID;
  const auto style = bold && !arabicTitle ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int top = y + renderer.getFontAscenderSize(fontId) - renderer.getFontAscenderSize(font);
  const std::string line = renderer.truncatedText(font, text.c_str(), rect.width, style);
  const int left = I18N.isRtl() ? rect.x + rect.width - renderer.getTextWidth(font, line.c_str(), style) : rect.x;
  renderer.drawText(font, left, top, line.c_str(), black, style);
}

void HomeActivity::drawStatusLine() const {
  const bool rtl = I18N.isRtl();
  const int width = renderer.getScreenWidth();
  const bool showPercent = SETTINGS.hideBatteryPercentage != CrossPointSettings::HIDE_BATTERY_PERCENTAGE::HIDE_ALWAYS;
  constexpr int y = 12;
  char time[9];
  if (halClock.isAvailable() &&
      halClock.formatTime(time, sizeof(time), SETTINGS.clockUtcOffsetQ, SETTINGS.clockFormat == 1)) {
    const int x = rtl ? width - kMargin - renderer.getTextWidth(SMALL_FONT_ID, time) : kMargin;
    renderer.drawText(SMALL_FONT_ID, x, y, time);
  }
  if (rtl) {
    GUI.drawBatteryLeft(renderer, Rect{kMargin, y, kBatteryWidth, kBatteryHeight}, showPercent);
  } else {
    GUI.drawBatteryRight(renderer, Rect{width - kMargin - kBatteryWidth, y, kBatteryWidth, kBatteryHeight},
                         showPercent);
  }
}

void HomeActivity::drawCurrentBook(const Rect& rect, const bool selected) const {
  const Row& book = rows[0];
  const bool black = !selected;
  if (selected) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, kCornerRadius, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, kCornerRadius, true);
  }

  const Rect text{rect.x + kInset, rect.y, rect.width - 2 * kInset, rect.height};
  drawLabel(UI_10_FONT_ID, text, rect.y + 12, tr(STR_CONTINUE_READING), black, false);
  constexpr int titleFont = LEXENDDECA_18_FONT_ID;
  const std::string title = fitTitle(renderer, titleFont, book.title, text.width);
  drawLabel(titleFont, text, rect.y + 62 - renderer.getLineHeight(titleFont) / 2, title, black, true);
  drawLabel(UI_10_FONT_ID, text, rect.y + 90, book.author, black, false);

  char percent[8];
  snprintf(percent, sizeof(percent), "%d%%", book.percent);
  const int percentWidth = renderer.getTextWidth(UI_10_FONT_ID, percent, EpdFontFamily::BOLD);
  const int barWidth = text.width - kPercentWidth;
  const int barY = rect.y + rect.height - 30;
  const bool rtl = I18N.isRtl();
  const int barX = rtl ? text.x + kPercentWidth : text.x;
  renderer.drawRect(barX, barY, barWidth, kBarHeight, black);
  const int fill = (barWidth - 4) * book.percent / 100;
  if (fill > 0) {
    renderer.fillRect(rtl ? barX + barWidth - 2 - fill : barX + 2, barY + 2, fill, kBarHeight - 4, black);
  }
  renderer.drawText(UI_10_FONT_ID, rtl ? text.x : text.x + text.width - percentWidth,
                    barY + (kBarHeight - renderer.getLineHeight(UI_10_FONT_ID)) / 2, percent, black,
                    EpdFontFamily::BOLD);
}

void HomeActivity::drawListRow(const Row& row, const Rect& rect, const bool selected) const {
  const bool black = !selected;
  const int x = rect.x + kInset;
  const int width = rect.width - 2 * kInset;
  if (selected) {
    renderer.fillRoundedRect(rect.x, rect.y + 2, rect.width, rect.height - 4, kCornerRadius, Color::Black);
  } else {
    renderer.drawLine(x, rect.y + rect.height - 1, x + width, rect.y + rect.height - 1, true);
  }

  char percent[8];
  snprintf(percent, sizeof(percent), "%d%%", row.percent);
  const char* state = !row.started ? tr(STR_BOOK_NEW) : row.percent >= 100 ? tr(STR_DONE) : percent;
  const int stateWidth = renderer.getTextWidth(UI_10_FONT_ID, state);
  const bool rtl = I18N.isRtl();
  renderer.drawText(UI_10_FONT_ID, rtl ? x : x + width - stateWidth, rect.y + 13, state, black);

  const int titleWidth = width - std::max(stateWidth, kPercentWidth - 20) - 12;
  drawLabel(UI_12_FONT_ID, Rect{rtl ? x + width - titleWidth : x, rect.y, titleWidth, rect.height}, rect.y + 9,
            fitTitle(renderer, UI_12_FONT_ID, row.title, titleWidth), black, true);
  drawLabel(UI_10_FONT_ID, Rect{x, rect.y, width, rect.height}, rect.y + 41, row.author, black, false);
}

void HomeActivity::render(RenderLock&&) {
  renderer.clearScreen();
  drawStatusLine();

  const int bookCount = static_cast<int>(rows.size());
  if (rows.empty()) {
    renderer.drawCenteredText(UI_12_FONT_ID, kStatusHeight + 120, tr(STR_NO_OPEN_BOOK), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, kStatusHeight + 160, tr(STR_START_READING));
  } else {
    drawCurrentBook(itemRect(0), selectorIndex == 0);
    for (int i = 1; i < bookCount; i++) drawListRow(rows[i], itemRect(i), selectorIndex == i);
  }

  const char* labels[kButtonCount] = {tr(STR_QURAN), tr(STR_SETTINGS_TITLE), tr(STR_ALL_BOOKS)};
  for (int i = 0; i < kButtonCount; i++) {
    const Rect r = itemRect(bookCount + i);
    const bool selected = selectorIndex == bookCount + i;
    if (selected) {
      renderer.fillRoundedRect(r.x, r.y, r.width, r.height, kCornerRadius, Color::Black);
    } else {
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 2, kCornerRadius, true);
    }
    const int labelWidth = renderer.getTextWidth(UI_12_FONT_ID, labels[i], EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, r.x + (r.width - labelWidth) / 2,
                      r.y + (r.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2, labels[i], !selected,
                      EpdFontFamily::BOLD);
  }

  const auto hints =
      mappedInput.mapLabels(rows.empty() ? "" : tr(STR_RESUME), tr(STR_OPEN), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);

  const bool fullRefresh = idleWhitenPending || (cleanInitialRefresh && !firstRenderDone);
  idleWhitenPending = false;
  firstRenderDone = true;
  renderer.displayBuffer(fullRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
