# Orchard

Apple Music for the [Omarchy](https://omarchy.org) desktop. Orchard opens Apple's web player in its own window, paints it in your Omarchy theme, and plays full tracks. Media keys, the bar and the lock screen can all control it.

![Orchard playing an album, with the now-playing card open from the bar](docs/orchard.jpg)

- **Matches your theme**: Apple's page takes your theme's colors and changes when you switch themes or languages. There's no browser toolbar, just two floating arrows beside Apple's logo for back and forward.
- **Plays full tracks** using the Widevine module your Chromium has already downloaded.
- **Works with the desktop's media controls** over MPRIS: media keys, the bar and the lock screen.
- **Closes into the bar**: closing the window keeps the music playing; Ctrl+Q quits.
- **Stays signed in** after restarts. Two-factor codes and security keys both work.

## In the bar

<img src="docs/bar-popover.png" alt="Orchard's now-playing card in the Omarchy bar" width="250" align="right">

The bar widget in [`plugin/`](plugin/) shows while Orchard is running. Click it to open a card with the cover, transport controls and progress.

The card works from the keyboard too. Super+Ctrl+1 opens it (or whichever number its place in the bar's right section gives it).

| Key | Does |
| --- | --- |
| Space | Play or pause |
| ← / → | Previous or next track |
| O | Open Orchard's window |
| Esc | Close the card |

Middle-click the icon to play or pause, and right-click it to bring the window back.

<br clear="right">

## Install

Orchard needs the Widevine module that Chromium, Chrome, Brave or Sidra downloads on its own. It uses the newest copy it finds.

Install the package from the [latest release](https://github.com/jopesh/orchard/releases/latest):

```sh
sudo pacman -U https://github.com/jopesh/orchard/releases/download/v0.1.0/orchard-0.1.0-1-x86_64.pkg.tar.zst
```

Then add the bar widget, which the package puts in `/usr/share/orchard/plugin`:

```sh
cp -r /usr/share/orchard/plugin/john.orchard ~/.config/omarchy/plugins/
omarchy bar put john.orchard --section right
```

### From source

You need Qt 6.9 or newer with `qt6-webengine`, `qt6-svg` and `qt6-wayland`.

```sh
bin/build
cmake --install build --prefix ~/.local    # adds Orchard to the app launcher
cp -r plugin/john.orchard ~/.config/omarchy/plugins/
```

`packaging/arch/PKGBUILD` builds the same package as a release does.

## Releasing

`bin/release 0.2.0` sets the version in `CMakeLists.txt`, the plugin's manifest and the PKGBUILD. It then runs the tests, commits, tags `v0.2.0` and asks before pushing. The tag starts the release workflow, which builds and tests the package on Arch and publishes these files to a GitHub release:

- the package;
- the source tarball it was built from;
- the PKGBUILD with that tarball's checksum filled in, ready for the AUR;
- the bar widget as a zip;
- `SHA256SUMS`.

## Shortcuts

Every shortcut uses a modifier, because typing in Apple's search box needs the plain keys.

| Keys | Action |
| --- | --- |
| Ctrl+P | Play or pause |
| Ctrl+. / Ctrl+, | Next or previous track |
| Alt+← / Alt+→ | Back and forward |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom |
| F1 | All shortcuts |
| Ctrl+W | Hide to the bar |
| Ctrl+Q | Quit |

## Good to know

- Apple's web player streams AAC at up to 256 kbps, which Orchard always asks for. Lossless and Dolby Atmos play only in Apple's own apps.
- Passkeys stored on the computer or a phone can't sign you in; use a code or a security key.
- To use a Widevine module from anywhere else, set `ORCHARD_WIDEVINE_PATH` to it.
- Orchard is a Qt Quick take on what [Sidra](https://github.com/wimpysworld/sidra) does with Electron.
- Run `bin/test` to build and run the tests.

Orchard isn't affiliated with Apple, and Apple Music needs a subscription. MIT licensed.
