# Daily Fortune — spec (v0.1, English)

Source design: the "เซียมซี X4 Pro" canvas (screens 1–4). v0.1 is English-only because
the official CrossPoint UI fonts have no Thai glyphs; Thai comes in a later version.

## Entry
- Home menu item **Daily Fortune**, just above Settings, in the list-style homes
  (Classic, Lyra, Lyra Extended, RoundedRaff). The cover-grid home has fixed tabs and
  does not show it in v0.1.
- Back from any Daily Fortune screen returns to Home with Daily Fortune selected.

## Screens
1. **Start** — header "Daily Fortune", crystal ball, "Make a wish", two lines of help,
   big button "Reveal today's fortune" (or "See today's fortune" once drawn),
   "or press Next on the side", footer "100 sticks - not drawn yet today".
2. **Revealing** — bigger ball with an extra ring of rays, sparkles grow, three frames of
   ~0.55 s with fast (partial) refresh, three dots show the frame. Any key or tap skips.
   Back returns to Start without drawing.
3. **Result** — header "Your Fortune", "Stick", big number, "of 100",
   "Today's focus" (or "Take care with" for a caution stick) and five chips
   Work · Money · Love · Health · Travel with today's one filled black, then the verse
   between two rules (first two lines bold), button "Done".
4. Sleep screen with today's stick — **not in v0.1** (planned).

## Input (X4 Pro: touch + Prev/Next, X3/X4: buttons)
| | Start | Revealing | Result |
|---|---|---|---|
| Tap / Confirm / Next | reveal (or show today's) | skip to result | back to Home |
| Back | Home | back to Start | Home |

## Once a day
- When the clock is trustworthy (`trustedtime::trustedNow() > 0`), the first draw of the
  day is saved to `/.crosspoint/fortune.json` as `{"day": YYYYMMDD, "no": N}`; later that
  day Start offers "See today's fortune" and shows the same stick.
- When the date is unknown (no RTC/NTP yet), drawing is allowed any time.

## Data
- `/fortune/sticks.json` on the SD card replaces the built-in set (max 160 KB). A broken
  file falls back to the built-in set; an empty one shows "No fortunes found".
- Built-in: the English 100-stick set (`data/sticks-100-en.json`, ~26 KB in flash).
- Format:
  ```json
  {"name": "...", "source": "...", "count": 100,
   "topics": ["Work", "Money", "Love", "Health", "Travel"],
   "sticks": [{"no": 1, "focus": "Travel", "focusType": "good", "verse": "line 1\nline 2\n..."}]}
  ```
  `focus` must be one of `topics`; `focusType` is `good` or `caution`.
- Random pick: `esp_random()` (hardware RNG).

## Look
- Only black, white and two dithered grays (e-ink). Fonts are the firmware's UI fonts;
  the stick number is the built-in Noto Sans 18 scaled 3x.
