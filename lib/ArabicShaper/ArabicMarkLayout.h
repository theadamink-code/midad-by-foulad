#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ArabicCharacter.h"

// Collision-free placement of Arabic harakat.
//
// The built-in Arabic fonts bake every mark at one fixed height above (or below)
// the baseline, because the renderer does not run OpenType GPOS. One height
// cannot suit every letter: a kasra lands on the dot of a beh, a fatha cuts into
// a lam, and marks float far above short letters. Here each mark is placed from
// the real glyph boxes instead: just clear of its own letter, of any neighbour it
// overhangs, and of the marks already placed.
//
// Pure arithmetic, no rendering: unit-tested in test/arabic_mark_layout.
namespace ArabicShaper {

struct GlyphBox {
  bool present = false;
  int left = 0;     // bearing from the cursor to the bitmap's left edge
  int width = 0;    // bitmap width
  int top = 0;      // bitmap top, pixels above the baseline
  int height = 0;   // bitmap height
  int advance = 0;  // cursor advance
};

struct PlacedGlyph {
  uint32_t cp = 0;
  int x = 0;    // bitmap left edge, relative to the start of the text
  int top = 0;  // bitmap top, pixels above the baseline
};

inline bool isBelowMark(const uint32_t cp) {
  return cp == 0x0650 || cp == 0x064D || cp == 0x0655 || cp == 0x0656 || cp == 0x065C || cp == 0x06EA || cp == 0x06ED;
}

// Stacking order from the letter outward: shadda/hamza, vowels, then everything
// else (dagger alef, maddah, waqf signs).
inline int markTier(const uint32_t cp) {
  if (cp == 0x0651 || cp == 0x0654 || cp == 0x0655) return 0;
  if ((cp >= 0x064B && cp <= 0x0650) || cp == 0x0652 || cp == 0x0656 || cp == 0x0657 || cp == 0x065E || cp == 0x06E1) {
    return 1;
  }
  return 2;
}

// cps: shaped codepoints in visual order (marks immediately before their base).
// box(cp): metrics for a codepoint; present == false when the font lacks it.
// gap: clear pixels between a letter and its first mark.
template <typename BoxFn>
std::vector<PlacedGlyph> layoutArabicMarks(const std::vector<uint32_t>& cps, const int gap, BoxFn&& box) {
  struct Ink {
    int left, right, top, bottom;
  };
  const size_t n = cps.size();
  std::vector<PlacedGlyph> out;
  out.reserve(n);
  std::vector<Ink> letters;
  std::vector<Ink> marks;
  letters.reserve(n);

  const auto inkOf = [](const int cursor, const GlyphBox& g) {
    return Ink{cursor + g.left, cursor + g.left + g.width, g.top, g.top - g.height};
  };

  // Letters first: a mark has to clear the letters on both sides of its own.
  int cursor = 0;
  for (const uint32_t cp : cps) {
    const GlyphBox g = box(cp);
    if (!g.present) continue;
    if (!isArabicDiacritic(cp)) {
      out.push_back({cp, cursor + g.left, g.top});
      if (g.width > 0 && g.height > 0) letters.push_back(inkOf(cursor, g));
    }
    cursor += g.advance;
  }

  marks.reserve(n - out.size());

  cursor = 0;
  bool haveLast = false;
  Ink last{};
  for (size_t i = 0; i < n;) {
    if (!isArabicDiacritic(cps[i])) {
      const GlyphBox g = box(cps[i]);
      if (g.present) {
        if (g.width > 0 && g.height > 0) {
          last = inkOf(cursor, g);
          haveLast = true;
        }
        cursor += g.advance;
      }
      i++;
      continue;
    }

    size_t end = i;
    while (end < n && isArabicDiacritic(cps[end])) end++;
    bool haveBase = false;
    Ink base{};
    if (end < n) {
      const GlyphBox g = box(cps[end]);
      if (g.present && g.width > 0 && g.height > 0) {
        base = inkOf(cursor, g);
        haveBase = true;
      }
    } else if (haveLast) {
      base = last;
      haveBase = true;
    }

    bool haveFatha = false;
    int fathaLeft = 0;
    for (int tier = 0; tier < 3; tier++) {
      for (size_t k = i; k < end; k++) {
        const uint32_t cp = cps[k];
        if (markTier(cp) != tier) continue;
        const GlyphBox g = box(cp);
        if (!g.present || g.width <= 0 || g.height <= 0) continue;
        if (!haveBase) {  // nothing to attach to: keep the font's own position
          out.push_back({cp, cursor + g.left, g.top});
          continue;
        }
        int x = base.left + (base.right - base.left) / 2 - g.width / 2;
        // The dagger alef stands beside the fatha it lengthens, as in the mushaf.
        if (cp == 0x0670 && haveFatha) x = fathaLeft - g.width - 1;
        const int right = x + g.width;
        const auto overlapsX = [x, right](const Ink& b) { return b.left < right + 1 && b.right > x - 1; };

        int top;
        if (isBelowMark(cp)) {
          int floor = 0;
          for (const Ink& b : letters) {
            if (overlapsX(b)) floor = std::min(floor, b.bottom);
          }
          top = floor - gap;
          for (bool moved = true; moved;) {
            moved = false;
            for (const Ink& b : marks) {
              if (overlapsX(b) && b.top > top - g.height - 1 && b.bottom < top + 1) {
                top = b.bottom - 1;
                moved = true;
              }
            }
          }
        } else {
          int ceiling = 0;
          for (const Ink& b : letters) {
            if (overlapsX(b)) ceiling = std::max(ceiling, b.top);
          }
          int bottom = ceiling + gap;
          for (bool moved = true; moved;) {
            moved = false;
            for (const Ink& b : marks) {
              if (overlapsX(b) && b.top > bottom - 1 && b.bottom < bottom + g.height + 1) {
                bottom = b.top + 1;
                moved = true;
              }
            }
          }
          top = bottom + g.height;
        }
        marks.push_back({x, right, top, top - g.height});
        out.push_back({cp, x, top});
        if (cp == 0x064E) {
          haveFatha = true;
          fathaLeft = x;
        }
      }
    }
    for (size_t k = i; k < end; k++) {
      const GlyphBox g = box(cps[k]);
      if (g.present) cursor += g.advance;
    }
    i = end;
  }
  return out;
}

}  // namespace ArabicShaper
