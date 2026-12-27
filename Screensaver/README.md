# Screensaver for PS5

Covers a running game or the home menu with a moving picture or a clock when nobody has touched a controller for a while. Any input takes it
away at once. Drawn in 4K, with a settings menu and an OLED mode. No kstuff, no ShadowMount.

![Starry sky, snowfall, northern lights, fireflies, rain and embers](img/themes.jpg)

The pictures were drawn on a PC with the same code and images. The first two, the rain, the fireflies and the embers show a
part of the screen.

## Features

- Seven themes: starry sky, snowfall, northern lights, fireflies, rain, embers and a plain clock, or a different one each time
- Starts after 1 to 60 minutes without input, over a running game and in the home menu. The game carries on underneath
- Can mute the PS5 meanwhile, off by default. The sound is back with the first input
- Menu next to the game, as a card in the Control Center, with a preview
- OLED mode: at most half brightness, the clock moves every 20 seconds, completely black after 20 minutes
- Clock with 24 or 12 hours or none, brightness, exceptions for single games, off by default in video apps
- English, German, Spanish, Portuguese, French, Italian, Polish and Turkish, following the console or chosen in the menu

## Requirements

A jailbroken PS5 with an ELF loader (port 9021) or [Payload Manager](https://github.com/itsPLK/ps5-payload-manager).

| Firmware | Status |
|---|---|
| **14.40** | ✅ Tested over two games and in the home menu: all themes, muting, menu, home screen icon, about 60 pictures per second |
| Others | 🟠 Untested. It looks up what it needs and stops with a message if something is missing |

It draws with a small helper inside `SceShellUI`, the console's own interface. **Save your game before the first start.** The
helper stays loaded until the console restarts, and the next start uses it again. Do not use it together with other overlays
such as Common FPS without saving first.

Not tested yet: rest mode, several controllers on the console, real video apps and PS4 games.

## Start

Install and launch **Screensaver** in Payload Manager (see the [main README](../README.md)), or [build it](#build) and send the
file yourself: `tools\send.ps1 <PS5-IP>`

Then press any button once: it only starts after it has seen an input, so that it is sure it can be ended again. Launching it
again replaces the running copy. After a restart of the console, launch it again, or add it to Payload Manager's autoload.

Open the menu in one of these ways:

- the button in the notification at the start
- the icon in the **Media** tab of the home screen, once you have added it in the menu. It only works while the screensaver runs

## Settings

Everything is in the menu. It is stored in `/data/screensaver/settings.txt`, which you can also edit; changes there count after
a few seconds.

| In the menu | In the file | Default |
|---|---|---|
| Theme | `theme`: `stars`, `snow`, `aurora`, `fireflies`, `rain`, `embers`, `clock` or `changing` (a different one each time) | `stars` |
| Starts after | `minutes`, 0 = off | `10` |
| OLED mode | `oled`: `yes` or `no` | `no` |
| Mute the PS5 meanwhile | `mute`: `yes` or `no` | `no` |
| Also in the home menu | `home`: `yes` or `no` | `yes` |
| Also in video apps | `videos`: `yes` or `no` | `no` |
| Never in the current game | `never_in`: title ids, separated by commas | empty |
| Brightness | `brightness`, 5 to 100 | `100` |
| Clock | `clock`: `24`, `12` or `no` | `24` |
| Language | `language`: `auto`, `en`, `de`, `es`, `pt`, `fr`, `it`, `pl` or `tr` | `auto` |

From a PC, `tools\minutes.ps1 <PS5-IP> 15` sets the time.

Up to version 1.1.0 this file was in German and called `einstellungen.txt`. Newer versions take your settings over at the first
start and keep the old file as `settings.old.txt`.

## Good to know

- "Home menu" also means other parts of the system, such as the settings or the store.
- The button that wakes it up also reaches the game or the home menu. There, Cross would open the selected tile, so better move a
  stick a little.
- Muting switches off all sound of the console, because no way is known to mute only the game. If
  [YT Music](../Youtube%20Music/README.md) is playing, the sound therefore stays on, the game's too.
- If the screensaver ever ends while the sound is off, the helper switches it on again after five seconds. If that fails as
  well, start the screensaver again or restart the console.
- Long cutscenes without input count as a break. Use *Never in the current game* if that annoys you.
- The background is real black. Northern lights, fireflies and embers have a faint glow at the bottom, so starry sky, snowfall
  and the clock are the kindest to an OLED screen.
- If the console's interface restarts shortly after drawing, the screensaver ends itself instead of trying again.
- The log is `/data/screensaver/log.txt`. It also says how long the drawing took. `tools\send.ps1 <PS5-IP> -File readlog.elf`
  shows it on the PC.

## Remove

Switch off the home screen icon in the menu, remove Screensaver in Payload Manager, restart the console and delete
`/data/screensaver`.

## Feedback

Feedback is very welcome. Please [open an issue](https://github.com/fynnnnnnn/homebrew/issues/new/choose), or write to me on
Discord: **`zxlx`**.

## Translations

The words of the menu are in [src/menu_lang.js](src/menu_lang.js), the notifications in [src/lang.h](src/lang.h). Apart from
German, they were translated with AI and no native speaker has read them yet. Corrections are very welcome.

## Build

It uses the toolchain and the loader of [YT Music](../Youtube%20Music/README.md#build), so set that up first. Also needed:
Python with NumPy and Pillow, which draw the images.

```powershell
$m = "..\Youtube Music\tools\msys.ps1"
powershell -ExecutionPolicy Bypass -File $m tools/build.sh         # build/screensaver.elf
powershell -ExecutionPolicy Bypass -File $m tools/build.sh tools   # the small helpers for the PC scripts
powershell -ExecutionPolicy Bypass -File $m tools/build.sh soak    # test on the console: every theme, then ten quick rounds, over a game or in the home menu
powershell -ExecutionPolicy Bypass -File $m host/test.sh           # tests on the PC
powershell -ExecutionPolicy Bypass -File $m host/serve.sh          # the menu on the PC: http://127.0.0.1:9320/
```

| Where | What |
|---|---|
| `src/main.cpp`, `saver.h` | the payload in the background, the settings and when to start |
| `src/helper.cpp`, `helper.h` | the helper inside `SceShellUI`: reads the controllers and draws |
| `src/scene.h` | how the themes move |
| `src/menu.cpp`, `menu.html`, `tile.h` | the menu and the home screen icon |
| `tools/images.py`, `assets.sh` | draw the images and pack them |

## Credits and licence

GPL-3.0-or-later, see [LICENSE](../LICENSE). Built from:

- ps5-dualsense-overlay / Common FPS by porhe911, khalifa007 and erickdavestech: the way to the drawing functions of the
  interface, and the loader, by way of YT Music (GPL-3.0)
- [Glasshouse](https://github.com/rorygallagher2024/glasshouse) by Rory Gallagher: the starry sky follows its "Starfield"
  (MIT, see [LICENSE-Glasshouse.txt](LICENSE-Glasshouse.txt))
- [BrowserPS5](https://github.com/ramalhoboss/BrowserPS5): the way into the Control Center (GPL-3.0)
- [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio): the way the home screen icon works (GPL-3.0)
- [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk) (GPL-3.0)

AI was used to write this software.
