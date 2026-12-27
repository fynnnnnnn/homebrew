# Security

## Reporting a problem

Please do not open a public issue for a security problem. Use **Security → Report a vulnerability** on
[this repository](https://github.com/fynnnnnnn/homebrew/security/advisories/new). Only the newest version of each payload
gets fixes.

Never post your `auth.json`, `access.txt` or cookies. Since YT Music 1.6.0 its log no longer names searches, songs,
playlists or addresses, but have a look at a log file before you post it.

## What to know before you install a payload

- A payload runs with full rights on the console. Only install what you trust.
- Payload Manager checks each download against the SHA-256 checksum in `payloads.json`. That protects against broken or
  swapped files, but not against someone who controls this repository.

## YT Music

- It opens a web page on port 9301. A new phone or PC has to enter a six-digit code once, which only the PS5 shows
  (the QR code contains it). After five wrong codes there is a waiting time that grows up to an hour. The console itself
  needs no code. You can switch the code off, or disconnect all devices, in the settings on the PS5.
- **The connection is not encrypted.** Someone who can record the traffic of your network could copy the key of a paired
  device. Do not forward this port on your router, and do not use it on a network you share with strangers.
- Web sites cannot use it through your browser: changes need a header only its own page sends, and requests that come in
  under a foreign host name are refused.
- The sign-in uses Google's code page, so your password never reaches the console. **It gives the app full access to your
  YouTube account** (the scope `auth/youtube`): it could view, change and delete things there. The app uses this for your
  library, for Like and to add songs to playlists. There is no read-only mode. The page says so before you sign in.
- The access is stored in `/data/ytmusic/auth.json`, encrypted (AES-256-GCM) with a key made from the id of your console.
  A copy of the file alone is useless on another device. **Other payloads can still get at it**: they have the same rights
  as this one and can ask for the same id.
- Since 1.6.2 the sign-in is never stored unencrypted. If the console does not give out its id, you stay signed in only
  until YT Music ends, and the app tells you. Versions 1.6.0 and 1.6.1 stored it as plain text in that case and only noted
  it in the log. An unencrypted file of an older version is encrypted at the next start, or deleted if that is not possible.
- "Sign out" and "Remove YT Music" delete the access on the console only. To end it everywhere, remove it in your Google
  account under *Security → Your connections to third-party apps and services*. It belongs to "YouTube on TV", so this can
  also sign out your TVs.
- It exchanges data only with YouTube and Google. There is no telemetry. It asks your router for their addresses, and the
  console's own DNS server if the router does not answer. When a search finds nothing, it also looks up the addresses of
  `www.cloudflare.com` and `www.wikipedia.org`, to tell a blocking DNS server from a missing Internet connection. It does
  not connect to these two, but the DNS server sees the question.
- Since 1.6.2 the tile is only added when you ask for it. On firmwares without the function for a single app, such as
  14.40, the console then registers every folder in `/user/app` again, not only the one of YT Music.

## Screensaver

- Its menu is a web page on port 9320 that only the console itself can open (`127.0.0.1`), not other devices in your network.
  Changes need a header only its own page sends, and requests under a foreign host name are refused.
- To notice that nobody is playing, a helper inside `SceShellUI` reads the controllers of the signed-in users. It only counts
  that something was pressed, not what, and stores and sends none of it.
- It has no connection to the Internet. If muting is switched on, it asks YT Music on the same console whether music is playing,
  and nothing else. The settings and a log are in `/data/screensaver`. The log names the title ids of
  the games that were open, so have a look at it before you post it.
- Payload and helper talk over `127.0.0.1` without a password. Other payloads on the console could show or hide the
  screensaver, but they have full rights anyway.
- Themes of your own are only copied from the folder `screensaver` on a USB stick. Their pictures are read in the payload, which
  gives the interface newly made images and checked numbers. Still, only use pictures from people you trust.
- The home screen icon is only added when you ask for it. As with YT Music, 14.40 then registers every folder in `/user/app`
  again.
