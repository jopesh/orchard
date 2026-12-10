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
    // The first page has finished loading.
    property bool landed: false

    // Apple Music is typed into (search), so no shortcut takes a bare key.
    Shortcut { sequence: "F1"; onActivated: win.toggleHelp() }
    Shortcut { sequence: "Ctrl+?"; onActivated: win.toggleHelp() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.quit() }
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
    Shortcut { sequence: "Ctrl+Tab"; onActivated: win.switchPlayer() }

    // Closing the window (Ctrl+W, or the compositor's close) only hides it, so
    // the music plays on and the page stays where it was. The bar's Orchard
    // widget, or launching Orchard again, brings it back through MPRIS's Raise,
    // which calls present(). Only quit() lets the close through, because Qt
    // closes every window on the way out and a refused close stops the quit.
    property bool quitting: false

    onClosing: close => {
        if (!win.quitting) {
            close.accepted = false
            win.hide()
        }
    }

    function present() {
        win.wake()
        win.show()
        win.raise()
        win.requestActivate()
    }

    // Ctrl+Q and MPRIS's Quit.
    function quit() {
        quitting = true
        Qt.quit()
    }

    function reload() {
        loadError = ""
        win.wake()
        web.reload()
    }

    // The shortcuts and the security key dialog are made the first time
    // they're needed, not on the way to the page.
    function toggleHelp() {
        helpLoader.active = true
        const help = helpLoader.item as Popup
        help.opened ? help.close() : help.open()
    }

    function showSecurityKey(request) {
        securityKeyLoader.active = true
        securityKeyLoader.item.show(request)
    }

    // A page nobody sees or hears rests. After a minute it is frozen: no
    // scripts, timers or layout. After half an hour it is discarded, which
    // frees its renderer, a gigabyte or more for Apple's page. Chromium's
    // recommendedState keeps one that just played, or is still loading, or
    // has a sign-in window open, from resting deeper than is safe.
    readonly property bool idle: !win.visible && !player.playing
    property int restCheck: 60 * 1000
    property int discardAfter: 30 * 60 * 1000

    Timer {
        id: rest
        property int idleFor: 0
        interval: win.restCheck
        repeat: true
        running: win.idle && web.lifecycleState !== WebEngineView.LifecycleState.Discarded
        onRunningChanged: idleFor = 0
        onTriggered: {
            idleFor += interval
            const wanted = idleFor >= win.discardAfter ? WebEngineView.LifecycleState.Discarded
                                                       : WebEngineView.LifecycleState.Frozen
            const state = Math.min(wanted, web.recommendedState)
            if (state > web.lifecycleState)
                web.lifecycleState = state
        }
    }

    // Showing the window, or a command from the keyboard, MPRIS or the bar,
    // wakes the page. A discarded one loads again first, so its commands
    // wait until the bridge is back.
    property var pendingCommands: []

    function wake() {
        if (web.lifecycleState !== WebEngineView.LifecycleState.Active)
            web.lifecycleState = WebEngineView.LifecycleState.Active
    }

    onVisibleChanged: if (visible) wake()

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

    // Apple Music and Apple Music Classical are two web players on one
    // Apple ID; the window shows one at a time.
    readonly property bool classical: win.hostOf(web.url) === "classical.music.apple.com"

    function hostOf(url) {
        try {
            return new URL(url.toString()).hostname
        } catch (e) {
            return ""
        }
    }

    // The other player's start, in the same storefront and language, so the
    // switch skips Apple's redirect to them when it can.
    function switchTarget(url, toClassical) {
        let path = "/", language = ""
        try {
            const parsed = new URL(url.toString())
            const storefront = /^\/([a-z]{2})(\/|$)/.exec(parsed.pathname)
            if (storefront)
                path = "/" + storefront[1]
            language = parsed.searchParams.get("l") || ""
        } catch (e) {
        }
        return "https://" + (toClassical ? "classical.music.apple.com" : "music.apple.com") + path
            + (/^[a-z]{2}(-[A-Za-z]{2,4})?$/.test(language) ? "?l=" + language : "")
    }

    // Leaving a player ends what it plays, as quitting one of Apple's apps
    // does. Where it lands is kept, so the next launch opens that player.
    function switchPlayer() {
        const target = win.switchTarget(web.url, !win.classical)
        win.loadError = ""
        win.landed = false
        win.wake()
        web.url = target
    }

    // Where Apple's sidebar puts its logo and where its items end, in CSS
    // pixels, as layout.js reports them. Empty until it does, and on a page
    // without Apple's sidebar, where the buttons keep their old place.
    property var sidebar: ({})

    function handleLayoutMessage(message) {
        let layout = {}
        try {
            layout = JSON.parse(message.slice("orchard-layout:".length))
        } catch (e) {
        }
        const fits = v => typeof v === "number" && isFinite(v) && v >= 0 && v <= 10000
        win.sidebar = layout && ["logoLeft", "logoRight", "logoMiddle", "itemsLeft", "itemsRight"].every(k => fits(layout[k]))
            ? { rtl: layout.rtl === true, logoLeft: layout.logoLeft, logoRight: layout.logoRight,
                logoMiddle: layout.logoMiddle, itemsLeft: layout.itemsLeft, itemsRight: layout.itemsRight }
            : ({})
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

    // A theme switch restyles the page that is open; new pages get the
    // script as they are created.
    Connections {
        target: pageTheme
        function onScriptChanged() { web.runJavaScript(pageTheme.script, WebEngineScript.ApplicationWorld) }
    }

    Connections {
        target: player
        function onCommand(script) {
            if (web.lifecycleState === WebEngineView.LifecycleState.Discarded) {
                win.pendingCommands = win.pendingCommands.concat([script])
                win.wake()
                return
            }
            win.wake()
            web.runJavaScript(script)
        }
        // The bridge reports the player's state once it has hooked MusicKit.
        function onStateChanged() {
            if (!player.connected || win.pendingCommands.length === 0)
                return
            const scripts = win.pendingCommands
            win.pendingCommands = []
            for (const script of scripts)
                web.runJavaScript(script)
        }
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

            // No header: Apple's own player shows what's playing, and the
            // keyboard does the rest. A hairline in the accent shows loading.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 2
                color: theme.background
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
                Layout.preferredHeight: bannerLoader.item ? bannerLoader.item.implicitHeight + 20 : 0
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

                // Only built when there is something to warn about, so a clean
                // launch skips the Material Button and Label inside it.
                Loader {
                    id: bannerLoader
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    active: banner.visible
                    sourceComponent: RowLayout {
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
            }

            WebEngineView {
                id: web
                objectName: "web"
                Layout.fillWidth: true
                Layout.fillHeight: true
                backgroundColor: theme.background
                // Qt WebEngine tells Chromium the page is hidden only when the
                // view is, not when its window is, so a window hidden into the
                // bar would go on drawing a page nobody sees. Hidden, Chromium
                // stops drawing it, as for a background tab: the music plays on,
                // and scripts, the player's commands among them, still run.
                visible: win.visible
                // Orchard shows no favicon or PDF viewer; DNS prefetch warms
                // Apple's CDN and API hosts while the document loads.
                settings.autoLoadIconsForPage: false
                settings.pdfViewerEnabled: false
                settings.dnsPrefetchEnabled: true

                // Apple's sign-in runs in a frame of its own, so the passkey
                // answer goes into every frame.
                userScripts.collection: [{
                    name: "orchard-theme",
                    sourceCode: pageTheme.script,
                    injectionPoint: WebEngineScript.DocumentCreation,
                    worldId: WebEngineScript.ApplicationWorld,
                    runsOnSubFrames: false
                }, {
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
                }, {
                    name: "orchard-layout",
                    sourceUrl: Qt.resolvedUrl("qrc:/layout.js"),
                    injectionPoint: WebEngineScript.DocumentReady,
                    worldId: WebEngineScript.ApplicationWorld,
                    runsOnSubFrames: false
                }]

                // Only Apple's page speaks for the player. Apple logs a lot,
                // so the cheap prefix check goes before parsing the URL.
                onJavaScriptConsoleMessage: (level, message, lineNumber, sourceID) => {
                    if (message.startsWith("orchard-bridge:") && win.isApple(web.url))
                        player.handleConsoleMessage(message)
                    else if (message.startsWith("orchard-layout:") && win.isApple(web.url))
                        win.handleLayoutMessage(message)
                }

                // Apple's two-factor step with a security key.
                onWebAuthUxRequested: request => win.showSecurityKey(request)

                onRenderProcessTerminated: (terminationStatus, exitCode) => {
                    // A discarded page's renderer goes on purpose, and what
                    // it was playing stays in the bar until it wakes.
                    if (web.lifecycleState === WebEngineView.LifecycleState.Discarded)
                        return
                    player.pageReset()
                    if (terminationStatus !== WebEngineView.NormalTerminationStatus)
                        win.loadError = qsTr("The page stopped unexpectedly.")
                }

                onLoadingChanged: loadingInfo => {
                    if (loadingInfo.status === WebEngineLoadingInfo.LoadSucceededStatus) {
                        win.loadError = ""
                        // The page Apple's root led to, opened directly next
                        // time, past the redirect.
                        if (!win.landed) {
                            win.landed = true
                            startPage.landed(loadingInfo.url)
                        }
                    } else if (loadingInfo.status === WebEngineLoadingInfo.LoadFailedStatus
                               && loadingInfo.errorDomain !== WebEngineLoadingInfo.NoErrorDomain
                               && loadingInfo.errorCode !== -3) {
                        // -3 is a load the page itself cancelled for another.
                        win.loadError = loadingInfo.errorString
                        // Commands waiting for a page that didn't come back
                        // would otherwise run whenever it finally does.
                        win.pendingCommands = []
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

        // Back and forward, and the switch to the other player, floating in
        // the empty end of the row Apple's logo sits in: centred on the logo,
        // ending where the sidebar's items end, and never over the logo.
        // Until Apple's page says where those are, the sidebar is taken as
        // 260 CSS pixels wide with its logo row centred 42 down. Everything
        // scales with the zoom. The arrows show once there is somewhere to go.
        Rectangle {
            id: history
            objectName: "history"
            readonly property real cssPixel: web.zoomFactor
            readonly property var sidebar: win.sidebar
            readonly property bool measured: sidebar.logoRight !== undefined
            readonly property real gap: 8 * cssPixel
            x: !measured ? (win.rightToLeft ? parent.width - 260 * cssPixel + 12 : 260 * cssPixel - width - 12)
               : sidebar.rtl ? Math.min(sidebar.itemsLeft * cssPixel, sidebar.logoLeft * cssPixel - gap - width)
               : Math.max(sidebar.itemsRight * cssPixel - width, sidebar.logoRight * cssPixel + gap)
            y: web.y + (measured ? sidebar.logoMiddle : 42) * cssPixel - height / 2
            width: historyRow.implicitWidth + 6
            height: 30
            radius: height / 2
            color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)
            border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.1)
            readonly property bool hasHistory: web.canGoBack || web.canGoForward

            Row {
                id: historyRow
                anchors.centerIn: parent
                spacing: 0

                Repeater {
                    model: [
                        { name: "historyBack", label: qsTr("Back"), forward: false },
                        { name: "historyForward", label: qsTr("Forward"), forward: true }
                    ]
                    delegate: ItemDelegate {
                        id: arrow
                        required property var modelData
                        objectName: modelData.name
                        visible: history.hasHistory
                        width: 26
                        height: 26
                        padding: 0
                        enabled: modelData.forward ? web.canGoForward : web.canGoBack
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: true
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: modelData.label
                        Accessible.name: modelData.label
                        onClicked: modelData.forward ? web.goForward() : web.goBack()

                        background: Rectangle {
                            radius: height / 2
                            color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b,
                                           arrow.pressed ? 0.16 : arrow.hovered && arrow.enabled ? 0.1 : 0)
                        }
                        // A chevron pointing back or forward, mirrored for a
                        // right-to-left language like the rest of the window.
                        contentItem: Canvas {
                            id: chevron
                            readonly property bool pointsRight: arrow.modelData.forward !== win.rightToLeft
                            readonly property color ink: theme.foreground
                            opacity: arrow.enabled ? 1 : 0.35
                            onPointsRightChanged: requestPaint()
                            onInkChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.reset()
                                const cx = width / 2, cy = height / 2, d = pointsRight ? 1 : -1
                                ctx.strokeStyle = ink
                                ctx.lineWidth = 1.8
                                ctx.lineCap = "round"
                                ctx.lineJoin = "round"
                                ctx.beginPath()
                                ctx.moveTo(cx - 2.5 * d, cy - 5)
                                ctx.lineTo(cx + 2.5 * d, cy)
                                ctx.lineTo(cx - 2.5 * d, cy + 5)
                                ctx.stroke()
                            }
                        }
                    }
                }

                Rectangle {
                    visible: history.hasHistory
                    anchors.verticalCenter: parent.verticalCenter
                    width: 1
                    height: 16
                    color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.15)
                }

                ItemDelegate {
                    id: playerSwitch
                    objectName: "playerSwitch"
                    readonly property string label: win.classical ? qsTr("Switch to Apple Music")
                                                                  : qsTr("Switch to Apple Music Classical")
                    width: 26
                    height: 26
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    hoverEnabled: true
                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: label
                    Accessible.name: label
                    onClicked: win.switchPlayer()

                    background: Rectangle {
                        radius: height / 2
                        color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b,
                                       playerSwitch.pressed ? 0.16 : playerSwitch.hovered ? 0.1 : 0)
                    }
                    // Two arrows passing each other: one player for the other.
                    contentItem: Canvas {
                        readonly property color ink: theme.foreground
                        onInkChanged: requestPaint()
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.reset()
                            const cx = width / 2, cy = height / 2
                            ctx.strokeStyle = ink
                            ctx.lineWidth = 1.6
                            ctx.lineCap = "round"
                            ctx.lineJoin = "round"
                            ctx.beginPath()
                            ctx.moveTo(cx - 5, cy - 3)
                            ctx.lineTo(cx + 5, cy - 3)
                            ctx.moveTo(cx + 2.5, cy - 5.5)
                            ctx.lineTo(cx + 5, cy - 3)
                            ctx.lineTo(cx + 2.5, cy - 0.5)
                            ctx.moveTo(cx + 5, cy + 3)
                            ctx.lineTo(cx - 5, cy + 3)
                            ctx.moveTo(cx - 2.5, cy + 0.5)
                            ctx.lineTo(cx - 5, cy + 3)
                            ctx.lineTo(cx - 2.5, cy + 5.5)
                            ctx.stroke()
                        }
                    }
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

    Loader {
        id: securityKeyLoader
        active: false
        sourceComponent: SecurityKeyDialog {
            rightToLeft: win.rightToLeft
        }
    }

    Loader {
        id: helpLoader
        active: false
        sourceComponent: Popup {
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
                        { keys: "Ctrl+Tab", action: qsTr("Switch between Apple Music and Classical") },
                        { keys: "Ctrl+R / F5", action: qsTr("Reload") },
                        { keys: "Ctrl+= / Ctrl+- / Ctrl+0", action: qsTr("Zoom in, out, and reset") },
                        { keys: "F1 / Ctrl+?", action: qsTr("Show or hide the shortcuts") },
                        { keys: "Ctrl+W", action: qsTr("Hide to the bar") },
                        { keys: "Ctrl+Q", action: qsTr("Quit") }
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
}
