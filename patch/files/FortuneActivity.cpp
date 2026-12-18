#include "FortuneActivity.h"

#include <ArduinoJson.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <esp_random.h>
#include <time.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "FortuneBuiltin.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr const char* SET_PATH = "/fortune/sticks.json";
constexpr const char* STATE_PATH = "/.crosspoint/fortune.json";
constexpr size_t SET_CAP = 160 * 1024;   // a Thai set of 100 sticks is ~60 KB
constexpr unsigned long FRAME_MS = 550;  // three frames, partial refresh each
constexpr int FRAMES = 3;

const char* TITLE = "Daily Fortune";

std::vector<std::string> splitLines(const char* text) {
  std::vector<std::string> out;
  if (!text) return out;
  const char* start = text;
  for (const char* p = text;; ++p) {
    if (*p == '\n' || *p == '\0') {
      out.emplace_back(start, p - start);
      if (*p == '\0') break;
      start = p + 1;
    }
  }
  return out;
}

bool isCaution(const char* type) {
  if (!type) return false;
  return std::strcmp(type, "caution") == 0 || std::strcmp(type, "\xE0\xB8\xA3\xE0\xB8\xB0\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\x87") == 0;  // "ระวัง"
}
}  // namespace

// ---------------------------------------------------------------------------
// Lifecycle and input

void FortuneActivity::onEnter() {
  Activity::onEnter();
  state = State::Start;
  frame = 0;

  const int64_t now = trustedtime::trustedNow();
  if (now > 0) {
    time_t t = static_cast<time_t>(now);
    struct tm local {};
    localtime_r(&t, &local);
    todayKey = (local.tm_year + 1900L) * 10000L + (local.tm_mon + 1) * 100L + local.tm_mday;
  } else {
    todayKey = 0;  // date unknown: no once-a-day limit
  }

  if (!loadSet(0)) {
    state = State::Error;
  } else {
    loadToday();
    if (todayKey != 0 && savedDay == todayKey && savedNo >= 1 && savedNo <= stickCount) {
      loadSet(savedNo);  // fills the result so Start can offer "see it again"
    }
  }
  requestUpdate();
}

void FortuneActivity::onExit() { Activity::onExit(); }

void FortuneActivity::goBackHome() { onGoHome(HomeMenuItem::FORTUNE); }

void FortuneActivity::loop() {
  int tapX = 0;
  int tapY = 0;
  const bool tapped = mappedInput.wasScreenTapped(tapX, tapY);
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);
  const bool go = tapped || mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
                  mappedInput.wasReleased(MappedInputManager::Button::Right) ||
                  mappedInput.wasReleased(MappedInputManager::Button::PageForward);

  switch (state) {
    case State::Error:
      if (back || go) goBackHome();
      return;

    case State::Start:
      if (back) {
        goBackHome();
        return;
      }
      if (go) {
        if (stickNo > 0 && todayKey != 0 && savedDay == todayKey) {
          state = State::Result;  // already drawn today: show it again
        } else {
          state = State::Revealing;
          frame = 0;
          frameAt = millis();
        }
        requestUpdate();
      }
      return;

    case State::Revealing:
      if (back) {
        state = State::Start;
        requestUpdate();
        return;
      }
      if (go) frameAt = 0;  // skip the animation
      if (millis() - frameAt >= FRAME_MS) {
        frame++;
        frameAt = millis();
        if (frame >= FRAMES) {
          drawStick();
          state = stickNo > 0 ? State::Result : State::Error;
        }
        requestUpdate();
      }
      return;

    case State::Result:
      if (back || go) goBackHome();
      return;
  }
}

// ---------------------------------------------------------------------------
// Data

