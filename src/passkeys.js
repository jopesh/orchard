// Runs in every frame before Apple's own scripts. Qt WebEngine has no passkey
// support behind its WebAuthn API: PublicKeyCredential.getClientCapabilities()
// never settles, and Apple's sign-in widget waits on it before it wires up the
// password step, so it spins forever after the email. Answer for the engine
// instead: no passkeys here, so Apple offers the password.
(function () {
    "use strict";
    var credential = window.PublicKeyCredential;
    if (!credential)
        return;

    var none = {
        conditionalCreate: false,
        conditionalGet: false,
        hybridTransport: false,
        passkeyPlatformAuthenticator: false,
        userVerifyingPlatformAuthenticator: false,
        relatedOrigins: false,
        signalAllAcceptedCredentials: false,
        signalCurrentUserDetails: false,
        signalUnknownCredential: false
    };
    var answer = function (value) {
        return function () { return Promise.resolve(value); };
    };

    // A later engine that does answer would still be told no, which is right
    // until Orchard can show the passkey prompts the answer would promise.
    credential.getClientCapabilities = answer(none);
    credential.isConditionalMediationAvailable = answer(false);
    credential.isUserVerifyingPlatformAuthenticatorAvailable = answer(false);
})();
