#include "screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fonts.h"
#include "logo.h"

// VLW holds eight bits per pixel, fonts.h four: the glyphs are unpacked as the font reads them.
struct FontData : lgfx::DataWrapper {
  const uint8_t *bytes = nullptr;
  uint32_t head = 0;
  uint32_t at = 0;

  void set(const uint8_t *from) {
    bytes = from;
    head = 24 + 28 * (from[0] << 24 | from[1] << 16 | from[2] << 8 | from[3]);
  }
  int read(uint8_t *into, uint32_t length) override {
    for (uint32_t i = 0; i < length; i++, at++) {
      if (at < head) {
        into[i] = bytes[at];
      } else {
        uint32_t pixel = at - head;
        uint8_t pair = bytes[head + pixel / 2];
        into[i] = (pixel & 1 ? pair & 15 : pair >> 4) * 17;
      }
    }
    return length;
  }
  void skip(int32_t offset) override { at += offset; }
  bool seek(uint32_t offset) override {
    at = offset;
    return true;
  }
  void close() override {}
  int32_t tell() override { return at; }
};

struct Font {
  FontData data;
  lgfx::VLWfont font;
  void load(const uint8_t *bytes) {
    data.set(bytes);
    font.loadFont(&data);
  }
};

static Font title18, info18, name20, label13, label15, label22, value20, time34, time50, time60;
static lgfx::LGFX_Sprite *band;
static int top;
static int width;
static int height;

constexpr uint32_t WHITE = 0xFFFFFF, BLACK = 0, INK = 0x171717, TEXT = 0xE5E5E5, MUTED = 0xA1A1A1, LINE = 0x292929,
                   STRONG = 0x404040, RED = 0xFB2C36, GREEN = 0x00C951, YELLOW = 0xFDC700, TILE = 0x2C2C2C,
                   GHOST = 0x5A5A5A, AREA = 0x1E1E1E, AXIS = 0x606060;
constexpr auto LEFT = lgfx::middle_left, CENTER = lgfx::middle_center, RIGHT = lgfx::middle_right;

#define TILE_GAP 6
#define MENU_FOOT 24
#define FIGURES_TOP 188
#define FIGURES_HEIGHT 46

#define LOAD(name) name.load(font_##name)

void screensBegin() {
  LOAD(title18);
  LOAD(info18);
  LOAD(name20);
  LOAD(label13);
  LOAD(label15);
  LOAD(label22);
  LOAD(value20);
  LOAD(time34);
  LOAD(time50);
  LOAD(time60);
}

static bool visible(int y, int h) { return y < top + BAND && y + h > top; }

static void text(Font &font, const char *content, int x, int y, uint32_t color, lgfx::textdatum_t datum = LEFT) {
  if (!visible(y - 36, 72)) return;
  band->setFont(&font.font);
  band->setTextColor(color);
  band->setTextDatum(datum);
  band->drawString(content, x, y - top);
}

static int widthOf(Font &font, const char *content) {
  band->setFont(&font.font);
  return band->textWidth(content);
}

static void box(int x, int y, int w, int h, uint32_t color) { band->fillRect(x, y - top, w, h, color); }

static void line(float x0, float y0, float x1, float y1, float thick, uint32_t color) {
  float low = fminf(y0, y1) - thick - 1, high = fmaxf(y0, y1) + thick + 1;
  if (visible(low, high - low + 1)) band->drawWideLine(x0, y0 - top, x1, y1 - top, thick, color);
}

static void header(const char *title, const char *info, uint32_t color = WHITE) {
  if (!visible(0, 30)) return;
  box(0, 29, width, 1, WHITE);
  text(title18, title, 8, 15, WHITE);
  text(info18, info, width - 8, 15, color, RIGHT);
}

static const char *number(char *into, size_t size, float value, int places) {
  if (isnan(value)) return strcpy(into, "–");
  snprintf(into, size, "%.*f", places, value);
  if (char *point = strchr(into, '.')) *point = ',';
  return into;
}

static void tryOf(char *into, size_t size, int count) { snprintf(into, size, "Versuch %d/%d", count, TRIES); }

// The curve

struct Chart {
  int x, y, w, h;
  float seconds, speed;
  int column(float at) const { return x + lroundf(fminf(at / seconds, 1) * w); }
  float row(float value) const { return y + h - value / speed * h; }
};

static Chart chartOf(int y, int h, float seconds, float speed) {
  Chart chart = {8, y, width - 16, h, fmaxf(ceilf(seconds / 2) * 2, 6), fmaxf(ceilf(speed * 1.08f / 40) * 40, 120)};
  return chart;
}

