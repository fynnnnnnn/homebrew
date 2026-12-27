# fynnnnnnn Homebrew

Homebrew payloads for the PS5, to install and update with
[Payload Manager](https://github.com/itsPLK/ps5-payload-manager).

## About this repository

Let's be honest: about 99 % of everything in here, now and in the future, is **vibe coded**. I say what I want, Claude
writes it, and I try it on my own PS5. I make these apps mainly for myself, but maybe they are useful to you as well.

**Something is broken?** Please [open an issue](https://github.com/fynnnnnnn/homebrew/issues/new/choose). I will try to fix
it soon. And by "I" I mean Claude, of course. My part is to sit next to it, nod wisely and say "still broken" until it
isn't.

## Add this source

1. Open Payload Manager and go to **Settings → Manage Sources → Add Source**.
2. Enter this address and press **Add**:

   ```
   https://raw.githubusercontent.com/fynnnnnnn/homebrew/main/payloads.json
   ```
3. Open **Get Payloads** and install what you like. New versions show up there as updates.

## Payloads

| Payload | What it does | Tested on | Untested, might work |
|---|---|---|---|
| [YT Music](Youtube%20Music/README.md) | YouTube Music in the background, even while you play | ✅ 14.40 | 🟡 14.00 to 14.42 · 🟠 1.00 to 13.60 |
| [Screensaver](Screensaver/README.md) | Moving pictures, your own themes or a clock over a running game or the home menu when nobody plays, with an OLED mode | ✅ 14.40 | 🟡 14.00 to 14.42 · 🟠 1.00 to 13.60 |

More about each firmware: [YT Music](Youtube%20Music/README.md#firmware), [Screensaver](Screensaver/README.md#requirements)

## Releases & Downloads

Payload Manager downloads the right file by itself. To send a file yourself, or to read what is new, see the
[Releases page](https://github.com/fynnnnnnn/homebrew/releases). Every version has its own page there, with the `.elf` and its
checksum in `SHA256SUMS`.

<!-- releases -->
| Payload | Newest version | Download | All versions |
|---|---|---|---|
| Screensaver | [v1.1.2](https://github.com/fynnnnnnn/homebrew/releases/tag/screensaver-v1.1.2) | [`screensaver_v1.1.2.elf`](https://github.com/fynnnnnnn/homebrew/releases/download/screensaver-v1.1.2/screensaver_v1.1.2.elf) | [Show](https://github.com/fynnnnnnn/homebrew/releases?q=screensaver) |
| YT Music | [v1.6.4](https://github.com/fynnnnnnn/homebrew/releases/tag/ytmusic-v1.6.4) | [`ytmusic_v1.6.4.elf`](https://github.com/fynnnnnnn/homebrew/releases/download/ytmusic-v1.6.4/ytmusic_v1.6.4.elf) | [Show](https://github.com/fynnnnnnn/homebrew/releases?q=ytmusic) |
<!-- /releases -->

GitHub marks only one release of the whole repository as "Latest". The newest version of each payload is in this table.

## Safety

- Every download has a SHA-256 checksum in `payloads.json`, and Payload Manager refuses a file that does not match.
- The source of every payload is in this repository, so you can read it or build it yourself.
- Only use these addresses. Copies elsewhere are not from me.
- Payloads run with full rights on your console. Save your game first. Found a problem? See [SECURITY.md](SECURITY.md).

## Feedback and contact

Feedback is very welcome: what works, what doesn't, what is missing, or on which firmware you tried something.

- **Bugs and ideas:** [open an issue](https://github.com/fynnnnnnn/homebrew/issues/new/choose), so that others can find
  the answer too
- **Anything else:** write to me on Discord, my name there is **`zxlx`**
- **Security problems:** please not in public, see [SECURITY.md](SECURITY.md)

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE). Bundled code keeps its own licence, listed in each project's README.
Unofficial, not a product of Sony or Google. Use at your own risk.
