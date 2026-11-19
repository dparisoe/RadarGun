// OLED stand-in for the simulator: lays text out on a 21x8 character grid that
// mirrors the 128x64 panel (6x8 px per size-1 character). Size-4 digits are drawn
// as 3-row block glyphs, size-2 text is spaced out to its real width.
#pragma once
#include <string>
#include <cstdio>
#define SSD1306_SWITCHCAPVCC 2
#define SSD1306_WHITE 1

struct Adafruit_SSD1306 {
  static constexpr int kCols = 21, kRows = 8;
  std::string cell[kRows][kCols];
  int size = 1, cx = 0, cy = 0;

  Adafruit_SSD1306(int, int, TwoWire*, int) { clearDisplay(); }
  bool begin(int, int) { return true; }
  void clearDisplay() { for (auto& r : cell) for (auto& c : r) c = " "; }
  void setTextSize(int s) { size = s; }
  void setTextColor(int) {}
  void setCursor(int x, int y) { cx = x; cy = y; }
  void display() {}

  void put(int col, int row, const char* s) {
    if (row >= 0 && row < kRows && col >= 0 && col < kCols) cell[row][col] = s;
  }
  static const char* const* big(char c) {
    static const char* const g[11][3] = {
      {"█▀█", "█ █", "█▄█"}, {" ▀█", "  █", "  █"}, {"▀▀█", "█▀▀", "█▄▄"},
      {"▀▀█", " ▀█", "▄▄█"}, {"█ █", "▀▀█", "  █"}, {"█▀▀", "▀▀█", "▄▄█"},
      {"█▀▀", "█▀█", "█▄█"}, {"▀▀█", "  █", "  █"}, {"█▀█", "█▀█", "█▄█"},
      {"█▀█", "▀▀█", "▄▄█"}, {"   ", "   ", " ▄ "}};
    if (c >= '0' && c <= '9') return g[c - '0'];
    if (c == '.') return g[10];
    return nullptr;
  }
  // Copy one UTF-8 glyph row ("█▀█") into three cells.
  void putGlyphRow(int col, int row, const char* s) {
    for (int k = 0; k < 3 && *s; ++k) {
      int len = ((unsigned char)*s < 0x80) ? 1 : 3;
      put(col + k, row, std::string(s, len).c_str());
      s += len;
    }
  }
  void print(const char* s) {
    const int row = (cy + 2) / 8;
    for (; *s; ++s) {
      const int col = cx / 6;
      if (size >= 4) {
        if (const char* const* g = big(*s)) for (int r = 0; r < 3; ++r) putGlyphRow(col, row + r, g[r]);
        else { char b[2] = {*s, 0}; put(col + 1, row + 1, b); }
      } else {
        char b[2] = {*s, 0};
        put(col, row, b);
      }
      cx += 6 * size;
    }
  }
  template <class... A> void printf(const char* f, A... a) { char b[128]; snprintf(b, sizeof b, f, a...); print(b); }
};
