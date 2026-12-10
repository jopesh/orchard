import QtQuick
import QtQuick.Effects
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Orchard.js" as Orchard

// What the popover shows: the track, transport controls, how far it is, and
// Show Orchard / Quit. Kept apart from the bar widget so it can be drawn on
// its own.
Item {
  id: root

  property var player: null
  property var translations: null
  property string fontFamily: Style.font.family
  property color foreground: Commons.Color.popups.text
  // Something is watching the card: the position ticks only then.
  property bool live: false
  // The popup is on screen (including its fade-out): album art and mask FBOs
  // wait until then, so background track changes don't fetch art nobody sees.
  property bool shown: true

  signal showRequested()
  signal quitRequested()
  signal closeRequested()
  // Tab and Shift+Tab: the bar's next or previous panel.
  signal switchRequested(int direction)

  readonly property bool playing: !!player && !!player.isPlaying
  readonly property string title: player ? Orchard.clean(player.trackTitle) : ""
  readonly property string artist: player ? Orchard.clean(player.trackArtist) : ""
  readonly property string album: player ? Orchard.clean(player.trackAlbum) : ""
  readonly property string art: player ? Orchard.artUrl(player.trackArtUrl) : ""
  readonly property bool hasTrack: title !== ""
  readonly property color mutedForeground: Qt.darker(root.foreground, 1.6)
  readonly property color subtleForeground: Qt.darker(root.foreground, 1.3)
  property string loadedArt: ""
  function syncArt() {
    if (!hasTrack) loadedArt = ""
    else if (shown) loadedArt = art
  }
  onShownChanged: syncArt()
  onArtChanged: syncArt()
  onHasTrackChanged: syncArt()
  Component.onCompleted: syncArt()
  readonly property bool hasLength: !!player && !!player.lengthSupported && player.length > 0
  readonly property real length: hasLength ? player.length : 0
  // Quickshell works out the position when asked; it is asked again each
  // time positionChanged is emitted, which the tick below does.
  readonly property real position: hasLength && player.positionSupported ? player.position : 0

  function tr(key) { return root.translations ? root.translations.t(key) : key }
  function digit(n) { return Commons.I18n.formatNumber(n) }

  implicitWidth: Style.space(300)
  implicitHeight: column.implicitHeight

  focus: true
  // A held key acts once: holding Right shouldn't skip through the album.
  Keys.onPressed: function(event) {
    var action = Orchard.keyAction(event.key, event.modifiers)
    if (action === "") return
    event.accepted = true
    if (event.isAutoRepeat) return
    if (action === "toggle") Orchard.togglePlayback(root.player)
    else if (action === "previous") Orchard.previous(root.player)
    else if (action === "next") Orchard.next(root.player)
    else if (action === "show") { if (root.player) root.showRequested() }
    else if (action === "close") root.closeRequested()
    else if (action === "nextPanel") root.switchRequested(1)
    else if (action === "previousPanel") root.switchRequested(-1)
  }

  Timer {
    // Only while the card is open and the track moves; nothing polls
    // otherwise.
    interval: 1000
    repeat: true
    triggeredOnStart: true
    running: root.live && root.playing && root.hasLength && !!root.player && root.player.positionSupported
    onTriggered: if (root.player) root.player.positionChanged()
  }

  // A paused track's position is read once, when the card opens.
  onLiveChanged: if (live && player && player.positionSupported) player.positionChanged()

  // Transport buttons share one square box, and each glyph is centred in it
  // by its ink, not its line box, so the three sit on one centre line
  // whatever their size.
  component TransportButton: Button {
    id: transport
    property string glyph: ""
    property real glyphSize: Style.font.icon
    property real box: Style.space(36)
    width: box
    height: box
    implicitWidth: box
    implicitHeight: box
    foreground: root.foreground
    opacity: enabled ? 1.0 : 0.4

    OpticalGlyph {
      anchors.fill: parent
      text: transport.glyph
      fontFamily: root.fontFamily
      fontSize: transport.glyphSize
      paintedSize: transport.glyphSize
      color: transport.foreground
    }
  }

  // The figures' own centre, which sits above the line box's centre: the box
  // keeps room for descenders. Used to centre the times on the progress bar.
  FontMetrics { id: timeMetrics; font: elapsedText.font }
  readonly property real figureOffset: (timeMetrics.descent - timeMetrics.ascent + timeMetrics.tightBoundingRect("0").height) / 2

  Column {
    id: column
    width: parent.width
    spacing: Style.space(12)

    // The cover, the full width of the card, while a track is loaded.
    BorderSurface {
      id: cover
      visible: root.hasTrack
      width: parent.width
      height: width
      radius: Style.cornerRadius
      color: Style.normalFillFor(root.foreground, Commons.Color.accent)
      borderSpec: Border.controlSpec("normal", root.foreground, Commons.Color.accent)

      Item {
        id: coverArt
        anchors.fill: parent
        anchors.margins: Math.max(cover.borderLeft, 1)
        visible: root.loadedArt !== "" && artImage.status === Image.Ready
        // Rounded with the theme; a square theme or hidden card needs no mask FBO.
        layer.enabled: root.shown && visible && Style.cornerRadius > 0
        layer.smooth: true
        layer.effect: MultiEffect {
          maskEnabled: true
          maskSource: coverMask
        }

        // Decoded at the drawn size times the screen's pixel ratio, off the
        // GUI thread, and cropped to the square.
        SizedImage {
          id: artImage
          anchors.fill: parent
          crop: true
          url: root.loadedArt
        }
      }

      // The shape the cover is cut to, as the notification toasts round
      // their pictures.
      Rectangle {
        id: coverMask
        anchors.fill: coverArt
        visible: false
        layer.enabled: coverArt.layer.enabled
        radius: Math.max(0, Style.cornerRadius - cover.borderLeft)
        color: "black"
      }

      Text {
        textFormat: Text.PlainText
        anchors.centerIn: parent
        visible: !coverArt.visible
        text: "󰝚"
        color: root.mutedForeground
        font.family: root.fontFamily
        font.pixelSize: Math.round(cover.width * 0.3)
      }
    }

    // Nothing loaded: a small mark and a line, not an empty cover.
    Row {
      visible: !root.hasTrack
      width: parent.width
      spacing: Style.space(10)

      Text {
        id: idleGlyph
        textFormat: Text.PlainText
        anchors.verticalCenter: parent.verticalCenter
        text: "󰝚"
        color: root.mutedForeground
        font.family: root.fontFamily
        font.pixelSize: Style.font.iconLarge
      }

      Text {
        textFormat: Text.PlainText
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - idleGlyph.width - parent.spacing
        text: root.tr("nothingPlaying")
        color: root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.subtitle
        font.bold: true
        elide: Text.ElideRight
      }
    }

    Column {
      visible: root.hasTrack
      width: parent.width
      spacing: Style.space(4)

      MarqueeText {
        width: parent.width
        running: root.live
        text: root.title
        color: root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.subtitle
        font.bold: true
      }

      MarqueeText {
        width: parent.width
        running: root.live
        text: root.artist
        visible: text !== ""
        color: root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.body
      }

      MarqueeText {
        width: parent.width
        running: root.live
        text: root.album
        visible: text !== ""
        color: root.mutedForeground
        font.family: root.fontFamily
        font.pixelSize: Style.font.bodySmall
      }
    }

    Row {
      anchors.horizontalCenter: parent.horizontalCenter
      spacing: Style.space(12)
      // Transport controls read previous, play, next in every language, as
      // the shell's own media card does: they follow the direction of the
      // tape, not of the text.
      LayoutMirroring.enabled: false
      LayoutMirroring.childrenInherit: true

      TransportButton {
        anchors.verticalCenter: parent.verticalCenter
        glyph: "󰒮"
        tooltipText: root.tr("previous")
        enabled: !!root.player && root.player.canGoPrevious
        onClicked: Orchard.previous(root.player)
      }

      TransportButton {
        anchors.verticalCenter: parent.verticalCenter
        box: Style.space(44)
        glyphSize: Style.font.iconLarge
        glyph: root.playing ? "󰏤" : "󰐊"
        tooltipText: root.playing ? root.tr("pause") : root.tr("play")
        enabled: Orchard.canToggle(root.player)
        onClicked: Orchard.togglePlayback(root.player)
      }

      TransportButton {
        anchors.verticalCenter: parent.verticalCenter
        glyph: "󰒭"
        tooltipText: root.tr("next")
        enabled: !!root.player && root.player.canGoNext
        onClicked: Orchard.next(root.player)
      }
    }

    Item {
      id: progressRow
      visible: root.hasLength
      width: parent.width
      height: elapsedText.implicitHeight
      LayoutMirroring.enabled: false
      LayoutMirroring.childrenInherit: true

      readonly property string totalTime: Orchard.formatTime(root.length, root.digit)
      // Wide enough for the longest time this track shows, so the bar keeps
      // its length as the seconds change.
      TextMetrics {
        id: widest
        font: elapsedText.font
        text: progressRow.totalTime
      }
      readonly property real timeWidth: Math.ceil(widest.advanceWidth)

      Text {
        id: elapsedText
        textFormat: Text.PlainText
        anchors.left: parent.left
        anchors.verticalCenter: track.verticalCenter
        anchors.verticalCenterOffset: root.figureOffset
        width: progressRow.timeWidth
        horizontalAlignment: Text.AlignLeft
        text: Orchard.formatTime(root.position, root.digit)
        color: root.subtleForeground
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
        font.features: { "tnum": 1 }
      }

      Rectangle {
        id: track
        anchors.left: elapsedText.right
        anchors.right: totalText.left
        anchors.leftMargin: Style.space(8)
        anchors.rightMargin: Style.space(8)
        anchors.verticalCenter: parent.verticalCenter
        height: Math.max(Style.space(4), 3)
        color: Util.alpha(root.foreground, 0.25)

        Rectangle {
          anchors.left: parent.left
          height: parent.height
          width: parent.width * Orchard.progress(root.position, root.length)
          color: Commons.Color.accent
          Behavior on width {
            enabled: root.live
            NumberAnimation { duration: Style.duration(140); easing.type: Easing.OutCubic }
          }
        }
      }

      Text {
        id: totalText
        textFormat: Text.PlainText
        anchors.right: parent.right
        anchors.verticalCenter: track.verticalCenter
        anchors.verticalCenterOffset: root.figureOffset
        width: progressRow.timeWidth
        horizontalAlignment: Text.AlignRight
        text: progressRow.totalTime
        color: root.subtleForeground
        font: elapsedText.font
      }
    }

    PanelSeparator {
      foreground: root.foreground
    }

    Row {
      id: actions
      width: parent.width
      spacing: Style.space(8)
      readonly property real half: Math.floor((width - spacing) / 2)

      Button {
        width: actions.half
        height: Style.spacing.controlHeight
        iconText: "󰖲"
        text: root.tr("show")
        foreground: root.foreground
        bordered: true
        enabled: !!root.player
        onClicked: root.showRequested()
      }

      Button {
        width: actions.width - actions.half - actions.spacing
        height: Style.spacing.controlHeight
        iconText: "󰐥"
        text: root.tr("quit")
        foreground: root.foreground
        bordered: true
        enabled: !!root.player
        onClicked: root.quitRequested()
      }
    }
  }
}
