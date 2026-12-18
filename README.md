# Crosspoint Daily Fortune

*Draw one fortune stick a day on your e-reader.*

![Daily Fortune screens on the Xteink X4 Pro: start, revealing, result and sleep screen](docs/screens.png)

<sub>Design for the Xteink X4 Pro (480×800, 4 grays), shown in Thai. The v0.1 firmware
shows the same screens in English; the sleep screen is planned.</sub>

An add-on for the [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
firmware. It adds **Daily Fortune** to the Home menu: make a wish, reveal today's stick
from a crystal ball, and read its verse and today's focus (Work, Money, Love, Health or
Travel).

**v0.1 — English only.** The official CrossPoint fonts have no Thai yet; a Thai version
will follow.

## What it does

- **Home → Daily Fortune** (just above Settings, in the Classic, Lyra and RoundedRaff
  homes; not in the cover-grid home yet)
- One stick a day: once the reader knows the date, the first draw of the day is kept and
  shown again until midnight. Without a known date you can draw any time.
- 100 original sticks built in. Put your own set on the SD card as
  `/fortune/sticks.json` to replace them (format in [SPEC.md](SPEC.md)).
- Tap, Confirm or Next to reveal; Back to leave.

## Install

Get the file for your device from **[Releases](https://github.com/aGe0rg3/Crosspoint-DailyFortune/releases)**:

| Device | File |
| --- | --- |
| Xteink X4 Pro | `crosspoint-<version>-x4pro.bin` |
| Xteink X3 and X4 | `crosspoint-<version>-x3-x4.bin` (not tested yet) |

Flash it at <https://crosspointreader.com/#flash-tools> → your device → **Custom .bin**,
or copy it to the SD card and use **Settings → SD Card Firmware Update**.
To go back, flash an official CrossPoint release the same way.

## How it is built

`patch/apply_fortune.py` copies the screens into a CrossPoint source tree and makes a few
anchored edits (Home menu, one enum value, one string). If CrossPoint changes one of
those places, the script stops with a clear message instead of building something broken.

```bash
git clone --recursive https://github.com/crosspoint-reader/crosspoint-reader
python3 patch/apply_fortune.py crosspoint-reader
cd crosspoint-reader && pio run -e x4pro-gh_release
```

**Actions → Build CrossPoint with Daily Fortune → Run workflow** builds both devices and
publishes a release. It also works as an entry in a combined add-on list such as
[Crosspoint-Addons](https://github.com/Menrix/Crosspoint-Addons): one line,
`aGe0rg3/Crosspoint-DailyFortune patch/apply_fortune.py`.

- `data/sticks-100-en.json`, `data/sticks-100-th.json` — the fortune sets (EN is built in)
- `tools/make_builtin.py` — turns the EN set into `patch/files/FortuneBuiltin.h`

## Credits and license

MIT, see [LICENSE](LICENSE). The fortune verses are original, written for this add-on in the
style of traditional 100-stick siam si, and are free to use and change.
Patch and build setup follow Menrix's
[Crosspoint-Dogear](https://github.com/Menrix/Crosspoint-Dogear) (MIT).
