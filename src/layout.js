// Injected into Apple Music's and Apple Music Classical's pages, in Orchard's
// own world. Reports where Apple's sidebar puts its logo, and where its
// items end, so the window can float its back, forward and switch buttons
// in line with them: the two players lay out their sidebars differently,
// and Apple changes them. Reports as a console message prefixed
// "orchard-layout:", in CSS pixels, only when something moved. It never
// changes the page.
(function () {
    "use strict";
    if (!/^(classical\.)?music\.apple\.com$/.test(location.hostname) || window.__orchardLayout)
        return;
    window.__orchardLayout = true;

    // The search field where the sidebar has one (Classical), else the list
    // of its items (Music): the edge the buttons line up with.
    var edges = ['[data-testid="search-input"]', ".navigation-items__list", ".navigation__header"];
    var last = "";
    var watched = [];
    var resized = new ResizeObserver(function () { report(); });

    function find(selectors) {
        for (var i = 0; i < selectors.length; i++) {
            var element = document.querySelector(selectors[i]);
            if (element && element.getBoundingClientRect().width > 0)
                return element;
        }
        return null;
    }

    function watch(element) {
        if (element && watched.indexOf(element) < 0) {
            watched.push(element);
            resized.observe(element);
        }
    }

    function report() {
        var logo = find(['[data-testid="logo"] svg', '[data-testid="logo"]']);
        var edge = find(edges);
        watch(logo);
        watch(edge);
        var layout = {};
        if (logo && edge) {
            var mark = logo.getBoundingClientRect(), end = edge.getBoundingClientRect();
            // A right-to-left storefront mirrors the sidebar to the right
            // edge, so both ends of each are told.
            layout = {
                rtl: getComputedStyle(document.documentElement).direction === "rtl",
                logoLeft: Math.round(mark.left),
                logoRight: Math.round(mark.right),
                logoMiddle: Math.round((mark.top + mark.bottom) / 2),
                itemsLeft: Math.round(end.left),
                itemsRight: Math.round(end.right)
            };
        }
        var message = JSON.stringify(layout);
        if (message !== last) {
            last = message;
            console.info("orchard-layout:" + message);
        }
    }

    // The window's size and the zoom change the viewport; Apple's own
    // rendering changes the elements, which may also come and go as its
    // pages are built.
    resized.observe(document.documentElement);
    // Only a sidebar that isn't there yet, or was rebuilt, is looked for
    // again: this runs on every change to Apple's page, so it stays cheap.
    new MutationObserver(function () {
        if (last === "{}" || !watched.every(function (element) { return element.isConnected; })) {
            watched = watched.filter(function (element) {
                if (!element.isConnected)
                    resized.unobserve(element);
                return element.isConnected;
            });
            report();
        }
    }).observe(document.body || document.documentElement, { childList: true, subtree: true });
    report();
})();