bool FortuneActivity::loadSet(int wantNo) {
  std::string raw;
  fromSdCard = Storage.exists(SET_PATH) && Storage.readFileToString("FORTUNE", SET_PATH, SET_CAP, raw);
  if (!fromSdCard) {
    LOG_INF("FORTUNE", "No %s, using the built-in set", SET_PATH);
  }

  JsonDocument doc;
  const DeserializationError err =
      fromSdCard ? deserializeJson(doc, raw) : deserializeJson(doc, FORTUNE_BUILTIN_JSON);
  raw.clear();
  raw.shrink_to_fit();
  if (err) {
    LOG_ERR("FORTUNE", "Could not read the fortune set: %s", err.c_str());
    if (fromSdCard) {  // a broken SD file: fall back to the built-in set
      fromSdCard = false;
      doc.clear();
      if (deserializeJson(doc, FORTUNE_BUILTIN_JSON)) return false;
    } else {
      return false;
    }
  }

  JsonArray sticks = doc["sticks"].as<JsonArray>();
  stickCount = static_cast<int>(sticks.size());
  if (stickCount <= 0) return false;

  topics.clear();
  for (JsonVariant t : doc["topics"].as<JsonArray>()) {
    const char* s = t.as<const char*>();
    if (s && topics.size() < 6) topics.emplace_back(s);
  }

  if (wantNo <= 0) return true;

  // Find by "no"; fall back to the position in the list.
  JsonObject pick;
  for (JsonObject s : sticks) {
    if (s["no"].as<int>() == wantNo) {
      pick = s;
      break;
    }
  }
  if (pick.isNull() && wantNo <= stickCount) pick = sticks[wantNo - 1];
  if (pick.isNull()) return false;

  stickNo = wantNo;
  focus = pick["focus"] | "";
  caution = isCaution(pick["focusType"] | "");
  verseLines = splitLines(pick["verse"] | "");
  return true;
}

void FortuneActivity::loadToday() {
  savedDay = 0;
  savedNo = 0;
  if (!Storage.exists(STATE_PATH)) return;
  std::string raw;
  if (!Storage.readFileToString("FORTUNE", STATE_PATH, 512, raw)) return;
  JsonDocument doc;
  if (deserializeJson(doc, raw)) return;
  savedDay = doc["day"] | 0L;
  savedNo = doc["no"] | 0;
}

void FortuneActivity::saveToday() const {
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"day\":%ld,\"no\":%d}", todayKey, stickNo);
  Storage.ensureDirectoryExists("/.crosspoint");
  if (!Storage.writeFile(STATE_PATH, String(buf))) {
    LOG_ERR("FORTUNE", "Could not save today's stick");
  }
}

void FortuneActivity::drawStick() {
  if (stickCount <= 0) return;
  const int no = static_cast<int>(esp_random() % static_cast<uint32_t>(stickCount)) + 1;
  if (!loadSet(no)) {
    stickNo = 0;
    return;
  }
  savedDay = todayKey;
  savedNo = no;
  saveToday();
  LOG_INF("FORTUNE", "Drew stick %d of %d", no, stickCount);
}

// ---------------------------------------------------------------------------
// Drawing helpers

void FortuneActivity::drawDisc(int cx, int cy, int radius, bool black) const {
  for (int dy = -radius; dy <= radius; ++dy) {
    const int dx = static_cast<int>(std::sqrt(static_cast<float>(radius * radius - dy * dy)));
    renderer.fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, black);
  }
}

void FortuneActivity::drawStar(int cx, int cy, int size) const {
  // Four-pointed sparkle: black star, white inside.
  for (int pass = 0; pass < 2; ++pass) {
    const int s = pass == 0 ? size : size - 6;
    if (s <= 2) break;
    const int in = std::max(2, s / 4);
    const int xs[8] = {cx, cx + in, cx + s, cx + in, cx, cx - in, cx - s, cx - in};
    const int ys[8] = {cy - s, cy - in, cy, cy + in, cy + s, cy + in, cy, cy - in};
    renderer.fillPolygon(xs, ys, 8, pass == 0);
  }
}

