// Injected into music.apple.com's own world, where Apple's web player keeps
// its MusicKit instance. It reports what plays to Orchard as console messages
// prefixed "orchard-bridge:", and takes Orchard's commands through
// window.__orchardCommand. It never changes the page itself.
(function () {
    "use strict";
    if (window.__orchardBridge)
        return;
    window.__orchardBridge = true;

    function send(type, data) {
        console.info("orchard-bridge:" + JSON.stringify(Object.assign({ type: type }, data || {})));
    }

    // A new document, so whatever Orchard knew about the last one is gone.
    // Said from here rather than on every load start, which also fires for
    // navigations that never replace the page (a music:// link).
    send("hello");

    // Whether this engine can decrypt Apple's tracks at all, said up front so
    // the window can explain a silent player.
    if (!navigator.requestMediaKeySystemAccess)
        send("drm", { ok: false, error: "no EME in this context" });
    else navigator.requestMediaKeySystemAccess("com.widevine.alpha", [{
        initDataTypes: ["cenc"],
        audioCapabilities: [{ contentType: 'audio/mp4; codecs="mp4a.40.2"' }]
    }]).then(function () { send("drm", { ok: true }); },
             function (error) { send("drm", { ok: false, error: String(error) }); });

    function artwork(item) {
        var art = item.artwork || (item.attributes && item.attributes.artwork);
        if (!art || !art.url)
            return "";
        return art.url.replace("{w}", "600").replace("{h}", "600").replace("{f}", "jpg");
    }

    function track(mk) {
        var item = mk.nowPlayingItem;
        if (!item) {
            send("track", { id: "" });
            return;
        }
        var attributes = item.attributes || {};
        send("track", {
            id: String(item.id || ""),
            title: item.title || attributes.name || "",
            artist: item.artistName || attributes.artistName || "",
            album: item.albumName || attributes.albumName || "",
            artwork: artwork(item),
            duration: mk.currentPlaybackDuration || (attributes.durationInMillis || 0) / 1000
        });
    }

    function state(mk, seeked) {
        send("state", {
            playing: !!mk.isPlaying,
            position: mk.currentPlaybackTime || 0,
            volume: typeof mk.volume === "number" ? mk.volume : 1,
            seeked: !!seeked
        });
    }

    var hooked = false;
    var retry = 0;
    function stopWaiting() {
        if (retry) {
            clearInterval(retry);
            retry = 0;
        }
        document.removeEventListener("musickitloaded", hook);
        document.removeEventListener("musickitconfigured", hook);
    }

    function hook() {
        if (hooked || !window.MusicKit || typeof MusicKit.getInstance !== "function")
            return hooked;
        var mk;
        try { mk = MusicKit.getInstance(); } catch (e) { return false; }
        if (!mk)
            return false;
        hooked = true;
        stopWaiting();

        var events = MusicKit.Events || {};
        function on(name, handler) {
            if (events[name])
                mk.addEventListener(events[name], handler);
        }
        // Apple's web player streams AAC at 256 kbps or 64 kbps and may pick
        // the lower one on its own; Orchard always asks for the higher. Asked
        // again with each track, in case Apple lowered it in between.
        function highQuality() {
            var high = MusicKit.PlaybackBitrate && MusicKit.PlaybackBitrate.HIGH;
            try {
                if (high && mk.bitrate !== high)
                    mk.bitrate = high;
            } catch (e) {
                console.warn("Orchard: can't set the bitrate: " + e);
            }
        }
        highQuality();
        on("nowPlayingItemDidChange", function () { highQuality(); track(mk); state(mk); });
        on("playbackDurationDidChange", function () { track(mk); });
        var lastTime = 0, lastAt = performance.now();
        on("playbackStateDidChange", function () {
            // A pause stops the clock, so the next tick isn't taken for a jump.
            lastTime = mk.currentPlaybackTime || 0;
            lastAt = performance.now();
            state(mk);
        });
        on("playbackVolumeDidChange", function () { state(mk); });

        // The time ticks several times a second. Orchard counts forward on its
        // own, so only a jump (a seek in Apple's own scrubber) is worth a report.
        on("playbackTimeDidChange", function () {
            var time = mk.currentPlaybackTime || 0, now = performance.now();
            var expected = lastTime + (mk.isPlaying ? (now - lastAt) / 1000 : 0);
            if (Math.abs(time - expected) > 2)
                state(mk, true);
            lastTime = time;
            lastAt = now;
        });

        window.__orchardCommand = function (name, value) {
            try {
                switch (name) {
                case "play": mk.play(); break;
                case "pause": mk.pause(); break;
                case "stop": mk.stop(); break;
                case "next": mk.skipToNextItem(); break;
                case "previous": mk.skipToPreviousItem(); break;
                case "seek":
                    // Reported once done, however small: MPRIS clients count
                    // relative seeks from Orchard's position.
                    Promise.resolve(mk.seekToTime(value)).then(function () {
                        lastTime = mk.currentPlaybackTime || 0;
                        lastAt = performance.now();
                        state(mk, true);
                    });
                    break;
                case "volume": mk.volume = value; break;
                }
            } catch (e) {
                console.warn("Orchard: " + name + " failed: " + e);
            }
        };

        track(mk);
        state(mk);
        return true;
    }

    // Apple's page loads and configures MusicKit after the document, so wait
    // for it: on its own events, and a bounded retry in case they have already
    // fired or are renamed.
    if (!hook()) {
        document.addEventListener("musickitloaded", hook);
        document.addEventListener("musickitconfigured", hook);
        var tries = 0;
        retry = setInterval(function () {
            if (hook() || ++tries > 120)
                stopWaiting();
        }, 500);
    }
})();
