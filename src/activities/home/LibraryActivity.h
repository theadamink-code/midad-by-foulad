#pragma once

#include <string>
#include <vector>

#include "BookLibrary.h"
#include "activities/Activity.h"
#include "components/UITheme.h"
#include "util/ButtonNavigator.h"

// "All books": a plain text list of every book on the SD card, by title and author.
// Books already opened come first, most recent on top; the rest are alphabetical.
//
// The saved index is shown at once. loop() then checks the card and reads the titles
// of any new books one at a time, so the buttons stay responsive.
class LibraryActivity final : public Activity {
  enum class Stage { Scan, ReadTitles, Done };

  struct Row {
    std::string path;
    std::string title;
    std::string author;
    std::string sortKey;
    int recentRank = 0;
    int percent = 0;
    bool started = false;
  };

  ButtonNavigator buttonNavigator;
  BookLibrary library;
  std::vector<Row> rows;
  int selectorIndex = 0;
  Stage stage = Stage::Scan;

  int listTop() const;
  int rowsPerPage() const;
  void rebuildRows();
  void updateLibrary();
  void drawRow(const Row& row, int y, bool selected) const;
  void drawLabel(int fontId, int x, int width, int y, const std::string& text, bool black, bool bold) const;

 public:
  explicit LibraryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Library", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
};
