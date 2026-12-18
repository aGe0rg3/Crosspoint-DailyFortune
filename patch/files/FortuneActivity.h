#pragma once
// Daily Fortune add-on: draw one fortune stick (siam si) a day.
// Screens: Start (crystal ball) -> Revealing (3 frames) -> Result.
// Data: /fortune/sticks.json on the SD card, or the built-in English set.

#include <string>
#include <vector>

#include "activities/Activity.h"

class FortuneActivity final : public Activity {
 public:
  explicit FortuneActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Fortune", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Revealing; }

 private:
  enum class State { Start, Revealing, Result, Error };

  State state = State::Start;
  int frame = 0;
  unsigned long frameAt = 0;

  // The set
  int stickCount = 0;
  std::vector<std::string> topics;
  bool fromSdCard = false;

  // Today's stick
  int stickNo = 0;
  std::string focus;
  bool caution = false;
  std::vector<std::string> verseLines;

  // Once a day (only when the clock is trustworthy)
  long todayKey = 0;   // YYYYMMDD, 0 when the date is unknown
  long savedDay = 0;
  int savedNo = 0;

  bool loadSet(int wantNo);  // wantNo 0 = only count the sticks
  void loadToday();
  void saveToday() const;
  void drawStick();
  void goBackHome();

  void drawBall(int cx, int cy, int radius, int glow) const;
  void drawStar(int cx, int cy, int size) const;
  void drawDisc(int cx, int cy, int radius, bool black) const;
  void drawBigNumber(int centerX, int baselineY, int number) const;
  void drawPrimaryButton(int x, int y, int w, int h, const char* label) const;
};
