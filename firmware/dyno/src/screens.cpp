#include "screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fonts.h"
#include "lgfx/utility/lgfx_qrcode.h"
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
#define MENU_TOP 37
#define MENU_GAP 4
#define MENU_ROWS 4
#define SETTINGS_FOOT 24
#define CARD_W 276
#define CARD_H 144
#define CARD_SPLIT 122
#define CARD_BUTTONS 54
#define CARD_EDGE 12
#define CARD_GAP 8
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

static bool isOnline(const Wifi &wifi) { return wifi.ip[0]; }
// For a moment it is in the WLAN and still has its own one open.
static bool isSetupOpen(const Wifi &wifi) { return !isOnline(wifi) && wifi.setupName[0]; }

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

static void fitted(Font &font, const char *content, int x, int y, int space, uint32_t color,
                   lgfx::textdatum_t datum = LEFT) {
  char part[40];
  snprintf(part, sizeof part - 3, "%s", content);
  int length = strlen(part);
  while (length > 0 && widthOf(font, part) > space) {
    do length--;
    while (length > 0 && ((part[length] & 0xC0) == 0x80 || part[length - 1] == ' '));
    strcpy(part + length, "...");
  }
  text(font, part, x, y, color, datum);
}

static void box(int x, int y, int w, int h, uint32_t color) { band->fillRect(x, y - top, w, h, color); }

static void line(float x0, float y0, float x1, float y1, float thick, uint32_t color) {
  float low = fminf(y0, y1) - thick - 1, high = fmaxf(y0, y1) + thick + 1;
  if (visible(low, high - low + 1)) band->drawWideLine(x0, y0 - top, x1, y1 - top, thick, color);
}

static void closeIcon(int x, int y, int r, float thick, uint32_t color) {
  line(x - r, y - r, x + r, y + r, thick, color);
  line(x + r, y - r, x - r, y + r, thick, color);
}

bool menuTapped(int width, int x, int y) { return x >= width - 2 * MENU_TOP && y < MENU_TOP; }

static void besideMenu(const char *info, uint32_t color) {
  text(info18, info, width - 42, 15, color, RIGHT);
}

static void menuSign() {
  for (int y : {8, 14, 20}) box(width - 28, y, 20, 3, WHITE);
}

static void headline(const char *title) {
  box(0, 29, width, 1, WHITE);
  text(title18, title, 8, 15, WHITE);
}

static void header(const char *title, const char *info, uint32_t color = WHITE) {
  headline(title);
  besideMenu(info, color);
  menuSign();
}

