#pragma once
#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/UITheme.h"
#include "util/ButtonNavigator.h"

// Text-only home screen: the current book, the next few recent books with their
// progress, and three buttons (All books, Quran, Settings).
//
// Deliberately draws no cover art. Converting covers to screen bitmaps was the
// "Loading" popup on every visit, and a failed cover was retried after every wake
// from sleep. Everything here comes from two small JSON stores already in memory.
class HomeActivity final : public Activity {
  enum class Button { AllBooks, Quran, Settings };
  static constexpr int kButtonCount = 3;
  static constexpr int kMaxListRows = 5;

  struct Row {
    std::string path;
    std::string title;
    std::string author;
    int percent = 0;
    bool started = false;
  };

  ButtonNavigator buttonNavigator;
  std::vector<Row> rows;  // rows[0] is the current book
  int selectorIndex = 0;
  bool firstRenderDone = false;
  // A static e-ink image drifts gray over minutes; loop() schedules a full-drive
  // redraw after a few idle minutes to clear it.
  unsigned long lastIdleWhitenMs = 0;
  bool idleWhitenPending = false;
  // A Back press in another activity can bring us here while still held; its
  // release must not reopen the book.
  bool lockNextBackRelease = false;
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;

  int itemCount() const { return static_cast<int>(rows.size()) + kButtonCount; }
  int buttonIndex(Button button) const { return static_cast<int>(rows.size()) + static_cast<int>(button); }
  int buttonsTop() const;
  int visibleListRows() const;
  Rect itemRect(int index) const;
  int itemAt(int x, int y) const;
  void loadRows();
  void activate(int index);
  void openQuran();
  void drawStatusLine() const;
  void drawCurrentBook(const Rect& rect, bool selected) const;
  void drawListRow(const Row& row, const Rect& rect, bool selected) const;
  void drawLabel(int fontId, const Rect& rect, int y, const std::string& text, bool black, bool bold) const;

 public:
  explicit HomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        HomeMenuItem initialMenuItemValue = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput),
        initialMenuItem(initialMenuItemValue),
        cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
};
