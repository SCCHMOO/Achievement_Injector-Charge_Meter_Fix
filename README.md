# Achievement Injector - Charge Meter Fix

A patch for **[Achievement Injector](https://www.nexusmods.com/skyrimspecialedition/mods/126220)** by **Nicklaj** (ItsNicklaj).
All credit for Achievement Injector goes to its author. This patch contains none of its files.

## What it fixes

With Achievement Injector 1.4.x installed, the enchantment charge meters on the HUD never appear. These are the
enchanted weapon and staff bars next to the health, magicka and stamina bars.

## Why it happens

Achievement Injector keeps its popup menu (`AchievementWidget`) open for the whole session at menu depth 3, one
layer above the HUD (depth 2). Skyrim only updates the HUD charge meter when the top-most open menu has depth 2,
meaning nothing but the HUD is on screen. With the popup always sitting at depth 3, that check never passes.

## How it fixes it

`SKSE/Plugins/AchievementInjectorChargeMeterFix.dll` is a small SKSE plugin. At startup it finds the one instruction
in `AchievementInjector.dll` that sets the popup's depth and changes the value from 3 to 2 in memory. No file on disk
is changed.

- The popup still draws above the HUD. The game keeps menus of equal depth in the order they opened, and the
  popup opens after the HUD.
- The charge meter check passes again.
- It recognises the instruction by the popup's unique menu flags plus the depth store next to them, on any
  register. A recompiled Achievement Injector whose compiler only changed registers or instruction order still matches.
- If the instruction isn't found exactly once (for example, a different Achievement Injector version), it changes
  nothing and says so in its log.
- The DLL is about 9 KB, doesn't use the C runtime, and imports only from `AchievementInjector.dll`, `kernel32` and
  `shell32`. It runs once at startup and does nothing afterwards.

## Dependency on Achievement Injector

`AchievementInjectorChargeMeterFix.dll` imports `SKSEPlugin_Version` from `AchievementInjector.dll`, so Achievement
Injector's DLL is a hard load-time dependency:

- If `AchievementInjector.dll` isn't installed, the fix doesn't load at all. Windows refuses to load it, and SKSE
  logs it as `couldn't load plugin` with error 126.
- SKSE loads plugins in alphabetical order, on Windows and under Proton/Wine. `AchievementInjector.dll` therefore
  always loads before `AchievementInjectorChargeMeterFix.dll`, and the import resolves to it.

There is no ESP. The fix needs no plugin slot.

## Requirements

- SKSE64
- Achievement Injector 1.4.1 (the version this was made and tested against)

## Compatibility

| Game version | SKSE | Status |
| --- | --- | --- |
| 1.6.1170 | 2.2.8 | Tested in-game: fix applied, charge meter shows. |
| 1.7.104 | 2.3.1 | Supported, not yet tested in-game. |
| 1.5.97 | 2.0.20 | Should work, untested. |
| VR | – | Not supported (Achievement Injector doesn't support VR). |

The fix doesn't use Address Library or any game addresses. It only patches Achievement Injector's DLL, which is the
same file for every game version, so it isn't tied to a game version. For 1.7.104 with SKSE 2.3.1:

- SKSE 2.3.1's plugin rules accept the fix: it declares it finds its target by signature and uses no game
  structures. Its only new rule (for the 1.7.99+ Address Library format) applies to Address Library plugins, which
  this isn't.
- Achievement Injector 1.4.1 itself declares support for the 1.7.99+ Address Library format, so SKSE 2.3.1 loads it.
- The game functions behind the bug (the HUD charge meter update, the top-most menu lookup and the menu sort) all
  still exist in 1.7.104 according to Address Library. The cause and the fix should be the same there.

## Install

Install with your mod manager. Nothing needs to be enabled in the plugin list.

After launching the game, check
`Documents/My Games/Skyrim Special Edition/SKSE/AchievementInjectorChargeMeterFix.log`.
It should say `Fix applied.`

## Uninstall

Remove the mod. Nothing is stored in your save.

## Source

The full source is in `Source/`:

- `AchievementInjectorChargeMeterFix.c` is the plugin.
- `AchievementInjector.def` describes the one import from `AchievementInjector.dll`.
- `AchievementInjectorChargeMeterFix.rc` holds the version info shown in the DLL's file properties.
- `build.sh` builds the DLL with MinGW-w64. The build is reproducible, so the same source gives a byte-identical DLL.

    ./Source/build.sh
