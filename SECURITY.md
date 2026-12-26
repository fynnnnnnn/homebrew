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
- The sign-in uses Google's code page, so your password never reaches the console. The resulting access is stored in
  `/data/ytmusic/auth.json`, encrypted (AES-256-GCM) with a key made from the id of your console. A copy of the file alone
  is useless on another device. **Other payloads can still get at it**: they have the same rights as this one and can ask
  for the same id. "Sign out" deletes it on the console only. To end the access everywhere,
  remove the access in your Google account under *Security → Your connections to third-party apps and services*.
- It talks only to YouTube and Google. There is no telemetry.
