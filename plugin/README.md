# Orchard bar widget

`john.orchard` is Orchard's tray icon for the Omarchy bar. It shows only while Orchard is running, including after its window is closed, and talks to Orchard over MPRIS (`org.mpris.MediaPlayer2.orchard`).

- Left click: a card with the track, previous / play-pause / next, progress, **Show Orchard** and **Quit**.
  A title, artist or album too long for the card scrolls while the card is open (it stays elided with animations off).
- Middle click: play or pause.
- Right click: bring Orchard's window back.

While the card is open:

| Key | Does |
| --- | --- |
| Space or K | Play or pause |
| Left or J | Previous track |
| Right or L | Next track |
| O or Enter | Open Orchard's window |
| Escape | Close the card |
| Tab / Shift+Tab | Next / previous panel on the bar |

Like the shell's own panels, the card also opens with Super+Ctrl+<n>, counting the panels in the bar's right section.

Left and Right follow the transport buttons, so they don't swap in right-to-left languages.

## Install

Copy the folder (or symlink it) into the shell's plugin folder, then put it on the bar:

```sh
cp -r plugin/john.orchard ~/.config/omarchy/plugins/john.orchard
# or: ln -s "$PWD/plugin/john.orchard" ~/.config/omarchy/plugins/john.orchard
omarchy bar put john.orchard --section right
```

A symlinked folder is found the same way as a copied one. The shell reloads a plugin when a file under `~/.config/omarchy/plugins` changes, but it doesn't watch through a symlink, so after editing a symlinked copy restart the shell with `omarchy-restart-shell`. `omarchy-shell shell reloadPlugins` isn't enough: it keeps running the widget's old code.

## Check

```sh
omarchy plugin validate plugin/john.orchard
omarchy agent look plugin plugin/john.orchard     # empty unless Orchard is running
cd plugin/john.orchard && QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input tests
```
