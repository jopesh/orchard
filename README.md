# Orchard

Apple Music on the Omarchy desktop. Orchard opens music.apple.com in its own window and plays full tracks through the Widevine module that Chromium has already downloaded. Your media keys, the bar, and the lock screen control it over MPRIS. Orchard paints Apple's page in the current Omarchy theme's colors and follows theme and language changes as they happen. There is no browser toolbar: Apple's own player shows what's playing, and the keyboard does the rest.

Orchard is a Qt Quick take on what [Sidra](https://github.com/wimpysworld/sidra) does with Electron: Apple keeps the interface current, and Orchard stays out of the way.

## How it works

- **Playback**: Qt WebEngine plays Apple's encrypted tracks with a Widevine CDM borrowed from `~/.config/chromium/WidevineCdm` (Chrome's, Brave's, and Sidra's copies work too). Orchard takes the newest one it finds, and `ORCHARD_WIDEVINE_PATH` points it at another. If there is no CDM, or the engine can't use the one it found, a banner in the window says so.
- **Audio quality**: Apple's web player streams AAC at 256 kbps or 64 kbps, and Orchard always asks for 256. Lossless and Dolby Atmos are only in Apple's own apps, so no web-based client can play them.
- **Sign-in**: the web profile is persistent, so your Apple ID stays signed in after a restart. Two-factor codes work, and so do security keys: Qt WebEngine talks to the key, and Orchard shows its prompts (insert, touch, PIN, which account). Passkeys stored on the computer or a phone don't work in Orchard. The profile lives in `~/.local/share/orchard`.
- **Starting up**: Apple answers `music.apple.com/` with a redirect to your storefront's page, and lets it be cached for only a minute, so most launches would wait on an extra round trip. Orchard keeps the page the last launch landed on in `~/.local/share/orchard/start-page` and opens it directly.
- **Now playing**: `src/bridge.js` runs inside Apple's page. It listens to MusicKit's events and reports them to Orchard. Orchard puts the current track in the window title and publishes it as `org.mpris.MediaPlayer2.orchard`.
- **Theme**: Apple Music draws its colors from CSS variables, so `src/pagetheme.cpp` points them at the theme's palette: background, foreground, accent, `lighter_background`, `dark_background`, `muted`, and `selection`. Apple's sign-in box comes from another site and keeps Apple's own colors.
- **Closing into the bar**: closing the window (Ctrl+W, or Super+W) only hides it, and the music plays on. While it's hidden, Chromium stops drawing the page, but the page keeps running, so the media keys and the bar still control it. Ctrl+Q quits.
- **The bar**: the bar widget in `plugin/` shows Orchard while it runs and reopens the window, all over MPRIS.
- Launching Orchard a second time raises the window that is already open, hidden or not.

## Shortcuts

Apple Music's search takes typing, so every shortcut uses a modifier.

| Keys | Action |
| --- | --- |
| Ctrl+P | Play or pause |
| Ctrl+. / Ctrl+, | Next or previous track |
| Media keys | Play, pause, next, previous (through MPRIS) |
| Alt+← / Alt+→ | Back and forward |
| Ctrl+R, F5 | Reload |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom in, out, and reset |
| F1, Ctrl+? | Show the shortcuts |
| Ctrl+W | Hide to the bar (the music plays on) |
| Ctrl+Q | Quit |

## Build

```sh
bin/build                                 # into build/
bin/test                                  # builds, then runs the tests offscreen
cmake --install build --prefix ~/.local   # shows it in the app launcher
```

Orchard needs Qt 6.9 or newer with `qt6-webengine`, plus `qt6-svg` and `qt6-wayland`. To see what the page reports, run it with `QT_LOGGING_RULES="orchard.bridge.debug=true"`.

Orchard is not affiliated with Apple. Apple Music requires a subscription.
