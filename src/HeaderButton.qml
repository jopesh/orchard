import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A small flat button in the header, with a glyph for its face and its
// action as a tooltip.
ToolButton {
    id: button
    property string glyph
    property string hint

    implicitWidth: 36
    implicitHeight: 36
    focusPolicy: Qt.NoFocus
    Material.roundedScale: theme.radius
    ToolTip.visible: hovered && hint !== ""
    ToolTip.text: hint
    ToolTip.delay: 600

    contentItem: Label {
        text: button.glyph
        font.pixelSize: 18
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: theme.foreground
        opacity: button.enabled ? 1 : 0.35
    }
}
