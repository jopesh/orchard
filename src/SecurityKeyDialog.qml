import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtWebEngine

// Walks through a security key (FIDO) sign-in: Qt WebEngine talks to the key,
// but leaves every prompt to the app, so without this Apple's two-factor step
// waits forever. Each state of the request gets its own words; the page
// carries on once the request completes.
Popup {
    id: dialog
    objectName: "securityKey"

    // The WebEngineWebAuthUxRequest being answered; tests hand in a fake.
    property var request: null
    property bool rightToLeft: false
    // What the request says, copied in follow() on every state change and
    // never bound to it. Qt deletes what answers these the moment the request
    // ends, before it announces the end, so a binding that reads the request
    // then crashes the app. The PIN request also changes without a signal, so
    // a binding would keep the empty one from before the key asked (reason
    // Set, "choose a new PIN").
    property int state: -1
    property string site: ""
    property var userNames: []
    property int failureReason: -1
    property var pin: null

    readonly property bool collectingPin: state === WebEngineWebAuthUxRequest.WebAuthUxState.CollectPin
    readonly property bool settingPin: collectingPin && pin
        && pin.reason !== WebEngineWebAuthUxRequest.PinEntryReason.Challenge
    readonly property bool choosing: state === WebEngineWebAuthUxRequest.WebAuthUxState.SelectAccount
    readonly property bool failed: state === WebEngineWebAuthUxRequest.WebAuthUxState.RequestFailed

    function show(next) {
        // A new request replaces one still waiting, which is declined rather
        // than left without anything on screen to answer it.
        if (request && request !== next)
            request.cancel()
        request = next
        follow()
    }

    // Opens for a state that needs the user, closes once the request is over.
    function follow() {
        const now = request ? request.state : -1
        if (now === -1 || now === WebEngineWebAuthUxRequest.WebAuthUxState.Completed
            || now === WebEngineWebAuthUxRequest.WebAuthUxState.Cancelled) {
            forget()
            close()
            return
        }
        // The last PIN request outlives the step that asked for it, so outside
        // that step it would leave "Wrong PIN" under "Touch your key".
        const asked = now === WebEngineWebAuthUxRequest.WebAuthUxState.CollectPin ? request.pinRequest : null
        pin = asked ? { reason: asked.reason, error: asked.error,
                        remainingAttempts: asked.remainingAttempts, minPinLength: asked.minPinLength } : null
        site = request.relyingPartyId
        userNames = now === WebEngineWebAuthUxRequest.WebAuthUxState.SelectAccount ? request.userNames : []
        failureReason = now === WebEngineWebAuthUxRequest.WebAuthUxState.RequestFailed ? request.requestFailureReason : -1
        // A PIN half typed before a timeout isn't kept for the next try.
        if (now !== WebEngineWebAuthUxRequest.WebAuthUxState.CollectPin) {
            pinField.text = ""
            confirmField.text = ""
        }
        state = now
        open()
        if (collectingPin)
            pinField.forceActiveFocus()
    }

    function submitPin() {
        if (pinField.text === "" || (settingPin && pinField.text !== confirmField.text))
            return
        const text = pinField.text
        pinField.text = ""
        confirmField.text = ""
        if (request)
            request.setPin(text)
    }

    function forget() {
        request = null
        pinField.text = ""
        confirmField.text = ""
        state = -1
        pin = null
        userNames = []
        failureReason = -1
    }

    // Closing by Escape or a click outside declines the request, the answer
    // that gives nothing away.
    function dismiss() {
        const pending = request
        forget()
        close()
        if (pending)
            pending.cancel()
    }

    Connections {
        target: dialog.request
        ignoreUnknownSignals: true
        function onStateChanged() { dialog.follow() }
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(420, (parent ? parent.width : 420) - 32)
    modal: true
    focus: true
    padding: 24
    closePolicy: Popup.NoAutoClose
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        radius: theme.radius
    }

    readonly property string heading: {
        switch (state) {
        case WebEngineWebAuthUxRequest.WebAuthUxState.SelectAccount:
            return qsTr("Choose an account")
        case WebEngineWebAuthUxRequest.WebAuthUxState.CollectPin:
            if (!pin || pin.reason === WebEngineWebAuthUxRequest.PinEntryReason.Challenge)
                return qsTr("Enter your security key's PIN")
            return pin.reason === WebEngineWebAuthUxRequest.PinEntryReason.Change
                ? qsTr("Change your security key's PIN") : qsTr("Set a PIN for your security key")
        case WebEngineWebAuthUxRequest.WebAuthUxState.FinishTokenCollection:
            return qsTr("Touch your security key")
        case WebEngineWebAuthUxRequest.WebAuthUxState.RequestFailed:
            return qsTr("Your security key didn't work")
        default:
            return qsTr("Insert your security key")
        }
    }

    readonly property string message: {
        switch (state) {
        case WebEngineWebAuthUxRequest.WebAuthUxState.SelectAccount:
            return qsTr("Your key holds more than one account for %1.").arg(site)
        case WebEngineWebAuthUxRequest.WebAuthUxState.CollectPin:
            return ""
        case WebEngineWebAuthUxRequest.WebAuthUxState.FinishTokenCollection:
            return qsTr("Touch your key to sign in to %1.").arg(site)
        case WebEngineWebAuthUxRequest.WebAuthUxState.RequestFailed:
            return failureText(failureReason)
        default:
            return qsTr("Plug in your security key and touch it to sign in to %1.").arg(site)
        }
    }

    function failureText(reason) {
        switch (reason) {
        case WebEngineWebAuthUxRequest.RequestFailureReason.Timeout:
            return qsTr("The key wasn't touched in time.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.KeyNotRegistered:
            return qsTr("This key isn't registered with your account. Try another key.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.KeyAlreadyRegistered:
            return qsTr("This key is already registered with your account.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.SoftPinBlock:
            return qsTr("Too many wrong PINs. Unplug the key, plug it back in, and try again.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.HardPinBlock:
            return qsTr("The key is locked after too many wrong PINs, and has to be reset.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.AuthenticatorRemovedDuringPinEntry:
            return qsTr("The key was unplugged before the PIN was entered.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.StorageFull:
            return qsTr("The key has no room left for another account.")
        case WebEngineWebAuthUxRequest.RequestFailureReason.UserConsentDenied:
        case WebEngineWebAuthUxRequest.RequestFailureReason.WinUserCancelled:
            return qsTr("The request was declined.")
        default:
            return qsTr("This key can't do what the site asks for. Try another key.")
        }
    }

    readonly property string pinError: {
        if (!pin)
            return ""
        switch (pin.error) {
        case WebEngineWebAuthUxRequest.PinEntryError.WrongPin:
            return pin.reason === WebEngineWebAuthUxRequest.PinEntryReason.Challenge && pin.remainingAttempts > 0
                ? qsTr("Wrong PIN. %Ln attempts left.", "", pin.remainingAttempts) : qsTr("Wrong PIN.")
        case WebEngineWebAuthUxRequest.PinEntryError.TooShort:
            return qsTr("The PIN needs at least %Ln characters.", "", pin.minPinLength)
        case WebEngineWebAuthUxRequest.PinEntryError.InvalidCharacters:
            return qsTr("The PIN has characters the key doesn't accept.")
        case WebEngineWebAuthUxRequest.PinEntryError.SameAsCurrentPin:
            return qsTr("The new PIN has to differ from the current one.")
        case WebEngineWebAuthUxRequest.PinEntryError.InternalUvLocked:
            return qsTr("The key's built-in check is locked, so enter its PIN instead.")
        default:
            return ""
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: dialog.opened
        onActivated: dialog.dismiss()
    }

    ColumnLayout {
        width: parent.width
        spacing: 12
        LayoutMirroring.enabled: dialog.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            objectName: "securityKeyHeading"
            Layout.fillWidth: true
            text: dialog.heading
            font.bold: true
            font.pixelSize: 18
            wrapMode: Text.Wrap
        }
        Label {
            objectName: "securityKeyMessage"
            Layout.fillWidth: true
            visible: text !== ""
            text: dialog.message
            wrapMode: Text.Wrap
            color: dialog.failed ? (theme.colors.red || theme.foreground) : theme.foreground
        }

        // A key holding several accounts for the site: one button each.
        Repeater {
            model: dialog.userNames
            delegate: Button {
                required property string modelData
                Layout.fillWidth: true
                text: modelData
                flat: true
                Material.roundedScale: theme.radius
                onClicked: if (dialog.request) dialog.request.setSelectedAccount(modelData)
            }
        }

        TextField {
            id: pinField
            objectName: "securityKeyPin"
            Layout.fillWidth: true
            visible: dialog.collectingPin
            placeholderText: dialog.settingPin ? qsTr("New PIN") : qsTr("PIN")
            echoMode: TextInput.Password
            Material.roundedScale: theme.radius
            onAccepted: dialog.settingPin ? confirmField.forceActiveFocus() : dialog.submitPin()
        }
        TextField {
            id: confirmField
            Layout.fillWidth: true
            visible: dialog.settingPin
            placeholderText: qsTr("New PIN again")
            echoMode: TextInput.Password
            Material.roundedScale: theme.radius
            onAccepted: dialog.submitPin()
        }
        Label {
            objectName: "securityKeyPinError"
            Layout.fillWidth: true
            visible: text !== ""
            text: dialog.settingPin && confirmField.text !== "" && pinField.text !== confirmField.text
                ? qsTr("The two PINs don't match.") : dialog.pinError
            wrapMode: Text.Wrap
            color: theme.colors.red || theme.foreground
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            BusyIndicator {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                visible: !dialog.collectingPin && !dialog.choosing && !dialog.failed
                running: visible
            }
            Item { Layout.fillWidth: true }
            Button {
                text: dialog.failed ? qsTr("Close") : qsTr("Cancel")
                flat: true
                Material.roundedScale: theme.radius
                onClicked: dialog.dismiss()
            }
            Button {
                objectName: "securityKeyRetry"
                visible: dialog.failed
                text: qsTr("Try again")
                highlighted: true
                Material.roundedScale: theme.radius
                Material.foreground: theme.accentForeground
                onClicked: if (dialog.request) dialog.request.retry()
            }
            Button {
                objectName: "securityKeySubmit"
                visible: dialog.collectingPin
                enabled: pinField.text !== "" && (!dialog.settingPin || pinField.text === confirmField.text)
                text: qsTr("Continue")
                highlighted: true
                Material.roundedScale: theme.radius
                Material.foreground: theme.accentForeground
                onClicked: dialog.submitPin()
            }
        }
    }
}
