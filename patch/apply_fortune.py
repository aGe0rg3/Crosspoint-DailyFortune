#!/usr/bin/env python3
"""Adds the Daily Fortune screen to a CrossPoint Reader source tree.

Usage: python3 apply_fortune.py <path-to-crosspoint-reader> [owner/repo]

Adds "Daily Fortune" to the Home menu (just above Settings, list-style themes) and the
FortuneActivity screens. With owner/repo, the on-device "Check for updates" asks that
GitHub repository's latest release instead of the official one.

Every change is anchored to a piece of the original code. If CrossPoint changes one of
those places, the script stops with a clear message instead of building something broken.
"""

import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILES = ("FortuneActivity.h", "FortuneActivity.cpp", "FortuneBuiltin.h")
STRINGS = {
    "english.yaml": {"STR_DAILY_FORTUNE": "Daily Fortune"},
}


def fail(msg: str) -> None:
    print(f"FORTUNE PATCH FAILED: {msg}", file=sys.stderr)
    sys.exit(1)


def replace_once(text: str, old: str, new: str, what: str) -> str:
    count = text.count(old)
    if count != 1:
        fail(f"'{what}': expected the anchor exactly once, found it {count} times. "
             f"CrossPoint probably changed this spot; the patch needs an update.")
    return text.replace(old, new, 1)


OTA_MARKER = "// Crosspoint add-ons: same CrossPoint version, newer add-on build number."
OTA_CODE = (
    '  ' + OTA_MARKER + '\n'
    '  // Add-on builds are named like "2.0.0-todo.12" or "2.0.0-dogear.3": a word after the dash,\n'
    '  // then the build number. Each add-on patch adds this check; only the first one does it.\n'
    '  {\n'
    '    const auto buildOf = [](const char* v) -> long {\n'
    '      const char* dash = strchr(v, \'-\');\n'
    '      if (dash == nullptr) return 0;\n'
    '      const char* dot = strrchr(dash, \'.\');\n'
    '      if (dot == nullptr || dot[1] < \'0\' || dot[1] > \'9\') return -1;\n'
    '      long n = 0;\n'
    '      for (const char* c = dot + 1; *c >= \'0\' && *c <= \'9\'; c++) n = n * 10 + (*c - \'0\');\n'
    '      return n;\n'
    '    };\n'
    '    const long latestBuild = buildOf(latestVersion.c_str());\n'
    '    if (latestBuild > 0) return latestBuild > buildOf(currentVersion);\n'
    '  }\n'
)


def patch_update_check(root: Path) -> None:
    """Check for Updates: a newer add-on build for the same CrossPoint version is an update too."""
    ota = root / "src" / "network" / "OtaUpdater.cpp"
    src = ota.read_text(encoding="utf-8")
    if OTA_MARKER in src:
        return  # another add-on did it already
    src = replace_once(src, '  if (strstr(currentVersion, "-rc") != nullptr) {\n',
                       OTA_CODE + '  if (strstr(currentVersion, "-rc") != nullptr) {\n', "update build number")
    ota.write_text(src, encoding="utf-8")


