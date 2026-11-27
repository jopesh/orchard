import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtWebEngine

ApplicationWindow {
    id: win
    width: 1200
    height: 800
    minimumWidth: 720
    minimumHeight: 480
    visible: true
    title: !player.hasTrack ? "Orchard" : player.artist === "" ? player.title : qsTr("%1 by %2").arg(player.title, player.artist)
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    property string loadError: ""

    // Apple Music is typed into (search), so no shortcut takes a bare key.
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+P"; onActivated: player.playPause() }
    Shortcut { sequence: "Ctrl+."; onActivated: player.next() }
    Shortcut { sequence: "Ctrl+,"; onActivated: player.previous() }
    Shortcut { sequence: "Alt+Left"; enabled: web.canGoBack; onActivated: web.goBack() }
    Shortcut { sequence: "Alt+Right"; enabled: web.canGoForward; onActivated: web.goForward() }
    Shortcut { sequence: "Ctrl+R"; onActivated: win.reload() }
    Shortcut { sequence: "F5"; onActivated: win.reload() }
    Shortcut { sequence: "Ctrl+="; onActivated: web.zoomFactor = Math.min(3, web.zoomFactor + 0.1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: web.zoomFactor = Math.max(0.5, web.zoomFactor - 0.1) }
    Shortcut { sequence: "Ctrl+0"; onActivated: web.zoomFactor = 1 }

    function reload() {
        loadError = ""
        web.reload()
    }

    // WCAG relative luminance; above 0.179, black text contrasts more than white.
    function luminance(c) {
        const lin = v => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b)
    }

    function isApple(url) {
        try {
            const parsed = new URL(url)
            return parsed.protocol === "https:"
                && (parsed.hostname === "apple.com" || parsed.hostname.endsWith(".apple.com"))
        } catch (e) {
            return false
        }
    }

    function isWeb(url) {
        const scheme = url.toString().split(":")[0].toLowerCase()
        return scheme === "https" || scheme === "http"
    }

    // Apple's own windows (the Apple ID sign-in, or one the page fills in
    // after opening it blank) open inside Orchard; a web link the user
    // clicked opens in the browser; anything else is dropped.
    function routeNewWindow(request) {
        const url = request.requestedUrl.toString()
        if (win.isApple(url) || url === "" || url === "about:blank") {
            const popup = popupWindow.createObject(win) as PopupWindow
            request.openIn(popup.view)
        } else if (request.userInitiated && win.isWeb(url)) {
            Qt.openUrlExternally(request.requestedUrl)
        }
    }

    Connections {
        target: player
        function onCommand(script) { web.runJavaScript(script) }
    }

    // A named, persistent profile, so the Apple ID sign-in survives restarts.
    WebEngineProfilePrototype {
        id: profilePrototype
        storageName: privateProfile ? "" : "orchard"
        persistentCookiesPolicy: WebEngineProfile.ForcePersistentCookies
        httpCacheType: WebEngineProfile.DiskHttpCache
    }
    // The prototype makes its profile only once it is complete, and a web
    // view handed no profile crashes, so the page is opened from onCompleted.
    property WebEngineProfile appleProfile: null

    Binding {
        when: win.appleProfile !== null
        target: win.appleProfile
        property: "httpAcceptLanguage"
        value: translator.language + ",en;q=0.8"
    }

    // Apple's page treats an unknown engine more warily than Chrome, which
    // this one is underneath.
    Component.onCompleted: {
        appleProfile = profilePrototype.instance()
        appleProfile.httpUserAgent = appleProfile.httpUserAgent.replace(/QtWebEngine\/\S+ /, "")
        web.profile = appleProfile
        web.url = player.startUrl
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // The header: page navigation on one side, what's playing on the other.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                color: theme.colors.lighter_background || theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 6
                    spacing: 2

                    HeaderButton {
                        objectName: "back"
                        glyph: win.rightToLeft ? "›" : "‹"
                        hint: qsTr("Back")
                        enabled: web.canGoBack
                        onClicked: web.goBack()
                    }
                    HeaderButton {
                        objectName: "forward"
                        glyph: win.rightToLeft ? "‹" : "›"
                        hint: qsTr("Forward")
                        enabled: web.canGoForward
                        onClicked: web.goForward()
                    }
                    HeaderButton {
                        objectName: "reload"
                        glyph: "↻"
                        hint: qsTr("Reload")
                        onClicked: win.reload()
                    }

                    Item { Layout.fillWidth: true }

                    Image {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        visible: player.hasTrack && player.artworkUrl !== ""
                        source: player.artworkUrl
                        sourceSize: Qt.size(56, 56)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    Label {
                        objectName: "nowPlaying"
                        Layout.maximumWidth: win.width * 0.45
                        visible: player.hasTrack
                        text: player.artist === "" ? player.title : qsTr("%1 by %2").arg(player.title, player.artist)
                        elide: Text.ElideRight
                        // Text from the page, never markup.
                        textFormat: Text.PlainText
                        color: theme.foreground
                    }
                    HeaderButton {
                        objectName: "playPause"
                        visible: player.hasTrack
                        glyph: player.playing ? "⏸" : "▶"
                        hint: player.playing ? qsTr("Pause") : qsTr("Play")
                        onClicked: player.playPause()
                    }
                    HeaderButton {
                        objectName: "helpButton"
                        glyph: "?"
                        hint: qsTr("Shortcuts")
                        onClicked: help.open()
                    }
                }
            }

            // Thin progress while a page loads.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 2
                color: "transparent"
                Rectangle {
                    height: parent.height
                    width: parent.width * web.loadProgress / 100
                    color: theme.accent
                    visible: web.loading
                }
            }

            // Says why Apple Music would only play previews, or isn't there at
            // all, rather than leaving a silent player.
            Rectangle {
                id: banner
                objectName: "banner"
                Layout.fillWidth: true
                Layout.preferredHeight: bannerRow.implicitHeight + 20
                visible: message !== ""
                color: theme.colors.red || "#c0392b"
                // Themes' reds run from dark to pastel, so the text picks
                // whichever of black and white reads on this one.
                readonly property color textColor: win.luminance(color) > 0.179 ? "black" : "white"
                readonly property string message: win.loadError !== ""
                    ? qsTr("Couldn't reach Apple Music: %1").arg(win.loadError)
                    : player.widevinePath === "" && !player.drmReady
                    ? qsTr("No Widevine module was found, so Apple Music can only play previews. Open Chromium once so it downloads one, then restart Orchard.")
                    : player.drmUnavailable
                    ? qsTr("This engine can't play protected music, so Apple Music can only play previews.")
                    : ""

                RowLayout {
                    id: bannerRow
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12

                    Label {
                        objectName: "bannerText"
                        Layout.fillWidth: true
                        text: banner.message
                        wrapMode: Text.Wrap
                        color: banner.textColor
                    }
                    Button {
                        visible: win.loadError !== ""
                        text: qsTr("Retry")
                        flat: true
                        Material.foreground: banner.textColor
                        Material.roundedScale: theme.radius
                        onClicked: win.reload()
                    }
                }
            }

            WebEngineView {
                id: web
                objectName: "web"
                Layout.fillWidth: true
                Layout.fillHeight: true
                backgroundColor: theme.background

                // Apple's sign-in runs in a frame of its own, so the passkey
                // answer goes into every frame.
                userScripts.collection: [{
                    name: "orchard-passkeys",
                    sourceUrl: Qt.resolvedUrl("qrc:/passkeys.js"),
                    injectionPoint: WebEngineScript.DocumentCreation,
                    worldId: WebEngineScript.MainWorld,
                    runsOnSubFrames: true
                }, {
                    name: "orchard-bridge",
                    sourceUrl: Qt.resolvedUrl("qrc:/bridge.js"),
                    injectionPoint: WebEngineScript.DocumentReady,
                    worldId: WebEngineScript.MainWorld,
                    runsOnSubFrames: false
                }]

                // Only Apple's page speaks for the player.
                onJavaScriptConsoleMessage: (level, message, lineNumber, sourceID) => {
                    if (win.isApple(web.url))
                        player.handleConsoleMessage(message)
                }

                onRenderProcessTerminated: (terminationStatus, exitCode) => {
                    player.pageReset()
                    if (terminationStatus !== WebEngineView.NormalTerminationStatus)
                        win.loadError = qsTr("The page stopped unexpectedly.")
                }

                onLoadingChanged: loadingInfo => {
                    if (loadingInfo.status === WebEngineLoadingInfo.LoadSucceededStatus) {
                        win.loadError = ""
                    } else if (loadingInfo.status === WebEngineLoadingInfo.LoadFailedStatus
                               && loadingInfo.errorDomain !== WebEngineLoadingInfo.NoErrorDomain
                               && loadingInfo.errorCode !== -3) {
                        // -3 is a load the page itself cancelled for another.
                        win.loadError = loadingInfo.errorString
                    }
                }

                onNewWindowRequested: request => win.routeNewWindow(request)

                onPermissionRequested: permission => permission.deny()

                onContextMenuRequested: request => {
                    // Only links and text get a menu; Chromium's full one
                    // (inspect, view source) is no use here.
                    request.accepted = request.linkUrl.toString() === "" && request.selectedText === ""
                }
            }
        }
    }

    Component {
        id: popupWindow
        PopupWindow {
            profile: win.appleProfile
            onNewWindow: request => win.routeNewWindow(request)
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Ctrl+P", action: qsTr("Play or pause") },
                    { keys: "Ctrl+.", action: qsTr("Next track") },
                    { keys: "Ctrl+,", action: qsTr("Previous track") },
                    { keys: "Alt+← / Alt+→", action: qsTr("Back and forward") },
                    { keys: "Ctrl+R / F5", action: qsTr("Reload") },
                    { keys: "Ctrl+= / Ctrl+- / Ctrl+0", action: qsTr("Zoom in, out, and reset") },
                    { keys: "F1 / Ctrl+?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Ctrl+Q / Ctrl+W", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 180
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
