import QtQuick
import qs.Commons
import qs.Commons as Commons
import "Orchard.js" as Orchard

// One line of plain text that scrolls when it doesn't fit. It waits, scrolls
// one full turn at a steady pace with a gap before the text comes round
// again, and waits again. Text that fits never moves.
//
// It scrolls only while `running` (the card is open) and animations are on;
// otherwise a long line is elided as before.
Item {
  id: marquee

  property string text: ""
  property color color: Commons.Color.popups.text
  property alias font: still.font
  property bool running: true

  // Points per second, scaled with the shell; the pause before each turn.
  property real speed: Style.space(30)
  property int pause: 2000
  property real gap: Style.space(36)

  // The line's full width, measured only while the marquee could run.
  TextMetrics { id: metrics; font: still.font; text: marquee.running && marquee.visible ? marquee.text : "" }
  readonly property real textWidth: Math.ceil(metrics.advanceWidth)

  readonly property bool overflowing: textWidth > width + 0.5
  // Style.duration is 0 with `omarchy toggle animations` off: elide then.
  readonly property bool scrolling: running && visible && overflowing && width > 0 && Style.duration(1) > 0
  readonly property bool rtl: Commons.I18n.rightToLeft
  // One turn: the text and the gap, after which the copy sits where the
  // text started.
  readonly property real distance: textWidth + gap
  property real offset: 0

  implicitHeight: still.implicitHeight

  // At rest, or when it fits: the line as it always was.
  Text {
    id: still
    visible: !marquee.scrolling
    width: marquee.width
    textFormat: Text.PlainText
    text: marquee.text
    color: marquee.color
    horizontalAlignment: Text.AlignLeft
    elide: Text.ElideRight
    maximumLineCount: 1
  }

  // Only built while a line actually overflows and scrolls, so lines that fit
  // (or sit in a closed card) don't keep two extra Text items shaped.
  Loader {
    anchors.fill: parent
    active: marquee.scrolling
    sourceComponent: Item {
      id: viewport
      clip: true

      Text {
        id: lead
        textFormat: Text.PlainText
        text: marquee.text
        color: marquee.color
        font: still.font
        x: marquee.rtl ? viewport.width - marquee.textWidth + marquee.offset : -marquee.offset
      }

      // The copy that follows the text in, so a turn ends where it began.
      Text {
        textFormat: Text.PlainText
        text: marquee.text
        color: marquee.color
        font: still.font
        x: marquee.rtl ? lead.x - marquee.distance : lead.x + marquee.distance
      }
    }
  }

  SequentialAnimation {
    id: turn
    running: marquee.scrolling
    loops: Animation.Infinite
    PauseAnimation { duration: marquee.pause }
    // Constant motion, so linear.
    NumberAnimation {
      target: marquee
      property: "offset"
      from: 0
      to: marquee.distance
      duration: Orchard.marqueeDuration(marquee.distance, marquee.speed)
    }
    PropertyAction { target: marquee; property: "offset"; value: 0 }
  }

  // A new track, or a width or font change, starts the turn over from the
  // beginning instead of jumping to wherever the old one was.
  function restart() {
    offset = 0
    if (scrolling) turn.restart()
  }
  onTextChanged: restart()
  onDistanceChanged: restart()
  onWidthChanged: restart()
  onScrollingChanged: if (!scrolling) offset = 0
}
