import QtQuick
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

  signal showRequested()
  signal quitRequested()
  signal closeRequested()

  readonly property bool playing: !!player && !!player.isPlaying
  readonly property string title: player ? Orchard.clean(player.trackTitle) : ""
  readonly property string artist: player ? Orchard.clean(player.trackArtist) : ""
  readonly property string album: player ? Orchard.clean(player.trackAlbum) : ""
  readonly property string art: player ? Orchard.artUrl(player.trackArtUrl) : ""
  readonly property bool hasLength: !!player && !!player.lengthSupported && player.length > 0
  readonly property real length: hasLength ? player.length : 0
  // Quickshell works out the position when asked; it is asked again each
  // time positionChanged is emitted, which the tick below does.
  readonly property real position: hasLength && player.positionSupported ? player.position : 0

  function tr(key) { return root.translations ? root.translations.t(key) : key }
  function digit(n) { return Commons.I18n.formatNumber(n) }

  implicitWidth: Style.space(320)
  implicitHeight: column.implicitHeight

  focus: true
  Keys.onEscapePressed: root.closeRequested()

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

  Column {
    id: column
    width: parent.width
    spacing: Style.space(10)

    Row {
      spacing: Style.space(10)
      width: parent.width

      BorderSurface {
        id: artFrame
        width: Style.space(64)
        height: Style.space(64)
        radius: Style.cornerRadius
        color: Style.normalFillFor(root.foreground, Commons.Color.accent)
        borderSpec: Border.controlSpec("normal", root.foreground, Commons.Color.accent)
        clip: true

        SizedImage {
          id: artImage
          anchors.fill: parent
          anchors.margins: Style.space(2)
          crop: true
          url: root.art
          visible: root.art !== "" && status === Image.Ready
        }

        Text {
          textFormat: Text.PlainText
          anchors.centerIn: parent
          visible: !artImage.visible
          text: "󰝚"
          color: root.foreground
          font.family: root.fontFamily
          font.pixelSize: Style.font.displayLarge
        }
      }

      Column {
        spacing: Style.space(4)
        width: parent.width - artFrame.width - parent.spacing
        anchors.verticalCenter: parent.verticalCenter

        Text {
          textFormat: Text.PlainText
          text: root.title || root.tr("nothingPlaying")
          color: root.foreground
          font.family: root.fontFamily
          font.pixelSize: Style.font.subtitle
          font.bold: true
          elide: Text.ElideRight
          maximumLineCount: 1
          width: parent.width
        }

        Text {
          textFormat: Text.PlainText
          text: root.artist
          visible: text !== ""
          color: Qt.darker(root.foreground, 1.3)
          font.family: root.fontFamily
          font.pixelSize: Style.font.bodySmall
          elide: Text.ElideRight
          maximumLineCount: 1
          width: parent.width
        }

        Text {
          textFormat: Text.PlainText
          text: root.album
          visible: text !== ""
          color: Qt.darker(root.foreground, 1.6)
          font.family: root.fontFamily
          font.pixelSize: Style.font.caption
          elide: Text.ElideRight
          maximumLineCount: 1
          width: parent.width
        }
      }
    }

    Row {
      anchors.horizontalCenter: parent.horizontalCenter
      spacing: Style.space(6)
      // Transport controls read previous, play, next in every language, as
      // the shell's own media card does: they follow the direction of the
      // tape, not of the text.
      LayoutMirroring.enabled: false
      LayoutMirroring.childrenInherit: true

      Button {
        iconText: "󰒮"
        tooltipText: root.tr("previous")
        foreground: root.foreground
        horizontalPadding: Style.spacing.controlPaddingX
        verticalPadding: Style.spacing.controlPaddingY
        enabled: !!root.player && root.player.canGoPrevious
        opacity: enabled ? 1.0 : 0.4
        onClicked: if (root.player && root.player.canGoPrevious) root.player.previous()
      }

      Button {
        iconText: root.playing ? "󰏤" : "󰐊"
        tooltipText: root.playing ? root.tr("pause") : root.tr("play")
        foreground: root.foreground
        horizontalPadding: Style.spacing.panelGap
        verticalPadding: Style.spacing.controlPaddingY
        iconSize: Style.font.iconLarge
        enabled: Orchard.canToggle(root.player)
        opacity: enabled ? 1.0 : 0.4
        onClicked: Orchard.togglePlayback(root.player)
      }

      Button {
        iconText: "󰒭"
        tooltipText: root.tr("next")
        foreground: root.foreground
        horizontalPadding: Style.spacing.controlPaddingX
        verticalPadding: Style.spacing.controlPaddingY
        enabled: !!root.player && root.player.canGoNext
        opacity: enabled ? 1.0 : 0.4
        onClicked: if (root.player && root.player.canGoNext) root.player.next()
      }
    }

    Row {
      id: progressRow
      visible: root.hasLength
      width: parent.width
      spacing: Style.space(8)
      LayoutMirroring.enabled: false
      LayoutMirroring.childrenInherit: true

      readonly property real timeWidth: Math.max(elapsedMetrics.advanceWidth, totalText.implicitWidth)

      TextMetrics {
        id: elapsedMetrics
        font: totalText.font
        // Room for the widest elapsed time this track can show, so the bar
        // doesn't shift as the seconds change.
        text: Orchard.formatTime(root.length, root.digit).replace(/[0-9]/g, "0")
      }

      Text {
        textFormat: Text.PlainText
        width: progressRow.timeWidth
        horizontalAlignment: Text.AlignRight
        anchors.verticalCenter: parent.verticalCenter
        text: Orchard.formatTime(root.position, root.digit)
        color: Qt.darker(root.foreground, 1.3)
        font: totalText.font
      }

      Rectangle {
        id: track
        width: parent.width - progressRow.timeWidth * 2 - parent.spacing * 2
        height: Math.max(Style.space(4), 3)
        anchors.verticalCenter: parent.verticalCenter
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
        width: progressRow.timeWidth
        anchors.verticalCenter: parent.verticalCenter
        text: Orchard.formatTime(root.length, root.digit)
        color: Qt.darker(root.foreground, 1.3)
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
      }
    }

    PanelSeparator {
      foreground: root.foreground
    }

    Row {
      width: parent.width
      spacing: Style.space(6)

      Button {
        width: (parent.width - parent.spacing) / 2
        iconText: "󰖲"
        text: root.tr("show")
        foreground: root.foreground
        bordered: true
        enabled: !!root.player
        onClicked: root.showRequested()
      }

      Button {
        width: (parent.width - parent.spacing) / 2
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