static void closable(const char *title) {
  headline(title);
  closeIcon(width - 17, 14, 6, 1.8f, WHITE);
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

// How long a run usually takes.
#define RUN_SECONDS 16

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

static const char *const SPRINTS[TARGETS] = {"0–100", "0–150", "0–200"};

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

static void readyCurve(const Session &session, bool waiting) {
  const Result &last = session.last;
  bool any = session.hasLast;
  char attempt[16];
  tryOf(attempt, sizeof attempt, sessionNext(session));
  text(name20, waiting ? "Gleich bereit" : "Bereit", 8, 15, waiting ? MUTED : WHITE);
  besideMenu(attempt, WHITE);
  menuSign();
  Chart chart = chartOf(38, 194, any ? secondsOf(last) : RUN_SECONDS, any ? last.figures.top : 240);
  grid(chart);
  gridNumbers(chart, -9);
  if (any) {
    text(label13, "Letzter Versuch", 8, 40, MUTED);
    curve(chart, last, GHOST, 1);
  }
  if (!waiting) text(label22, "Gib Vollgas", width * 2 / 3, chart.y + chart.h - 27, WHITE, CENTER);
}

static void runCurve(const Meter &meter, const Session &session) {
  const Result &now = meter.result, &last = session.last;
  float seconds = meterSeconds(meter), before = session.hasLast ? secondsOf(last) : RUN_SECONDS;
  Chart chart = chartOf(38, 194, fmaxf(seconds, before), fmaxf(now.figures.top, session.hasLast ? last.figures.top : 240));
  grid(chart);
  gridNumbers(chart, -9);
  menuSign();
  area(chart, now);
  if (session.hasLast) curve(chart, last, GHOST, 1);
  curve(chart, now, WHITE, 1.6f);
  for (int i = 0; i < TARGETS; i++) dot(chart, now.figures.sprint[i], TARGET[i], WHITE);
  char value[12];
  snprintf(value, sizeof value, "%d", (int)lroundf(meter.speed));
  text(time50, value, 10, 32, WHITE);
  text(label15, "km/h", 16 + widthOf(time50, value), 44, MUTED);
  int y = 220;
  // The two newest times, the last one on top.
  int reached = 0;
  while (reached < TARGETS && !isnan(now.figures.sprint[reached])) reached++;
  for (int i = reached > 1 ? reached - 2 : 0; i < reached; i++, y -= 22) {
    char time[12], whole[16];
    snprintf(whole, sizeof whole, "%s s", number(time, sizeof time, now.figures.sprint[i], 2));
    text(value20, whole, width - 8, y, WHITE, RIGHT);
    text(label13, SPRINTS[i], width - 16 - widthOf(value20, whole), y + 1, MUTED, RIGHT);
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
  for (int i : {TO_100, TO_200}) {
    bool faster = session.hasBefore && better(last.figures.sprint[i], before.figures.sprint[i]);
    dot(chart, last.figures.sprint[i], TARGET[i], faster ? GREEN : WHITE);
  }
  gridNumbers(chart, 10);
  int longest = isnan(last.figures.sprint[TO_200]) ? TO_150 : TO_200;
  Figure list[] = {{SPRINTS[TO_100], last.figures.sprint[TO_100], 2},
                   {SPRINTS[longest], last.figures.sprint[longest], 2},
                   {topLabel(last), last.figures.top, 0}};
  figures(list, 3, 0);
}

// The table

#define ROWS (TARGETS + 2)
#define ROW_HEIGHT 42

struct Row {
  const char *label;
  const char *unit;
  int places;
  float value;
  float other;
};

static int rowsOf(const Figures &one, const Figures &two, Row *rows) {
  static const char *const labels[] = {"0–100 km/h", "0–150 km/h", "0–200 km/h"};
  for (int i = 0; i < TARGETS; i++) rows[i] = {labels[i], "s", 2, one.sprint[i], two.sprint[i]};
  rows[TARGETS] = {"100–200 km/h", "s", 2, one.pull, two.pull};
  rows[TARGETS + 1] = {"Spitze", "km/h", 0, one.top, two.top};
  return ROWS;
}

static void row(int i, const Row &content, const char *note, uint32_t color) {
  int y = 30 + i * ROW_HEIGHT, middle = y + ROW_HEIGHT / 2;
  if (!visible(y, ROW_HEIGHT)) return;
  if (i == TO_100) box(0, y, width, ROW_HEIGHT - 1, STRONG);
  box(0, y + ROW_HEIGHT - 1, width, 1, LINE);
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
  Row rows[ROWS];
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
  Row rows[ROWS];
  int all = rowsOf(middle, spread, rows);
  for (int i = 0; i < all; i++) {
    char off[12] = "", note[14] = "";
    if (!isnan(rows[i].other)) snprintf(note, sizeof note, "±%s", number(off, sizeof off, rows[i].other, rows[i].places));
    row(i, rows[i], note, MUTED);
  }
}

// The dial

static void arc(int x, int y, int r, int thick, float share) {
  if (!visible(y - r, 2 * r)) return;
  band->fillArc(x, y - top, r, r - thick, 135, 405, TILE);
  if (share * 270 > 1) band->fillArc(x, y - top, r, r - thick, 135, 135 + share * 270, WHITE);
}

static float dialMax(float top) { return top > 290 ? 400 : 300; }

static void dial(float speed, float marker, float most) {
  int x = 112, y = 132, r = 98;
  auto angle = [&](float value) { return 135 + value / most * 270; };
  auto spoke = [&](float value, float from, float to, float thick, uint32_t color) {
    float a = angle(value) * (float)M_PI / 180;
    line(x + cosf(a) * from, y + sinf(a) * from, x + cosf(a) * to, y + sinf(a) * to, thick, color);
  };
  arc(x, y, r, 14, fminf(speed, most) / most);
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
  int y = 44 + i * 46;
  text(label13, label, width - 8, y, MUTED, RIGHT);
  text(value20, value, width - 8, y + 21, reached ? WHITE : GHOST, RIGHT);
}

static void beside(int i, const char *label, float value, int places) {
  char content[12];
  beside(i, label, number(content, sizeof content, value, places), !isnan(value));
}

static void readyDial(const Session &session, bool waiting) {
  float last = session.hasLast ? session.last.figures.top : 0;
  text(label15, waiting ? "Gleich bereit" : "Bereit", 8, 14, waiting ? MUTED : WHITE);
  menuSign();
  dial(0, last, dialMax(last));
  if (!waiting) text(label15, "Gib Vollgas", 112, 214, WHITE, CENTER);
  char attempt[8];
  snprintf(attempt, sizeof attempt, "%d/%d", sessionNext(session), TRIES);
  beside(0, "Versuch", attempt, true);
  beside(1, SPRINTS[TO_100], session.hasLast ? session.last.figures.sprint[TO_100] : NAN, 2);
  beside(2, SPRINTS[TO_200], session.hasLast ? session.last.figures.sprint[TO_200] : NAN, 2);
  beside(3, session.hasLast ? topLabel(session.last) : "Spitze", session.hasLast ? last : NAN, 0);
}

static void runDial(const Meter &meter, const Session &session) {
  float last = session.hasLast ? session.last.figures.top : 0;
  char attempt[16], seconds[12], whole[16];
  tryOf(attempt, sizeof attempt, sessionNext(session));
  text(label15, attempt, 8, 14, WHITE);
  menuSign();
  dial(meter.speed, last, dialMax(fmaxf(last, meter.result.figures.top)));
  snprintf(whole, sizeof whole, "%s s", number(seconds, sizeof seconds, meterSeconds(meter), 1));
  text(value20, whole, 112, 214, WHITE, CENTER);
  for (int i = 0; i < TARGETS; i++) beside(i + 1, SPRINTS[i], meter.result.figures.sprint[i], 2);
}

// Updates

static void floating(int x, int y, int w, int h, int r, uint32_t color) {
  if (!visible(y - 4, h + 8)) return;
  band->fillSmoothRoundRect(x - 4, y - 4 - top, w + 8, h + 8, r + 4, BLACK);
  band->fillSmoothRoundRect(x, y - top, w, h, r, color);
}

static void drawLooking(uint32_t now) {
  int x = width / 2 - 100, y = height - 54, middle = y + 17;
  floating(x, y, 200, 34, 17, TILE);
  float from = now % 1200 * 360 / 1200.0f;
  if (visible(middle - 8, 17)) band->fillArc(x + 20, middle - top, 8, 5, from, from + 270, WHITE);
  text(label15, "Sucht nach Updates", x + 38, middle, WHITE);
}

static void dim() {
  uint16_t *pixels = (uint16_t *)band->getBuffer();
  for (int i = 0; i < width * BAND; i++) {
    // The band holds its pixels with their bytes swapped.
    uint16_t pixel = __builtin_bswap16(pixels[i]);
    pixels[i] = __builtin_bswap16((pixel >> 2 & 0x39E7) + (pixel >> 3 & 0x18E3));
  }
}

static int cardButtonsTop(int height) { return (height + CARD_H) / 2 - CARD_EDGE - CARD_BUTTONS; }

Tile cardTile(int width, int height, int x, int y) {
  int left = (width - CARD_W) / 2;
  if (x < left || x >= left + CARD_W) return Tile::None;
  if (y < cardButtonsTop(height) - CARD_GAP / 2 || y >= (height + CARD_H) / 2) return Tile::None;
  return x < left + CARD_SPLIT ? Tile::Later : Tile::Update;
}

static void cardButton(int x, int w, uint32_t color, Font &font, const char *label, uint32_t ink) {
  int y = cardButtonsTop(height);
  if (visible(y, CARD_BUTTONS)) band->fillSmoothRoundRect(x, y - top, w, CARD_BUTTONS, 8, color);
  text(font, label, x + w / 2, y + CARD_BUTTONS / 2, ink, CENTER);
}

static void drawCard(const Offer &offer) {
  const int left = (width - CARD_W) / 2, y = (height - CARD_H) / 2, around = CARD_EDGE + CARD_GAP / 2;
  char title[32], more[40];
  snprintf(title, sizeof title, offer.missed ? "Update fehlgeschlagen" : "Update %s", offer.version);
  snprintf(more, sizeof more, offer.missed ? "Version %s nochmal laden?" : "Dauert etwa eine Minute", offer.version);
  dim();
  floating(left, y, CARD_W, CARD_H, 12, TILE);
  text(name20, title, width / 2, y + 27, WHITE, CENTER);
  text(label15, more, width / 2, y + 53, MUTED, CENTER);
  cardButton(left + CARD_EDGE, CARD_SPLIT - around, STRONG, label15, "Später", WHITE);
  cardButton(left + CARD_SPLIT + CARD_GAP / 2, CARD_W - CARD_SPLIT - around, YELLOW, name20,
             offer.missed ? "Nochmal" : "Installieren", INK);
}

static void drawOver(const View &view) {
  if (view.offer.looking) drawLooking(view.now);
  if (view.offer.asks) drawCard(view.offer);
}

static void drawUpdate(int progress) {
  char content[8];
  snprintf(content, sizeof content, "%d %%", progress);
  text(label22, "Update", width / 2, height / 2 - 24, TEXT, CENTER);
  text(time34, content, width / 2, height / 2 + 16, WHITE, CENTER);
}

// The menu

struct Menu {
  Tile rows[MENU_ROWS];
  int count;
  int height;
};

static int rowHeight(int all, int rows) { return (all - MENU_TOP - TILE_GAP - (rows - 1) * MENU_GAP) / rows; }

static Menu menuOf(const Session &session, bool running, int height) {
  if (running) return {{Tile::Cancel, Tile::Close}, 2, rowHeight(height, 2)};
  Menu menu = {{Tile::Style}, 1, rowHeight(height, MENU_ROWS)};
  if (session.number) menu.rows[menu.count++] = Tile::Discard;
  if (session.count) menu.rows[menu.count++] = Tile::Clear;
  menu.rows[menu.count++] = Tile::Settings;
  return menu;
}

Tile menuTile(const Session &session, bool running, int width, int height, int x, int y) {
  if (y < MENU_TOP) return menuTapped(width, x, y) ? Tile::Close : Tile::None;
  Menu menu = menuOf(session, running, height);
  int row = (y - MENU_TOP) / (menu.height + MENU_GAP);
  return row < menu.count ? menu.rows[row] : Tile::None;
}

static void curveIcon(int x, int y, int r, int thick) {
  box(x - r, y - r + 2, thick, 2 * r - 2, WHITE);
  box(x - r, y + r - thick, 2 * r, thick, WHITE);
  band->fillArc(x + r - 2, y + r / 2 - top, r * 1.45f, r * 1.45f - thick - 1, 180, 270, WHITE);
}

static void dialIcon(int x, int y, int r, int thick) {
  band->fillArc(x, y + 3 - top, r, r - thick - 1, 150, 390, WHITE);
  line(x, y + 4, x + r * 0.37f, y - r * 0.21f, thick * 0.6f, WHITE);
}

static void discardIcon(int x, int y) {
  box(x - 9, y - 8, 18, 2, WHITE);
  box(x - 3, y - 11, 6, 3, WHITE);
  box(x - 7, y + 9, 14, 2, WHITE);
  for (int side : {-7, 5}) box(x + side, y - 4, 2, 14, WHITE);
  for (int side : {-2, 1}) box(x + side, y - 3, 1, 10, WHITE);
}

static void clearIcon(int x, int y) {
  box(x - 9, y - 1, 19, 3, WHITE);
  box(x - 1, y - 9, 3, 19, WHITE);
}

static void settingsIcon(int x, int y) {
  int knobs[] = {4, -5, 2};
  for (int i = 0; i < 3; i++) {
    int middle = y - 8 + i * 8;
    box(x - 11, middle, 23, 2, WHITE);
    band->fillSmoothCircle(x + knobs[i], middle - top, 4, TILE);
    band->fillSmoothCircle(x + knobs[i], middle - top, 3, WHITE);
  }
}

static void menuRow(Tile tile, const View &view, int y) {
  const int x = 32;
  const char *label = "";
  char value[8] = "";
  bool curved = view.style == Style::Curve;
  switch (tile) {
    case Tile::Style:
      label = "Darstellung";
      snprintf(value, sizeof value, curved ? "Kurve" : "Tacho");
      curved ? curveIcon(x, y, 11, 2) : dialIcon(x, y, 12, 2);
      break;
    case Tile::Discard:
      label = "Versuch verwerfen";
      snprintf(value, sizeof value, "%d/%d", view.session->number, TRIES);
      discardIcon(x, y);
      break;
    case Tile::Clear:
      label = "Neue Messreihe";
      clearIcon(x, y);
      break;
    case Tile::Settings:
      label = "Einstellungen";
      settingsIcon(x, y);
      break;
    case Tile::Cancel:
      label = "Messung abbrechen";
      closeIcon(x, y, 8, 2, RED);
      break;
    case Tile::Close:
      label = "Weiter messen";
      band->fillTriangle(x - 6, y - 9 - top, x - 6, y + 9 - top, x + 9, y - top, WHITE);
      break;
    default:
      break;
  }
  text(name20, label, 60, y, WHITE);
  text(label15, value, width - 18, y, MUTED, RIGHT);
}

static void drawMenu(const View &view) {
  bool running = view.page == Page::RunMenu;
  closable(running ? "MESSUNG LÄUFT" : "MENÜ");
  Menu menu = menuOf(*view.session, running, height);
  for (int i = 0; i < menu.count; i++) {
    int y = MENU_TOP + i * (menu.height + MENU_GAP);
    if (!visible(y, menu.height)) continue;
    band->fillRoundRect(TILE_GAP, y - top, width - 2 * TILE_GAP, menu.height, 6, TILE);
    menuRow(menu.rows[i], view, y + menu.height / 2);
  }
}

// The settings

static int tileWidth(int all) { return (all - 4 * TILE_GAP) / 3; }
static int tileHeight(int all) { return (all - SETTINGS_FOOT - 3 * TILE_GAP) / 2; }

Tile settingsTile(int width, int height, int x, int y) {
  if (y >= height - SETTINGS_FOOT) return Tile::Update;
  int column = x * 3 / width;
  if (y >= (height - SETTINGS_FOOT) / 2) return column == 2 ? Tile::Close : Tile::Network;
  return column == 0 ? Tile::Style : column == 1 ? Tile::Brightness : Tile::Turn;
}

static void turnIcon(int x, int y) {
  y -= top;
  band->fillArc(x, y, 18, 13, -45, 225, WHITE);
  band->fillTriangle(x + 2, y - 19, x + 18, y - 17, x + 12, y - 3, WHITE);
}

static void wifiIcon(int x, int y, uint32_t color) {
  for (int r : {9, 17, 25}) band->fillArc(x, y + 12 - top, r, r - 4, 225, 315, color);
  band->fillSmoothCircle(x, y + 11 - top, 2, color);
}

static void drawSettings(const View &view) {
  int w = tileWidth(width), h = tileHeight(height), wide = 2 * w + TILE_GAP;
  char brightness[8];
  snprintf(brightness, sizeof brightness, "%d %%", view.brightness);
  if (visible(TILE_GAP, h)) {
    static const char *const labels[] = {"Darstellung", "Helligkeit", "Ausrichtung"};
    int sign = TILE_GAP + h / 2 - 12;
    for (int i = 0; i < 3; i++) {
      int x = TILE_GAP + i * (w + TILE_GAP), middle = x + w / 2;
      band->fillRoundRect(x, TILE_GAP - top, w, h, 6, TILE);
      text(label13, labels[i], middle, TILE_GAP + h - 18, MUTED, CENTER);
      if (i == 0) view.style == Style::Curve ? curveIcon(middle, sign, 18, 3) : dialIcon(middle, sign, 19, 3);
      if (i == 1) text(label22, brightness, middle, sign, WHITE, CENTER);
      if (i == 2) turnIcon(middle, sign);
    }
  }
  int y = 2 * TILE_GAP + h;
  if (visible(y, h)) {
    bool online = isOnline(view.wifi), joining = !online && !isSetupOpen(view.wifi) && view.wifi.ssid[0];
    int left = TILE_GAP + wide / 2, right = 2 * TILE_GAP + wide + w / 2, sign = y + h / 2 - 12, label = y + h - 18;
    band->fillRoundRect(TILE_GAP, y - top, wide, h, 6, TILE);
    wifiIcon(left, sign, online ? WHITE : GHOST);
    text(label13, online ? view.wifi.ip : joining ? "Verbinde" : "WLAN einrichten", left, label,
         online || joining ? MUTED : WHITE, CENTER);
    band->fillRoundRect(2 * TILE_GAP + wide, y - top, w, h, 6, WHITE);
    closeIcon(right, sign, 11, 2.5f, INK);
    text(label13, "Fertig", right, label, INK, CENTER);
  }
  int foot = height - SETTINGS_FOOT / 2 - 1;
  const Offer &offer = view.offer;
  if (!offer.version[0]) return text(label15, view.version, width / 2, foot, MUTED, CENTER);
  char content[40];
  snprintf(content, sizeof content, offer.missed ? "Update fehlgeschlagen. Nochmal?" : "Update %s installieren",
           offer.version);
  text(label15, content, width / 2, foot, YELLOW, CENTER);
}

// The WLAN

#define QR_SIZE 165
// Enough for 78 letters.
#define QR_VERSION_MAX 4
#define QR_CELLS_MAX (17 + 4 * QR_VERSION_MAX)

static void drawCode(const char *content, int x, int y) {
  static char shown[80];
  static uint8_t modules[(QR_CELLS_MAX * QR_CELLS_MAX + 7) / 8];
  static QRCode code;
  if (!visible(y, QR_SIZE)) return;
  if (strcmp(shown, content) != 0) {
    snprintf(shown, sizeof shown, "%s", content);
    int version = 1;
    while (version < QR_VERSION_MAX && lgfx_qrcode_initText(&code, modules, version, ECC_LOW, shown) != 0) version++;
  }
  int cell = QR_SIZE / (code.size + 3), edge = (QR_SIZE - code.size * cell) / 2;
  band->fillRoundRect(x, y - top, QR_SIZE, QR_SIZE, 6, WHITE);
  for (int row = 0; row < code.size; row++) {
    for (int column = 0; column < code.size; column++) {
      if (!lgfx_qrcode_getModule(&code, column, row)) continue;
      box(x + edge + column * cell, y + edge + row * cell, cell, cell, BLACK);
    }
  }
}

static void checkIcon(int x, int y) {
  line(x - 16, y, x - 5, y + 13, 3.2f, GREEN);
  line(x - 5, y + 13, x + 18, y - 13, 3.2f, GREEN);
}

// An iPhone that has scanned the code joins the WLAN, but does not open the page by itself.
static void drawGuest(const Wifi &wifi) {
  checkIcon(width / 2, 74);
  text(name20, "Handy verbunden", width / 2, 118, WHITE, CENTER);
  text(label15, "Öffne jetzt den Browser", width / 2, 150, MUTED, CENTER);
  text(label22, wifi.setupAddress, width / 2, 182, WHITE, CENTER);
}

static void drawNetwork(const Wifi &wifi) {
  bool online = isOnline(wifi), open = isSetupOpen(wifi);
  closable(open ? "WLAN EINRICHTEN" : "WLAN");
  if (open && wifi.guest) return drawGuest(wifi);
  if (!online && !open) {
    text(label15, "Verbinde mit", width / 2, 118, MUTED, CENTER);
    fitted(name20, wifi.ssid, width / 2, 144, width - 16, WHITE, CENTER);
    return;
  }
  char content[80];
  if (online) snprintf(content, sizeof content, "http://%s", wifi.ip);
  else snprintf(content, sizeof content, "WIFI:T:WPA;S:%s;P:%s;;", wifi.setupName, wifi.setupPassword);
  drawCode(content, 8, 39);
  text(label15, "Mit dem Handy scannen", 8, 222, TEXT);
  int x = 8 + QR_SIZE + 12, space = width - 8 - x;
  text(label13, "WLAN", x, 50, MUTED);
  fitted(online ? label15 : label13, online ? wifi.ssid : wifi.setupName, x, 69, space, WHITE);
  if (open) {
    text(label13, "Kennwort", x, 100, MUTED);
    text(label15, wifi.setupPassword, x, 119, WHITE);
  }
  text(label13, "Adresse", x, open ? 150 : 100, MUTED);
  text(label15, open ? wifi.setupAddress : wifi.ip, x, open ? 169 : 119, WHITE);
  if (open && wifi.ssid[0]) {
    fitted(label13, wifi.ssid, x, 191, space, YELLOW);
    text(label13, "antwortet nicht", x, 207, YELLOW);
  }
}

// The logo, when the board starts and while nobody is there

// Four bits per pixel, white on black, straight out of the flash.
static void bitmap(const uint8_t *bits, int x, int y, int w, int h) {
  for (int row = 0; row < h; row++) {
    if (!visible(y + row, 1)) continue;
    const uint8_t *line = bits + row * ((w + 1) / 2);
    for (int column = 0; column < w; column++) {
      int level = column & 1 ? line[column / 2] & 15 : line[column / 2] >> 4;
      if (level) band->drawPixel(x + column, y + row - top, lgfx::color888(level * 17, level * 17, level * 17));
    }
  }
}

// Full throttle, top speed for a moment, then the roller runs out.
static float sweep(uint32_t since) {
  float seconds = since % (SWEEP_MS + 1000) / 1000.0f;
  if (seconds < 5) return (1 - expf(-seconds / 1.3f)) / (1 - expf(-5 / 1.3f));
  float out = fminf(fmaxf(seconds - 6, 0) / 2, 1);
  return 1 - out * out * (3 - 2 * out);
}

static void drawLogo(uint32_t since, bool looking) {
  int x = width / 2, y = 94;
  arc(x, y, 72, 10, sweep(since));
  bitmap(logo_dyno, x - LOGO_DYNO_W / 2, y - 45, LOGO_DYNO_W, LOGO_DYNO_H);
  if (!looking) bitmap(logo_name, x - LOGO_NAME_W / 2, y + 71, LOGO_NAME_W, LOGO_NAME_H);
}

void screensDraw(lgfx::LGFX_Sprite &into, int from, const View &view) {
  band = &into;
  top = from;
  width = view.width;
  height = view.height;
  into.fillScreen(BLACK);
  const Offer &offer = view.offer;
  if (offer.progress >= 0) return drawUpdate(offer.progress);
  bool curved = view.style == Style::Curve;
  // A run starts from a standstill only.
  bool waiting = offer.looking || view.meter->motion == Motion::Rolling;
  switch (view.page) {
    case Page::Ready:
      curved ? readyCurve(*view.session, waiting) : readyDial(*view.session, waiting);
      return drawOver(view);
    case Page::Running:
      return curved ? runCurve(*view.meter, *view.session) : runDial(*view.meter, *view.session);
    case Page::Result:
      if (view.sheet == Sheet::Curve) return resultCurve(*view.session);
      if (view.sheet == Sheet::Table) return resultTable(*view.session);
      return resultMiddle(*view.session);
    case Page::Menu:
    case Page::RunMenu:
      return drawMenu(view);
    case Page::Settings:
      return drawSettings(view);
    case Page::Network:
      return drawNetwork(view.wifi);
    case Page::Idle:
    case Page::Start:
      drawLogo(view.logo, offer.looking);
      return drawOver(view);
  }
}