static int gridOf(const Chart &chart) { return chart.speed > 160 ? 100 : 50; }

static void grid(const Chart &chart) {
  for (int value = gridOf(chart); value < chart.speed; value += gridOf(chart)) {
    int y = lroundf(chart.row(value));
    if (!visible(y, 1)) continue;
    for (int x = chart.x; x < chart.x + chart.w; x += 6) box(x, y, 3, 1, STRONG);
  }
  box(chart.x, chart.y + chart.h, chart.w, 1, AXIS);
}

static void gridNumbers(const Chart &chart, int offset) {
  for (int value = gridOf(chart); value < chart.speed; value += gridOf(chart)) {
    char content[8];
    snprintf(content, sizeof content, "%d", value);
    text(label13, content, chart.x + chart.w - 2, lroundf(chart.row(value)) + offset, MUTED, RIGHT);
  }
}

static void area(const Chart &chart, const Result &result) {
  int last = chart.column(secondsOf(result)), foot = chart.y + chart.h;
  if (!visible(chart.y, chart.h)) return;
  for (int x = chart.x; x <= last; x++) {
    int y = lroundf(chart.row(speedAt(result, (x - chart.x) * chart.seconds / chart.w)));
    if (y < top + BAND) box(x, y, 1, foot - y, AREA);
  }
}

static void curve(const Chart &chart, const Result &result, uint32_t color, float thick) {
  if (result.points < 2 || !visible(chart.y - 3, chart.h + 6)) return;
  int last = chart.column(secondsOf(result));
  auto at = [&](int x) { return chart.row(speedAt(result, (x - chart.x) * chart.seconds / chart.w)); };
  float before = at(chart.x);
  for (int x = chart.x; x < last; x += 2) {
    int next = x + 2 > last ? last : x + 2;
    float y = at(next);
    line(x, before, next, y, thick, color);
    before = y;
  }
}

static void dot(const Chart &chart, float seconds, float speed, uint32_t color) {
  int x = chart.column(seconds), y = lroundf(chart.row(speed));
  if (isnan(seconds) || !visible(y - 5, 11)) return;
  band->fillSmoothCircle(x, y - top, 4, BLACK);
  band->fillSmoothCircle(x, y - top, 3, color);
}

struct Figure {
  const char *label;
  float value;
  int places;
};

// The figure in white is the one that counts.
static void figures(const Figure *list, int count, int strong) {
  if (!visible(FIGURES_TOP, FIGURES_HEIGHT)) return;
  int w = (width - (count + 1) * TILE_GAP) / count;
  for (int i = 0; i < count; i++) {
    int x = TILE_GAP + i * (w + TILE_GAP);
    bool lit = i == strong;
    char value[12];
    number(value, sizeof value, list[i].value, list[i].places);
    band->fillRoundRect(x, FIGURES_TOP - top, w, FIGURES_HEIGHT, 5, lit ? WHITE : TILE);
    text(label13, list[i].label, x + w / 2, FIGURES_TOP + 13, lit ? INK : MUTED, CENTER);
    text(value20, value, x + w / 2, FIGURES_TOP + FIGURES_HEIGHT - 17, lit ? INK : WHITE, CENTER);
  }
}

static bool better(float value, float before) { return !isnan(value) && !isnan(before) && value < before; }

// Whoever lifts too early has not found out how fast the car can go.
static const char *topLabel(const Result &result) { return result.verdict == Verdict::Counts ? "Spitze" : "Erreicht"; }

static void readyCurve(const Session &session) {
  const Result &last = session.last;
  bool any = session.hasLast;
  char attempt[16];
  tryOf(attempt, sizeof attempt, sessionNext(session));
  text(name20, "Bereit", 8, 16, WHITE);
  text(info18, attempt, width - 8, 16, WHITE, RIGHT);
  Chart chart = chartOf(38, 194, any ? secondsOf(last) : 12, any ? last.figures.top : 240);
  grid(chart);
  gridNumbers(chart, -9);
  if (any) {
    text(label13, "Letzter Versuch", 8, 40, MUTED);
    curve(chart, last, GHOST, 1);
  }
  text(label22, "Gib Vollgas", width * 2 / 3, 205, WHITE, CENTER);
}