void FortuneActivity::drawBall(int cx, int cy, int radius, int glow) const {
  // Rays
  static constexpr int RAY_ANGLES[] = {-90, -130, -50, -165, -15, 180, 0, 155, 25};
  for (int a : RAY_ANGLES) {
    const float t = static_cast<float>(a) * 3.14159265f / 180.0f;
    const int r1 = radius + 16;
    const int r2 = radius + 32;
    renderer.drawLine(cx + static_cast<int>(r1 * std::cos(t)), cy + static_cast<int>(r1 * std::sin(t)),
                      cx + static_cast<int>(r2 * std::cos(t)), cy + static_cast<int>(r2 * std::sin(t)), 7, true);
  }
  if (glow >= 2) {
    static constexpr int GLOW_ANGLES[] = {-110, -70, -145, -35, 170, 10};
    for (int a : GLOW_ANGLES) {
      const float t = static_cast<float>(a) * 3.14159265f / 180.0f;
      const int r1 = radius + 42;
      const int r2 = radius + 52;
      renderer.drawLine(cx + static_cast<int>(r1 * std::cos(t)), cy + static_cast<int>(r1 * std::sin(t)),
                        cx + static_cast<int>(r2 * std::cos(t)), cy + static_cast<int>(r2 * std::sin(t)), 5, true);
    }
  }

  // Glass
  drawDisc(cx, cy, radius, true);
  drawDisc(cx, cy, radius - 7, false);
  renderer.drawArc(radius * 3 / 4, cx, cy, -1, -1, 6, true);  // highlight, upper left

  // Sparkles (they grow while the fortune is revealed)
  const int grow = glow >= 3 ? 6 : (glow >= 1 ? 3 : 0);
  drawStar(cx + 8, cy - 20, 20 + grow);
  drawStar(cx - 24, cy + 20, 15 + grow);
  drawStar(cx + 32, cy + 22, 15 + grow);

  // Stand
  const int topY = cy + radius - 8;
  renderer.fillRoundedRect(cx - 50, topY, 100, 24, 8, Black);
  renderer.fillRoundedRect(cx - 44, topY + 5, 88, 14, 5, DarkGray);
  renderer.fillRoundedRect(cx - 80, topY + 24, 160, 32, 12, Black);
  renderer.fillRoundedRect(cx - 74, topY + 30, 148, 20, 8, LightGray);
}

void FortuneActivity::drawBigNumber(int centerX, int baselineY, int number) const {
  char digits[8];
  snprintf(digits, sizeof(digits), "%d", number);
  constexpr int SCALE = 256 * 4;
  int total = 0;
  for (const char* p = digits; *p; ++p) {
    int32_t adv = 0;
    int top = 0;
    if (renderer.getCodepointMetrics(NOTOSANS_18_FONT_ID, static_cast<uint32_t>(*p), EpdFontFamily::BOLD, adv, top)) {
      total += static_cast<int>((adv >> 4) * SCALE / 256);
    }
  }
  int x = centerX - total / 2;
  for (const char* p = digits; *p; ++p) {
    x += renderer.drawScaledCodepoint(NOTOSANS_18_FONT_ID, static_cast<uint32_t>(*p), EpdFontFamily::BOLD, x,
                                      baselineY, SCALE);
  }
}

void FortuneActivity::drawPrimaryButton(int x, int y, int w, int h, const char* label) const {
  renderer.fillRoundedRect(x, y, w, h, 14, Black);
  const int lh = renderer.getLineHeight(UI_12_FONT_ID);
  const int tw = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x + (w - tw) / 2, y + (h - lh) / 2, label, false, EpdFontFamily::BOLD);
}

// ---------------------------------------------------------------------------
// Screens

void FortuneActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageW = renderer.getScreenWidth();
  const int pageH = renderer.getScreenHeight();
  const int side = 32;
  const int contentW = pageW - 2 * side;
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int bottom = pageH - metrics.buttonHintsHeight - metrics.verticalSpacing;
  const int line12 = renderer.getLineHeight(UI_12_FONT_ID);
  const int line10 = renderer.getLineHeight(UI_10_FONT_ID);

  const char* header = state == State::Result ? "Your Fortune" : TITLE;
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageW, metrics.headerHeight}, header);

  if (state == State::Error) {
    renderer.drawCenteredText(UI_12_FONT_ID, pageH / 2 - line12, "No fortunes found", true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, pageH / 2 + 8, "Check /fortune/sticks.json on the SD card");
    const auto labels = mappedInput.mapLabels("Back", "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  if (state == State::Start || state == State::Revealing) {
    const bool revealing = state == State::Revealing;
    const int radius = revealing ? 84 : 76;
    const int cy = top + (revealing ? 150 : 130);
    drawBall(pageW / 2, cy, radius, revealing ? frame + 1 : 0);

    int y = cy + radius + 80;
    if (revealing) {
      renderer.drawCenteredText(UI_12_FONT_ID, y, "Reading the stars...", true, EpdFontFamily::BOLD);
      y += line12 + 8;
      renderer.drawCenteredText(UI_10_FONT_ID, y, "Your fortune is on its way");
      y += line10 + 20;
      // Frame dots
      const int dotsW = 3 * 10 + 18 + 2 * 10;
      int dx = pageW / 2 - dotsW / 2;
      for (int i = 0; i < FRAMES; ++i) {
        const int w = i == frame ? 28 : 10;
        renderer.fillRoundedRect(dx, y, w, 10, 5, i == frame ? Black : LightGray);
        dx += w + 10;
      }
      renderer.drawCenteredText(UI_10_FONT_ID, bottom - line10, "Press any key to skip");
    } else {
      const bool drawnToday = stickNo > 0 && todayKey != 0 && savedDay == todayKey;
      renderer.drawCenteredText(UI_12_FONT_ID, y, "Make a wish", true, EpdFontFamily::BOLD);
      y += line12 + 8;
      renderer.drawCenteredText(UI_10_FONT_ID, y, "Think of what you want to know,");
      y += line10;
      renderer.drawCenteredText(UI_10_FONT_ID, y, "then reveal today's fortune.");

      const int btnH = 64;
      const int footY = bottom - line10;
      const int hintY = footY - line10 - 6;
      const int btnY = hintY - 10 - btnH;
      drawPrimaryButton(side, btnY, contentW, btnH, drawnToday ? "See today's fortune" : "Reveal today's fortune");
      renderer.drawCenteredText(UI_10_FONT_ID, hintY, "or press Next on the side");

      char foot[64];
      if (drawnToday) {
        snprintf(foot, sizeof(foot), "%d sticks  -  today: stick %d", stickCount, stickNo);
      } else {
        snprintf(foot, sizeof(foot), "%d sticks  -  %s", stickCount, todayKey ? "not drawn yet today" : "draw any time");
      }
      renderer.drawCenteredText(UI_10_FONT_ID, footY, foot);
    }

    const auto labels = mappedInput.mapLabels("Back", revealing ? "Skip" : "Reveal", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer(revealing ? HalDisplay::FAST_REFRESH : HalDisplay::HALF_REFRESH);
    return;
  }

  // ---- Result ----
  int y = top + 4;
  renderer.drawCenteredText(UI_10_FONT_ID, y, "Stick");
  y += line10;
  const int numberHeight = 4 * renderer.getFontAscenderSize(NOTOSANS_18_FONT_ID);  // drawn at 4x
  drawBigNumber(pageW / 2, y + numberHeight + 4, stickNo);
  y += numberHeight + 14;
  char of[32];
  snprintf(of, sizeof(of), "of %d", stickCount);
  renderer.drawCenteredText(UI_10_FONT_ID, y, of);
  y += line10 + 16;

  // Today's focus: five chips, today's one filled.
  if (!topics.empty()) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, caution ? "Take care with" : "Today's focus", true,
                              EpdFontFamily::BOLD);
    y += line10 + 8;
    const int n = static_cast<int>(topics.size());
    const int gap = 6;
    const int chipW = (contentW - gap * (n - 1)) / n;
    const int chipH = 38;
    for (int i = 0; i < n; ++i) {
      const int x = side + i * (chipW + gap);
      const bool on = topics[i] == focus;
      if (on) {
        renderer.fillRoundedRect(x, y, chipW, chipH, chipH / 2, Black);
      } else {
        renderer.drawRoundedRect(x, y, chipW, chipH, 2, chipH / 2, true);
      }
      const int tw = renderer.getTextWidth(SMALL_FONT_ID, topics[i].c_str(), on ? EpdFontFamily::BOLD
                                                                                  : EpdFontFamily::REGULAR);
      const int lh = renderer.getLineHeight(SMALL_FONT_ID);
      renderer.drawText(SMALL_FONT_ID, x + (chipW - tw) / 2, y + (chipH - lh) / 2, topics[i].c_str(), !on,
                        on ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    }
    y += chipH + 18;
  }

  // Verse between two rules
  renderer.fillRect(side, y, contentW, 2, true);
  y += 16;
  const int btnH = 56;
  const int btnY = bottom - btnH;
  const int verseBottom = btnY - 30;
  for (size_t i = 0; i < verseLines.size(); ++i) {
    const auto wrapped = renderer.wrappedText(UI_12_FONT_ID, verseLines[i].c_str(), contentW, 3);
    for (const auto& w : wrapped) {
      if (y + line12 > verseBottom) break;
      renderer.drawCenteredText(UI_12_FONT_ID, y, w.c_str(), true,
                                i < 2 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
      y += line12 + 2;
    }
    if (i == 1) y += 8;  // a little air after the opening couplet
  }
  y += 10;
  renderer.fillRect(side, std::min(y, verseBottom + 10), contentW, 2, true);

  drawPrimaryButton(side, btnY, contentW, btnH, "Done");

  const auto labels = mappedInput.mapLabels("Back", "Done", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