def main() -> None:
    if len(sys.argv) not in (2, 3):
        fail("usage: apply_fortune.py <crosspoint-reader folder> [owner/repo]")
    root = Path(sys.argv[1])
    home_dir = root / "src" / "activities" / "home"
    home_cpp = home_dir / "HomeActivity.cpp"
    home_h = home_dir / "HomeActivity.h"
    manager_h = root / "src" / "activities" / "ActivityManager.h"
    for f in (home_cpp, home_h, manager_h):
        if not f.is_file():
            fail(f"{f} not found")
    if (home_dir / "FortuneActivity.cpp").exists():
        fail("patch is already applied to this tree")

    # 1) The screens.
    for name in FILES:
        shutil.copy(HERE / "files" / name, home_dir / name)

    # 2) A Home menu item of its own.
    src = manager_h.read_text(encoding="utf-8")
    src = replace_once(src, "FILE_TRANSFER, SETTINGS_MENU };", "FILE_TRANSFER, FORTUNE, SETTINGS_MENU };",
                       "menu item enum")
    manager_h.write_text(src, encoding="utf-8")

    # 3) Menu index <-> item, with Daily Fortune just above Settings. The cover-grid home has
    #    fixed tabs, so the item is only in the list-style homes (fortuneInMenu).
    src = home_h.read_text(encoding="utf-8")
    src = replace_once(src, "  bool hasPlugins = false;\n",
                       "  bool hasPlugins = false;\n"
                       "  // Daily Fortune add-on: in the list-style homes only (the cover grid has fixed tabs).\n"
                       "  static inline bool fortuneInMenu = true;\n", "fortune flag")
    src = replace_once(src,
                       "    ++i;\n    if (item == HomeMenuItem::SETTINGS_MENU) return i;\n",
                       "    ++i;\n"
                       "    if (fortuneInMenu) {  // Daily Fortune add-on\n"
                       "      if (item == HomeMenuItem::FORTUNE) return i;\n"
                       "      ++i;\n"
                       "    }\n"
                       "    if (item == HomeMenuItem::SETTINGS_MENU) return i;\n", "item to index")
    src = replace_once(src, "    if (idx == i) return HomeMenuItem::SETTINGS_MENU;\n",
                       "    if (fortuneInMenu && idx == i++) return HomeMenuItem::FORTUNE;  // Daily Fortune add-on\n"
                       "    if (idx == i) return HomeMenuItem::SETTINGS_MENU;\n", "index to item")
    home_h.write_text(src, encoding="utf-8")

    src = home_cpp.read_text(encoding="utf-8")
    src = replace_once(src, '#include "RecentBooksStore.h"\n',
                       '#include "RecentBooksStore.h"\n#include "FortuneActivity.h"\n', "include")
    src = replace_once(src, "  int count = 4;  // File Browser, Library, File transfer, Settings\n",
                       "  int count = 4;  // File Browser, Library, File transfer, Settings\n"
                       "  if (fortuneInMenu) count++;  // Daily Fortune add-on\n", "menu count")
    src = replace_once(src,
                       "  loadRecentBooks(coverGridUi ? CoverGridHomeUi::MAX_BOOKS : metrics.homeRecentBooksCount);\n",
                       "  fortuneInMenu = !coverGridUi;  // Daily Fortune add-on\n"
                       "  loadRecentBooks(coverGridUi ? CoverGridHomeUi::MAX_BOOKS : metrics.homeRecentBooksCount);\n",
                       "menu flag")
    src = replace_once(src, "      case HomeMenuItem::SETTINGS_MENU:\n        onSettingsOpen();\n        break;\n",
                       "      case HomeMenuItem::FORTUNE:  // Daily Fortune add-on\n"
                       "        activityManager.replaceActivity(std::make_unique<FortuneActivity>(renderer, mappedInput));\n"
                       "        break;\n"
                       "      case HomeMenuItem::SETTINGS_MENU:\n        onSettingsOpen();\n        break;\n",
                       "open fortune")
    src = replace_once(src, "  if (metrics.homeContinueReadingInMenu && !recentBooks.empty()) {\n",
                       "  if (fortuneInMenu) {  // Daily Fortune add-on: just above Settings\n"
                       "    menuItems.insert(menuItems.end() - 1, tr(STR_DAILY_FORTUNE));\n"
                       "    menuIcons.insert(menuIcons.end() - 1, Recent);\n"
                       "  }\n\n"
                       "  if (metrics.homeContinueReadingInMenu && !recentBooks.empty()) {\n", "menu label")
    home_cpp.write_text(src, encoding="utf-8")

    # 4) The menu label. Other languages fall back to English.
    translations = root / "lib" / "I18n" / "translations"
    if not (translations / "english.yaml").is_file():
        fail("'translations': english.yaml not found")
    for yaml_name, extra in STRINGS.items():
        yaml_file = translations / yaml_name
        if not yaml_file.is_file():
            continue
        text = yaml_file.read_text(encoding="utf-8")
        for key, value in extra.items():
            if f"{key}:" not in text:
                text = text.rstrip("\n") + f'\n{key}: "{value}"\n'
        yaml_file.write_text(text, encoding="utf-8")

    # 5) "Check for Updates" also finds newer builds of the add-on.
    patch_update_check(root)

    # 6) On-device updates come from this repository's releases (they include the add-on).
    if len(sys.argv) == 3:
        repo = sys.argv[2].strip()
        if repo.count("/") != 1 or not all(part for part in repo.split("/")):
            fail(f"'{repo}' is not in owner/repo form")
        ota = root / "src" / "network" / "OtaUpdater.cpp"
        ota_src = replace_once(ota.read_text(encoding="utf-8"),
                               '"https://api.github.com/repos/crosspoint-reader/crosspoint-reader/releases/latest"',
                               f'"https://api.github.com/repos/{repo}/releases/latest"', "update source")
        ota.write_text(ota_src, encoding="utf-8")
    print("Daily Fortune patch applied.")


if __name__ == "__main__":
    main()