static void runCurve(const Meter &meter, const Session &session) {
  const Result &now = meter.result, &last = session.last;
  float seconds = meterSeconds(meter), before = session.hasLast ? secondsOf(last) : 12;
  // Beyond the last run the time grows in steps, so that the curve does not shrink all the time.
  if (seconds > before) before = ceilf(seconds / 4) * 4;
  Chart chart = chartOf(38, 194, before, fmaxf(now.figures.top, session.hasLast ? last.figures.top : 240));
  grid(chart);
  gridNumbers(chart, -9);
  area(chart, now);
  if (session.hasLast) curve(chart, last, GHOST, 1);
  curve(chart, now, WHITE, 1.6f);
  for (int i = 0; i < TARGETS; i++) dot(chart, now.figures.sprint[i], TARGET[i], WHITE);
  char value[12];
  snprintf(value, sizeof value, "%d", (int)lroundf(meter.speed));
  text(time50, value, 10, 32, WHITE);
  text(label15, "km/h", 16 + widthOf(time50, value), 44, MUTED);
  static const char *const labels[] = {"0–50", "0–100", "0–150", "0–200"};
  int y = 220;
  // The two newest times, the last one on top.
  int reached = 0;
  while (reached < TARGETS && !isnan(now.figures.sprint[reached])) reached++;
  for (int i = reached > 1 ? reached - 2 : 0; i < reached; i++, y -= 22) {
    char time[12], whole[16];
    snprintf(whole, sizeof whole, "%s s", number(time, sizeof time, now.figures.sprint[i], 2));
    text(value20, whole, width - 8, y, WHITE, RIGHT);
    text(label13, labels[i], width - 16 - widthOf(value20, whole), y + 1, MUTED, RIGHT);
  }
}

static void resultHeader(const Session &session) {
  char attempt[16];
  tryOf(attempt, sizeof attempt, session.number);
  if (session.number) header("ERGEBNIS", attempt);
  else header("ERGEBNIS", "Zu früh vom Gas", YELLOW);
}

static void resultCurve(const Session &session) {
  const Result &last = session.last, &before = session.before;
  resultHeader(session);
  Chart chart = chartOf(36, 140, fmaxf(secondsOf(last), session.hasBefore ? secondsOf(before) : 0),
                        fmaxf(last.figures.top, session.hasBefore ? before.figures.top : 0));
  grid(chart);
  area(chart, last);
  if (session.hasBefore) curve(chart, before, GHOST, 1);
  curve(chart, last, WHITE, 1.6f);
  for (int i : {1, 3}) {
    bool faster = session.hasBefore && better(last.figures.sprint[i], before.figures.sprint[i]);
    dot(chart, last.figures.sprint[i], TARGET[i], faster ? GREEN : WHITE);
  }
  gridNumbers(chart, 10);
  bool fast = !isnan(last.figures.sprint[3]);
  Figure list[] = {{"0–50", last.figures.sprint[0], 2},
                   {"0–100", last.figures.sprint[1], 2},
                   {fast ? "0–200" : "0–150", last.figures.sprint[fast ? 3 : 2], 2},
                   {topLabel(last), last.figures.top, 0}};
  figures(list, 4, 1);
}

// The table

struct Row {
  const char *label;
  const char *unit;
  int places;
  float value;
  float other;
};

static int rowsOf(const Figures &one, const Figures &two, Row *rows) {
  static const char *const labels[] = {"0–50 km/h", "0–100 km/h", "0–150 km/h", "0–200 km/h"};
  for (int i = 0; i < TARGETS; i++) rows[i] = {labels[i], "s", 2, one.sprint[i], two.sprint[i]};
  rows[4] = {"100–200 km/h", "s", 2, one.pull, two.pull};
  rows[5] = {"Spitze", "km/h", 0, one.top, two.top};
  return 6;
}

static void row(int i, const Row &content, const char *note, uint32_t color) {
  int y = 30 + i * 35, middle = y + 17;
  if (!visible(y, 35)) return;
  if (i == 1) box(0, y, width, 34, STRONG);
  box(0, y + 34, width, 1, LINE);
  char value[12], whole[20];
  number(value, sizeof value, content.value, content.places);
  bool reached = !isnan(content.value);
  snprintf(whole, sizeof whole, reached ? "%s %s" : "%s", value, content.unit);
  text(name20, content.label, 8, middle, WHITE);
  text(value20, whole, width - 76, middle, reached ? WHITE : GHOST, RIGHT);
  text(value20, note, width - 8, middle, color, RIGHT);
}

