import QtQuick
import Quickshell
import Quickshell.Services.Mpris
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Orchard.js" as Orchard

// Orchard's tray icon. Orchard keeps running when its window closes; while it
// runs, this sits in the bar and drives it over MPRIS. Left click opens the
// now-playing card, middle click plays or pauses, right click brings the
// window back.
BarWidget {
  id: root
  moduleName: "john.orchard"

  // Quickshell's player list is a live model; picking Orchard out of it
  // follows players coming and going without asking the bus again.
  readonly property var player: Orchard.findPlayer(Mpris.players ? Mpris.players.values : [])
  readonly property bool running: player !== null
  readonly property bool playing: running && !!player.isPlaying

  property bool popupOpen: false
  function close() { popupOpen = false }

  onRunningChanged: if (!running) popupOpen = false

  // A player that doesn't offer Raise or Quit through Quickshell gets the
  // standard MPRIS call; the commands are fixed strings.
  function raiseWindow() {
    if (!player) return
    if (player.canRaise) player.raise()
    else if (root.bar) root.bar.run("busctl --user call org.mpris.MediaPlayer2.orchard /org/mpris/MediaPlayer2 org.mpris.MediaPlayer2 Raise")
  }

  function quitOrchard() {
    if (!player) return
    if (player.canQuit) player.quit()
    else if (root.bar) root.bar.run("busctl --user call org.mpris.MediaPlayer2.orchard /org/mpris/MediaPlayer2 org.mpris.MediaPlayer2 Quit")
  }

  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  visible: running
  implicitWidth: running ? button.implicitWidth : 0
  implicitHeight: running ? button.implicitHeight : 0

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: "󰎇"
    // Paused or stopped reads dimmer, as the shell's media widget does.
    foreground: {
      var fg = root.bar ? root.bar.barForeground : Commons.Color.foreground
      return root.playing ? fg : Qt.darker(fg, 1.5)
    }
    // The bar tooltip's text format is the bar's to choose, so the track
    // reaches it with its markup characters neutralized.
    tooltipText: root.player
      ? Orchard.tooltip(root.player.trackTitle, root.player.trackArtist, strings.t("tooltip.idle"))
      : ""
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.MiddleButton) Orchard.togglePlayback(root.player)
      else if (mouseButton === Qt.RightButton) root.raiseWindow()
      else root.popupOpen = !root.popupOpen
    }
  }

  // A KeyboardPanel, not a PopupCard: the bar's window never takes the
  // keyboard, so a popup of it can't either, and the card's keys need it.
  KeyboardPanel {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    focusTarget: card
    contentWidth: popup.fittedContentWidth(card.implicitWidth)
    contentHeight: popup.fittedContentHeight(card.implicitHeight)

    NowPlayingCard {
      id: card
      width: parent.width
      player: root.player
      translations: strings
      fontFamily: root.bar ? root.bar.fontFamily : Style.font.family
      live: root.popupOpen
      onShowRequested: {
        root.raiseWindow()
        root.close()
      }
      onQuitRequested: {
        root.quitOrchard()
        root.close()
      }
      onCloseRequested: root.close()
    }
  }
}
