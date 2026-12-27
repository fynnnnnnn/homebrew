# Screensaver for PS5

Covers a running game or the home menu with a moving picture or a clock when nobody has touched a controller for a while. Any input takes it
away at once. Drawn in 4K, with a settings menu and an OLED mode. No kstuff, no ShadowMount.

![Starry sky, snowfall, northern lights, fireflies, rain, embers, deep sea, ringed planet, fireworks, sky lanterns, cherry blossoms and code rain](img/themes.jpg)

The pictures were drawn on a PC with the same code and images.

## Features

- 13 themes: starry sky, snowfall, northern lights, fireflies, rain, embers, deep sea, ringed planet, fireworks, sky lanterns,
  cherry blossoms, code rain and a plain clock, or a different one each time
- [Your own themes](#your-own-themes) from a USB stick: a slide show of your pictures, with falling leaves or anything else in front
- Starts after 1 to 60 minutes without input, over a running game and in the home menu. The game carries on underneath
- Can mute the PS5 meanwhile, off by default. The sound is back with the first input
- Menu next to the game, as a card in the Control Center, for the D-pad or the pointer. The chosen theme fills it, and brightness
  and clock show at once
- OLED mode: at most half brightness, the clock moves every 20 seconds, completely black after 20 minutes
- Clock with 24 or 12 hours or none, brightness, exceptions for single games, off by default in video apps
- English, German, Spanish, Portuguese, French, Italian, Polish and Turkish, following the console or chosen in the menu

## Requirements

A jailbroken PS5 with an ELF loader (port 9021) or [Payload Manager](https://github.com/itsPLK/ps5-payload-manager).

### Firmware

| Firmware | Status | Why |
|---|---|---|
| **14.40** | ✅ Tested | Over two games and in the home menu: themes, one of my own with 4K pictures, muting, menu, home screen icon, about 60 pictures per second |
| 14.42, 14.23, 14.22, 14.20, 14.10, 14.00 | 🟡 Untested, likely to work | The SDK uses the same kernel addresses as for 14.40 |
| 1.00 to 13.60 | 🟠 Untested, might work | The SDK knows these firmwares¹, but nobody has tried the screensaver there. Drawing over the game and the Control Center card are the most likely parts to fail |

¹ Except a few in-between versions the SDK does not list. The screensaver looks up what it needs and stops with a message if
something is missing.

Did you try another one? Open an [issue](https://github.com/fynnnnnnn/homebrew/issues) with your firmware and what worked.

It draws with a small helper inside `SceShellUI`, the console's own interface. **Save your game before the first start.** The
helper stays loaded until the console restarts, and the next start uses it again. Do not use it together with other overlays
such as Common FPS without saving first.

The six themes from deep sea to code rain and own themes were tested in the home menu, not over a game.

Not tested yet: copying themes from a USB stick, rest mode, several controllers on the console, real video apps and PS4 games.

## Start

Install and launch **Screensaver** in Payload Manager (see the [main README](../README.md)), or [build it](#build) and send the
file yourself: `tools\send.ps1 <PS5-IP>`

Then press any button once: it only starts after it has seen an input, so that it is sure it can be ended again. Launching it
again replaces the running copy. After a restart of the console, launch it again, or add it to Payload Manager's autoload.

Open the menu in one of these ways:

- the button in the notification at the start
- the icon in the **Media** tab of the home screen, once you have added it in the menu. It only works while the screensaver runs

## Settings

![The menu, with the theme deep sea](img/menu.jpg)

Everything is in the menu. Left and right go through the themes and change a setting, up and down go to the tabs and from line to
line. It is stored in `/data/screensaver/settings.txt`, which you can also edit; changes there count after
a few seconds.

| In the menu | In the file | Default |
|---|---|---|
| Theme | `theme`: `stars`, `snow`, `aurora`, `fireflies`, `rain`, `embers`, `deep_sea`, `planet`, `fireworks`, `lanterns`, `blossoms`, `code`, `clock`, `changing` (a different one each time) or `own/` and the name of a folder | `stars` |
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

## Your own themes

1. Make a folder called `screensaver` on a USB stick (exFAT or FAT32).
2. Put pictures in it, or a folder for each theme with pictures in it.
3. Plug the stick in while the screensaver runs. It copies them and says how many it was.
4. Choose the theme in the menu. The first time, preparing the pictures takes a few seconds.

You can pull the stick out afterwards. To change a theme, change it on the stick and plug it in again. The menu can also remove
it from the console. Without a stick, put the folder into `/data/screensaver/themes/` by FTP.

- JPG, PNG and BMP, up to 40 pictures for each theme, 48 MB and 64 megapixels each, 24 themes
- 3840 × 2160 is best. Larger ones are made smaller, and other shapes are cut to fill the screen
- Pictures are shown in the order of their names, each for 20 seconds. `preview.jpg` is only used for the menu

### Things that move

![An autumn forest with falling maple leaves](img/own.jpg)

With a text file called `theme.txt` in the theme's folder you can change all of this. [examples/Autumn](examples/Autumn) is a
complete example, copy it and change it.

```ini
name = Autumn
seconds = 30

[particles]
image = leaf_red.png
count = 26
size = 22-64
speed = 30-85
direction = 105
sway = 60
```

| For the theme | Values | Default |
|---|---|---|
| `name` | what the menu shows | name of the folder |
| `seconds` | for each picture, 5 to 3600 | `20` |
| `zoom` | `yes` or `no`: the pictures slowly get larger | `yes` |
| `fit` | `fill`: cut to fill the screen, or `whole`: all of it, with black beside it | `fill` |
| `brightness` | of the pictures, 0 to 100 | `100` |
| `effect` | one of the themes above in front of the pictures, for example `snow` or `rain`, or `none` | `none` |

`[particles]` starts something that moves, up to four times:

| In `[particles]` | Values | Default |
|---|---|---|
| `image` | a picture in the folder, best a PNG with a transparent background, or `flake`, `crystal`, `star`, `firefly`, `ember`, `petal`, `spark`, `light`, `lantern`, `jellyfish`, `moon` or `plankton` | |
| `count` | 1 to 400 | `60` |
| `size` | width, 1 to 1000. The screen is 1920 wide | `20-50` |
| `speed` | per second, 0 to 3000 | `30-80` |
| `direction` | `down`, `up`, `left`, `right` or an angle: 0 is right, 90 is down | `down` |
| `sway` | how far it swings from side to side, 0 to 500 | `0` |
| `twinkle` | 0 to 100 | `0` |
| `brightness` | 0 to 100 | `100` |
| `life` | seconds until it fades and appears somewhere else, 0: crosses the whole screen | `0` |

`size`, `speed`, `brightness` and `life` can be a range such as `20-60`, then each one is different. If a line makes no sense, the
menu shows its number and the rest still counts.

## Good to know

- "Home menu" also means other parts of the system, such as the settings or the store.
- The button that wakes it up also reaches the game or the home menu. There, Cross would open the selected tile, so better move a
  stick a little.
- Muting switches off all sound of the console, because no way is known to mute only the game. If
  [YT Music](../Youtube%20Music/README.md) is playing, the sound therefore stays on, the game's too.
- If the screensaver ever ends while the sound is off, the helper switches it on again after five seconds. If that fails as
  well, start the screensaver again or restart the console.
- Long cutscenes without input count as a break. Use *Never in the current game* if that annoys you.
- The background is real black. Starry sky, snowfall, code rain and the clock are the kindest to an OLED screen. The planet, the
  moon and the branch in cherry blossoms, and pictures of your own hardly move, so use OLED mode with them.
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
powershell -ExecutionPolicy Bypass -File $m tools/build.sh soak    # test on the console: every theme, ten quick rounds, then an own theme
powershell -ExecutionPolicy Bypass -File $m tools/build.sh trace   # test on the console: the menu writes its speed and keys into the log
powershell -ExecutionPolicy Bypass -File $m host/test.sh           # tests on the PC
powershell -ExecutionPolicy Bypass -File $m host/serve.sh          # the menu on the PC: http://127.0.0.1:9320/
```

| Where | What |
|---|---|
| `src/main.cpp`, `saver.h` | the payload in the background, the settings and when to start |
| `src/helper.cpp`, `helper.h` | the helper inside `SceShellUI`: reads the controllers and draws |
| `src/scene.h` | how the themes move |
| `src/own.cpp` | your own themes: reads the pictures and `theme.txt`, makes images in the right size |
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
- [stb](https://github.com/nothings/stb) by Sean Barrett: reads and writes the pictures (MIT or public domain, see
  [vendor/stb/LICENSE](vendor/stb/LICENSE))
- [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk) (GPL-3.0)

AI was used to write this software.