static void resultTable(const Session &session) {
  resultHeader(session);
  Row rows[6];
  int count = rowsOf(session.last.figures, session.before.figures, rows);
  rows[count - 1].label = topLabel(session.last);
  bool both = session.last.verdict == Verdict::Counts && session.before.verdict == Verdict::Counts;
  if (!both) rows[count - 1].other = NAN;
  for (int i = 0; i < count; i++) {
    char gap[12] = "", signedGap[14] = "";
    uint32_t color = MUTED;
    float off = rows[i].value - rows[i].other, step = rows[i].places ? 0.005f : 0.5f;
    if (session.hasBefore && !isnan(off)) {
      number(gap, sizeof gap, fabsf(off), rows[i].places);
      bool same = fabsf(off) < step, up = off > 0, speed = i == count - 1;
      snprintf(signedGap, sizeof signedGap, "%s%s", same ? "" : up ? "+" : "-", gap);
      if (!same) color = up == speed ? GREEN : RED;
    }
    row(i, rows[i], signedGap, color);
  }
}

static void resultMiddle(const Session &session) {
  char count[16];
  snprintf(count, sizeof count, "%d Versuche", session.count);
  header("MEDIAN", count);
  Figures middle, spread;
  sessionMiddle(session, middle, spread);
  Row rows[6];
  int all = rowsOf(middle, spread, rows);
  for (int i = 0; i < all; i++) {
    char off[12] = "", note[14] = "";
    if (!isnan(rows[i].other)) snprintf(note, sizeof note, "±%s", number(off, sizeof off, rows[i].other, rows[i].places));
    row(i, rows[i], note, MUTED);
  }
}

// The dial

static float dialMax(float top) { return top > 290 ? 400 : 300; }

static void dial(float speed, float marker, float most) {
  int x = 112, y = 132, r = 98;
  auto angle = [&](float value) { return 135 + value / most * 270; };
  auto spoke = [&](float value, float from, float to, float thick, uint32_t color) {
    float a = angle(value) * (float)M_PI / 180;
    line(x + cosf(a) * from, y + sinf(a) * from, x + cosf(a) * to, y + sinf(a) * to, thick, color);
  };
  if (visible(y - r, 2 * r)) {
    band->fillArc(x, y - top, r, r - 14, 135, 405, TILE);
    if (speed > 1) band->fillArc(x, y - top, r, r - 14, 135, angle(fminf(speed, most)), WHITE);
  }
  for (int value = 0; value <= most; value += 50) {
    spoke(value, r - 18, r - 24, 1, MUTED);
    // At 400 the numbers of 100 and 300 would be behind the speed.
    if (value % (most > 300 ? 200 : 100)) continue;
    float a = angle(value) * (float)M_PI / 180;
    char content[8];
    snprintf(content, sizeof content, "%d", value);
    text(label13, content, lroundf(x + cosf(a) * (r - 37)), lroundf(y + sinf(a) * (r - 36)), MUTED, CENTER);
  }
  if (marker > 0) spoke(fminf(marker, most), r + 3, r - 15, 1.6f, GREEN);
  char value[8];
  snprintf(value, sizeof value, "%d", (int)lroundf(speed));
  text(time60, value, x, 128, WHITE, CENTER);
  text(label15, "km/h", x, 164, MUTED, CENTER);
}

static void beside(int i, const char *label, const char *value, bool reached) {
  int y = 32 + i * 50;
  text(label13, label, width - 8, y, MUTED, RIGHT);
  text(value20, value, width - 8, y + 21, reached ? WHITE : GHOST, RIGHT);
}

static void beside(int i, const char *label, float value, int places) {
  char content[12];
  beside(i, label, number(content, sizeof content, value, places), !isnan(value));
}

static void readyDial(const Session &session) {
  float last = session.hasLast ? session.last.figures.top : 0;
  text(label15, "Bereit", 8, 14, WHITE);
  dial(0, last, dialMax(last));
  text(label15, "Gib Vollgas", 112, 214, WHITE, CENTER);
  char attempt[8];
  snprintf(attempt, sizeof attempt, "%d/%d", sessionNext(session), TRIES);
  beside(0, "Versuch", attempt, true);
  beside(1, "0–100", session.hasLast ? session.last.figures.sprint[1] : NAN, 2);
  beside(2, "0–200", session.hasLast ? session.last.figures.sprint[3] : NAN, 2);
  beside(3, session.hasLast ? topLabel(session.last) : "Spitze", session.hasLast ? last : NAN, 0);
}

