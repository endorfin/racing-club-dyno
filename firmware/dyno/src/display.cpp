#include "display.h"

#include <LovyanGFX.hpp>

#define BANDS (240 / BAND)

class Display : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 ili;
  lgfx::Panel_ST7789 st;
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;

 public:
  void use(PanelChoice choice, bool inverted) {
    lgfx::Panel_LCD &panel = choice == PanelChoice::ILI9341 ? (lgfx::Panel_LCD &)ili : (lgfx::Panel_LCD &)st;
    auto wires = bus.config();
    wires.spi_host = HSPI_HOST;
    wires.spi_mode = 0;
    wires.spi_3wire = false;
    wires.freq_write = 40000000;
    wires.freq_read = 8000000;
    wires.dma_channel = SPI_DMA_CH_AUTO;
    wires.pin_sclk = 14;
    wires.pin_mosi = 13;
    wires.pin_miso = 12;
    wires.pin_dc = 2;
    bus.config(wires);
    panel.setBus(&bus);
    auto size = panel.config();
    size.pin_cs = 15;
    size.pin_rst = -1;
    size.panel_width = 240;
    size.panel_height = 320;
    size.invert = inverted;
    // The boards with an ILI9341 show everything turned by 180 degrees.
    size.offset_rotation = choice == PanelChoice::ILI9341 ? 2 : 0;
    size.bus_shared = false;
    panel.config(size);
    auto lamp = light.config();
    lamp.pin_bl = 21;
    lamp.freq = 12000;
    lamp.pwm_channel = 7;
    light.config(lamp);
    panel.setLight(&light);
    setPanel(&panel);
    init();
    // There is no reset line: clear what an earlier setup left in the controller.
    startWrite();
    writeCommand(0x01);
    endWrite();
    delay(150);
    init();
  }

  // An ILI9341 answers 0x04 with zeros, an ST7789 with 85 85 52 or 81 81 B3. The 9341 in 0xD3 does not come
  // over SPI: read in one go, that register is zero on both.
  bool isIli9341() {
    uint32_t id = panel()->readCommand(0x04, 0, 3), status = panel()->readCommand(0x09, 0, 3);
    ::printf("display: id %06x, status %06x\r\n", id, status);
    return (id & 0xFF) == 0 && status != 0;
  }
};

static Display lcd;
static lgfx::LGFX_Sprite band(&lcd);
static PanelChoice panel;
static uint32_t shown[BANDS];
static bool known[BANDS];

void displayBrightness(const Settings &settings) { lcd.setBrightness(settings.brightness * 255 / 100); }

void displayApply(const Settings &settings) {
  lcd.invertDisplay(settings.inverted);
  lcd.setRotation((settings.mirrored ? 5 : 3) ^ (settings.turned ? 2 : 0));
  displayBrightness(settings);
  memset(known, 0, sizeof known);
}

void displayBegin(const Settings &settings) {
  panel = settings.panel == PanelChoice::Detect ? PanelChoice::ST7789 : settings.panel;
  lcd.use(panel, settings.inverted);
  lcd.setBrightness(0);
  if (settings.panel == PanelChoice::Detect && lcd.isIli9341()) {
    panel = PanelChoice::ILI9341;
    lcd.use(panel, settings.inverted);
  }
  printf("display: %s\r\n", displayPanel());
  screensBegin();
  lcd.fillScreen(0);
  displayApply(settings);
  band.setColorDepth(16);
  if (!band.createSprite(lcd.width(), BAND)) printf("display: no memory\r\n");
  for (int top = 0; top < lcd.height(); top += BAND) {
    band.fillScreen(0);
    screensLogo(band, top, lcd.width(), lcd.height());
    band.pushSprite(0, top);
  }
}

const char *displayPanel() { return panel == PanelChoice::ILI9341 ? "ILI9341" : "ST7789"; }
int displayWidth() { return lcd.width(); }
int displayHeight() { return lcd.height(); }

void displayRender(View &view) {
  view.width = lcd.width();
  view.height = lcd.height();
  for (int i = 0; i < BANDS; i++) {
    screensDraw(band, i * BAND, view);
    const uint32_t *pixels = (const uint32_t *)band.getBuffer();
    uint32_t hash = 2166136261u;
    for (int p = 0; p < view.width * BAND / 2; p++) hash = (hash ^ pixels[p]) * 16777619u;
    if (known[i] && hash == shown[i]) continue;
    band.pushSprite(0, i * BAND);
    shown[i] = hash;
    known[i] = true;
  }
}
