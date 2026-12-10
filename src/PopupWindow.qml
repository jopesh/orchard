import QtQuick
import QtWebEngine

// A window Apple's page opens itself, such as the Apple ID sign-in, sharing
// Orchard's profile so what it signs in stays signed in.
Window {
    id: popup
    property alias view: popupView
    required property WebEngineProfile profile
    signal newWindow(var request)

    width: 520
    height: 680
    visible: true
    color: theme.background
    title: popupView.title

    WebEngineView {
        id: popupView
        anchors.fill: parent
        profile: popup.profile
        backgroundColor: theme.background
        settings.autoLoadIconsForPage: false
        settings.pdfViewerEnabled: false
        onWindowCloseRequested: popup.destroy()
        onNewWindowRequested: request => popup.newWindow(request)
        onPermissionRequested: permission => permission.deny()
        onWebAuthUxRequested: request => {
            securityKey.active = true
            securityKey.item.show(request)
        }
        userScripts.collection: [{
            name: "orchard-passkeys",
            sourceUrl: Qt.resolvedUrl("qrc:/passkeys.js"),
            injectionPoint: WebEngineScript.DocumentCreation,
            worldId: WebEngineScript.MainWorld,
            runsOnSubFrames: true
        }]
    }

    // Made only if the sign-in asks for a security key.
    Loader {
        id: securityKey
        active: false
        sourceComponent: SecurityKeyDialog {
            rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
        }
    }

    onClosing: popup.destroy()
}