static void runDial(const Meter &meter, const Session &session) {
  float last = session.hasLast ? session.last.figures.top : 0;
  char attempt[16], seconds[12], whole[16];
  tryOf(attempt, sizeof attempt, sessionNext(session));
  text(label15, attempt, 8, 14, WHITE);
  dial(meter.speed, last, dialMax(fmaxf(last, meter.result.figures.top)));
  snprintf(whole, sizeof whole, "%s s", number(seconds, sizeof seconds, meterSeconds(meter), 1));
  text(value20, whole, 112, 214, WHITE, CENTER);
  static const char *const labels[] = {"0–50", "0–100", "0–150", "0–200"};
  for (int i = 0; i < TARGETS; i++) beside(i, labels[i], meter.result.figures.sprint[i], 2);
}

// The menu

static int tileWidth(int all) { return (all - 3 * TILE_GAP) / 2; }
static int tileHeight(int all) { return (all - MENU_FOOT - 3 * TILE_GAP) / 2; }

Tile menuTile(int width, int height, int x, int y) {
  if (y >= height - MENU_FOOT) return Tile::None;
  bool right = x >= width / 2, below = y >= (height - MENU_FOOT) / 2;
  if (below) return right ? Tile::Close : Tile::Turn;
  return right ? Tile::Brightness : Tile::Style;
}

static void turnIcon(int x, int y) {
  y -= top;
  band->fillArc(x, y, 18, 13, -45, 225, WHITE);
  band->fillTriangle(x + 2, y - 19, x + 18, y - 17, x + 12, y - 3, WHITE);
}

static void closeIcon(int x, int y) {
  line(x - 11, y - 11, x + 11, y + 11, 2.5f, INK);
  line(x + 11, y - 11, x - 11, y + 11, 2.5f, INK);
}

static void drawMenu(const View &view) {
  int w = tileWidth(width), h = tileHeight(height);
  char brightness[8];
  snprintf(brightness, sizeof brightness, "%d %%", view.menu.brightness);
  static const char *const labels[] = {"Darstellung", "Helligkeit", "Ausrichtung", "Fertig"};
  for (int i = 0; i < 4; i++) {
    int x = TILE_GAP + i % 2 * (w + TILE_GAP), y = TILE_GAP + i / 2 * (h + TILE_GAP);
    if (!visible(y, h)) continue;
    bool close = i == 3;
    int middle = x + w / 2, sign = y + h / 2 - 10;
    band->fillRoundRect(x, y - top, w, h, 6, close ? WHITE : TILE);
    text(label15, labels[i], middle, y + h - 18, close ? INK : MUTED, CENTER);
    if (i == 0) text(time34, view.style == Style::Curve ? "Kurve" : "Tacho", middle, sign, WHITE, CENTER);
    if (i == 1) text(time34, brightness, middle, sign, WHITE, CENTER);
    if (i == 2) turnIcon(middle, sign);
    if (close) closeIcon(middle, sign);
  }
  int foot = height - MENU_FOOT / 2 - 1;
  char roller[24], size[12];
  snprintf(roller, sizeof roller, "Rolle %s mm", number(size, sizeof size, view.meter->gauge.roller, 1));
  text(label15, view.menu.version, TILE_GAP + 2, foot, MUTED);
  text(label15, roller, width - TILE_GAP - 2, foot, MUTED, RIGHT);
}

// Four bits per pixel, white on black, straight out of the flash.
void screensLogo(lgfx::LGFX_Sprite &into, int from, int width, int height) {
  int x = (width - LOGO_LANDSCAPE_W) / 2, y = (height - LOGO_LANDSCAPE_H) / 2;
  for (int row = 0; row < LOGO_LANDSCAPE_H; row++) {
    if (y + row < from || y + row >= from + BAND) continue;
    const uint8_t *line = logo_landscape + row * ((LOGO_LANDSCAPE_W + 1) / 2);
    for (int column = 0; column < LOGO_LANDSCAPE_W; column++) {
      int level = column & 1 ? line[column / 2] & 15 : line[column / 2] >> 4;
      if (level) into.drawPixel(x + column, y + row - from, lgfx::color888(level * 17, level * 17, level * 17));
    }
  }
}

void screensDraw(lgfx::LGFX_Sprite &into, int from, const View &view) {
  band = &into;
  top = from;
  width = view.width;
  height = view.height;
  into.fillScreen(BLACK);
  bool curved = view.style == Style::Curve;
  switch (view.page) {
    case Page::Ready:
      return curved ? readyCurve(*view.session) : readyDial(*view.session);
    case Page::Running:
      return curved ? runCurve(*view.meter, *view.session) : runDial(*view.meter, *view.session);
    case Page::Result:
      if (view.sheet == Sheet::Curve) return resultCurve(*view.session);
      if (view.sheet == Sheet::Table) return resultTable(*view.session);
      return resultMiddle(*view.session);
    case Page::Menu:
      return drawMenu(view);
  }
}
