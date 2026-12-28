# YT Music for PS5

YouTube Music as a background payload. The music keeps playing over any game, and you control it from a web page that
the PS5 serves itself: on your phone, on a PC or in the console's browser. No kstuff, no ShadowMount, no PC needed.

Unofficial. Not a product of Google or Sony, and not affiliated with either.

![Home](img/home.png)

The covers and titles in the picture belong to their owners.

## Features

- Home, Explore, Library, albums, artists, playlists and search in the layout of YouTube Music
- Queue, shuffle, repeat, seeking, volume, and an endless radio with similar songs
- Songs can start while the rest of the audio loads in the background
- Add songs to your playlists, and play albums and playlists straight from their cover
- Every artist name on a song leads to the artist
- Volume in steps of 1 % with the arrow keys or the mouse wheel while the pointer is on the slider
- Works without an account. Signing in adds your library, your recommendations and liked songs
- A card in the PS5's Control Center, also next to a running game
- English, German, Spanish, Portuguese (Brazil), French, Italian, Polish and Turkish, following the console or chosen in
  the settings

## Requirements

A jailbroken PS5 with an ELF loader (port 9021) or [Payload Manager](https://github.com/itsPLK/ps5-payload-manager).

### Firmware

| Firmware | Status | Why |
|---|---|---|
| **14.40** | ✅ Tested | Start, sound, search, playlists, sign-in, home screen tile and Control Center card, without kstuff |
| 14.42, 14.23, 14.22, 14.20, 14.10, 14.00 | 🟡 Untested, likely to work | The SDK uses the same kernel addresses as for 14.40 |
| 1.00 to 13.60 | 🟠 Untested, might work | The SDK knows these firmwares¹, but nobody has tried the app there. The sound helper and the Control Center card are the most likely parts to fail |

¹ Except a few in-between versions the SDK does not list. Payload Manager 0.6.6 was used for the test.

Did you try another one? Open an [issue](https://github.com/fynnnnnnn/homebrew/issues) with your firmware, what worked, and
the text under *Settings → Audio output*.

The sound comes from a small helper inside `SceShellUI`, so save your game before the first start on another firmware.
The helper stays loaded until the console restarts, and the next start of YT Music uses it again.

### Not tested yet

The faster start and the video filter in 1.6.6 have only been checked on a PC. A console test is still pending.

## Start

1. Install and launch **YT Music** in Payload Manager (see the [main README](../README.md)), or send the file yourself:
   `tools\send.ps1 <PS5-IP>`
2. Open it in one of these ways:
   - **PS button → Notifications → YT Music → Open**, as a card in the Control Center
   - `http://<PS5-IP>:9301` on your phone or PC
   - the tile **YT Music (Homebrew)** in the Media tab of the home screen, once you have added it. The app asks you on its
     home page, and you can add it later in the *Settings*

A phone or PC asks for a code the first time. The PS5 shows it in the notification at the start and in its own
*Settings*. The QR code (*Settings → Use your phone*) already contains it. The code changes with every start, but devices
that are connected stay connected.

Launching it again replaces the running copy. After a restart of the console, launch it again first, or add it to
Payload Manager's autoload.

## Remove

*Settings → Remove YT Music*, on the PS5 itself, deletes everything the app has stored in `/data/ytmusic` (sign-in,
connected devices, settings, queue, history, pictures, log), takes the tile away and ends the app. If the console does not
let it remove the tile, select the tile, press the Options button and delete it. Then remove YT Music in Payload Manager.
Your YouTube account and playlists stay as they are; to end the app's access to the account too, see
[SECURITY.md](../SECURITY.md).

## Problems

| Problem | What to do |
|---|---|
| "YouTube asks for a sign-in on your Internet connection" | Settings → Sign in with YouTube, and enter the code on your phone |
| The search finds nothing | The app asks your router for YouTube's addresses, because a jailbreak DNS often blocks them. It finds the router by itself; if that fails, write its address into `/data/ytmusic/dns.txt`. The PS5's own DNS setting stays as it is |
| "No audio output" | Note the message, and get `/data/ytmusic/ytmusic.log` and `/data/ytmusic/shell/worker.log` over FTP |
| Fewer liked songs than on YouTube | YouTube leaves some liked entries out, for example unavailable ones. Lists are loaded up to 2,000 songs; the page says so when one is longer |
| A song is missing from Home, search or radio | The app filters out ordinary YouTube videos. This can hide music uploaded by users or songs without music details. Playlists you open keep their entries |

About the account: this is an unofficial client, and signing in gives it full access to your YouTube account, so use a second
account if you want to be safe. The sign-in is stored on the console in `/data/ytmusic/auth.json`, always encrypted for this
console; signing out deletes it there. What that protects
against, and what not, is in [SECURITY.md](../SECURITY.md).

## Feedback

Feedback is very welcome, good or bad: what you like, what annoys you, which feature you miss. Please
[open an issue](https://github.com/fynnnnnnn/homebrew/issues/new/choose), or write to me on Discord: **`zxlx`**.

## Translations

The words of the web page are in [src/web_lang.js](src/web_lang.js), the messages of the payload in
[src/lang_table.h](src/lang_table.h). Apart from German, they were translated with AI and no native speaker has read them
yet. Corrections are very welcome, as an issue or a pull request; the build checks that no text is missing.

## Build

Everything runs on Windows without WSL, with portable tools in `..\_toolchain`:
[MSYS2](https://github.com/msys2/msys2-installer) with clang, lld, llvm-tools and make (`msys64`), the
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) as release v0.50 (`sdk050`) and as a checkout of its master
(`sdk-master`), the libraries of [PacBrew](https://github.com/ps5-payload-dev/pacbrew-repo) (`pacbrew`), and the FFmpeg
7.1.1 sources (`ffmpeg-src`). The paths are at the top of the scripts.

```powershell
powershell -ExecutionPolicy Bypass -File tools\msys.ps1 tools/setup-sdk.sh          # SDK with the 14.40 offsets
powershell -ExecutionPolicy Bypass -File tools\msys.ps1 tools/build-ffmpeg.sh ps5   # small audio-only FFmpeg
powershell -ExecutionPolicy Bypass -File tools\msys.ps1 tools/build.sh ps5          # ytmusic.elf
```

## Credits and licence

GPL-3.0-or-later, see [LICENSE](LICENSE). Built from:

- [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio): YouTube playback, account, decoder, the way the tile works (GPL-3.0)
- [n-zik-ps5](https://github.com/DevVeda/n-zik-ps5): the audio worker in `vendor/shell` and the loader in `vendor/shellui-loader` (GPL-3.0)
- [ytps5](https://github.com/haasele/ytps5) by BlackBearReloaded and others: the InnerTube client in `vendor/yt`, `console_curl` (GPL-3.0)
- [BrowserPS5](https://github.com/ramalhoboss/BrowserPS5): the way into the Control Center (GPL-3.0)
- [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk) (GPL-3.0), yyjson and QR Code generator (MIT), FFmpeg (LGPL-2.1+), curl, OpenSSL, zlib, zstd, libpsl, libiconv

New here: the player, the pages of YouTube Music, the web server and the web page. AI was used to write this software.
