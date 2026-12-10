import QtQuick
import QtTest
import "../Orchard.js" as Orchard

// Run: QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input tests
// (from the plugin folder). No player, bar or bus is needed.
TestCase {
  name: "Orchard"

  function test_findPlayer_picksOnlyOrchard() {
    var spotify = { dbusName: "org.mpris.MediaPlayer2.spotify" }
    var lookalike = { dbusName: "org.mpris.MediaPlayer2.orchard.evil" }
    var orchard = { dbusName: "org.mpris.MediaPlayer2.orchard" }
    compare(Orchard.findPlayer([spotify, lookalike, orchard]), orchard)
    compare(Orchard.findPlayer([spotify, lookalike]), null)
    compare(Orchard.findPlayer([]), null)
    compare(Orchard.findPlayer(null), null)
    compare(Orchard.findPlayer([null, undefined, orchard]), orchard)
  }

  function test_neutralizeMarkup_leavesNoMarkupCharacters() {
    var inputs = [
      '<img src="https://t.example/p">',
      '<a href="https://evil.example">Click</a>',
      "&lt;b&gt;bold&lt;/b&gt;",
      "&#60;b&#62;",
      "<b>Title</b> & <i>Artist</i>"
    ]
    for (var i = 0; i < inputs.length; i++) {
      var out = Orchard.neutralizeMarkup(inputs[i])
      verify(out.indexOf("<") === -1, out)
      verify(out.indexOf(">") === -1, out)
      verify(out.indexOf("&") === -1, out)
    }
    compare(Orchard.neutralizeMarkup("Plain Title"), "Plain Title")
    compare(Orchard.neutralizeMarkup(undefined), "")
  }

  function test_tooltip() {
    compare(Orchard.tooltip("Song", "Band", "Orchard"), "Song — Band")
    compare(Orchard.tooltip("Song", "", "Orchard"), "Song")
    compare(Orchard.tooltip("", "Band", "Orchard"), "Orchard")
    compare(Orchard.tooltip(undefined, undefined, "Orchard"), "Orchard")
    compare(Orchard.tooltip("   ", "Band", "Orchard"), "Orchard")
    var t = Orchard.tooltip('<img src="https://t.example/p">', "<b>x</b>", "Orchard")
    verify(t.indexOf("<") === -1 && t.indexOf(">") === -1 && t.indexOf("&") === -1, t)
  }

  function test_tooltip_isBounded() {
    var long = new Array(5001).join("x")
    verify(Orchard.tooltip(long, long, "Orchard").length <= Orchard.MAX_TEXT * 2 + 5)
  }

  function test_clean_stripsControlAndBidi() {
    compare(Orchard.clean("a\nb\tc"), "a b c")
    compare(Orchard.clean("evil\u202Etxt.exe"), "evil txt.exe")
    compare(Orchard.clean("x\u2028y\u0000z"), "x y z")
    compare(Orchard.clean("  spaced   out  "), "spaced out")
    compare(Orchard.clean(null), "")
    compare(Orchard.clean(42), "42")
  }

  function test_clean_bounds() {
    var out = Orchard.clean(new Array(1001).join("a"), 10)
    compare(out, "aaaaaaaaaa…")
    // Never split a surrogate pair at the cut.
    var emoji = Orchard.clean("aaaaaaaaa\ud83c\udf4e", 10)
    compare(emoji, "aaaaaaaaa…")
    compare(Orchard.clean("short", 10), "short")
  }

  function test_artUrl_onlyHttpAndFile() {
    compare(Orchard.artUrl("https://is1-ssl.mzstatic.com/image/thumb/x/600x600bb.jpg"),
            "https://is1-ssl.mzstatic.com/image/thumb/x/600x600bb.jpg")
    compare(Orchard.artUrl("http://example.com/a.png"), "http://example.com/a.png")
    compare(Orchard.artUrl("file:///home/u/.cache/art.png"), "file:///home/u/.cache/art.png")
    compare(Orchard.artUrl("FILE:///tmp/a.png"), "FILE:///tmp/a.png")
    compare(Orchard.artUrl("javascript:alert(1)"), "")
    compare(Orchard.artUrl("data:image/png;base64,AAAA"), "")
    compare(Orchard.artUrl("qrc:/x.png"), "")
    compare(Orchard.artUrl("image://provider/x"), "")
    compare(Orchard.artUrl("ftp://example.com/a.png"), "")
    compare(Orchard.artUrl("file://remotehost/a.png"), "")
    compare(Orchard.artUrl("https:///nohost"), "")
    compare(Orchard.artUrl("https://ex ample.com/a.png"), "")
    compare(Orchard.artUrl("https://example.com/a.png\n"), "")
    compare(Orchard.artUrl("https://example.com/" + new Array(3000).join("a")), "")
    compare(Orchard.artUrl(""), "")
    compare(Orchard.artUrl(undefined), "")
  }

  function test_formatTime() {
    compare(Orchard.formatTime(0), "0:00")
    compare(Orchard.formatTime(5.9), "0:05")
    compare(Orchard.formatTime(65), "1:05")
    compare(Orchard.formatTime(600), "10:00")
    compare(Orchard.formatTime(3725), "1:02:05")
    compare(Orchard.formatTime(-3), "0:00")
    compare(Orchard.formatTime(NaN), "0:00")
    compare(Orchard.formatTime(Infinity), "0:00")
    compare(Orchard.formatTime(1e12), "99:59:59")
  }

  function test_formatTime_usesLanguageDigits() {
    var arabic = "٠١٢٣٤٥٦٧٨٩"
    function digit(n) { return String(n).replace(/[0-9]/g, function(d) { return arabic[d] }) }
    compare(Orchard.formatTime(65, digit), "١:٠٥")
  }

  function test_progress() {
    compare(Orchard.progress(30, 120), 0.25)
    compare(Orchard.progress(200, 120), 1)
    compare(Orchard.progress(-5, 120), 0)
    compare(Orchard.progress(10, 0), 0)
    compare(Orchard.progress(NaN, 120), 0)
  }

  function test_togglePlayback() {
    var calls = []
    var p = {
      isPlaying: true, canTogglePlaying: false, canPlay: true, canPause: true,
      togglePlaying: function() { calls.push("toggle") },
      play: function() { calls.push("play") },
      pause: function() { calls.push("pause") }
    }
    verify(Orchard.togglePlayback(p))
    p.isPlaying = false
    verify(Orchard.togglePlayback(p))
    p.canTogglePlaying = true
    verify(Orchard.togglePlayback(p))
    compare(calls, ["pause", "play", "toggle"])
    verify(!Orchard.togglePlayback(null))
    verify(!Orchard.togglePlayback({ isPlaying: false, canPlay: false, canPause: false, canTogglePlaying: false }))
    verify(!Orchard.canToggle(null))
  }

  function test_keyAction() {
    compare(Orchard.keyAction(Qt.Key_Space, 0), "toggle")
    compare(Orchard.keyAction(Qt.Key_K, Qt.NoModifier), "toggle")
    compare(Orchard.keyAction(Qt.Key_Left, 0), "previous")
    compare(Orchard.keyAction(Qt.Key_J, 0), "previous")
    compare(Orchard.keyAction(Qt.Key_Right, 0), "next")
    compare(Orchard.keyAction(Qt.Key_L, 0), "next")
    compare(Orchard.keyAction(Qt.Key_Return, 0), "show")
    compare(Orchard.keyAction(Qt.Key_Enter, Qt.KeypadModifier), "show")
    compare(Orchard.keyAction(Qt.Key_O, 0), "show")
    compare(Orchard.keyAction(Qt.Key_Escape, 0), "close")
    compare(Orchard.keyAction(Qt.Key_Tab, 0), "nextPanel")
    compare(Orchard.keyAction(Qt.Key_Tab, Qt.ShiftModifier), "previousPanel")
    compare(Orchard.keyAction(Qt.Key_Backtab, Qt.ShiftModifier), "previousPanel")
    compare(Orchard.keyAction(Qt.Key_A, 0), "")
    compare(Orchard.keyAction(Qt.Key_Q, 0), "")
    // Shift is fine; Ctrl, Alt and Super belong to the shell.
    compare(Orchard.keyAction(Qt.Key_Space, Qt.ShiftModifier), "toggle")
    compare(Orchard.keyAction(Qt.Key_Right, Qt.ControlModifier), "")
    compare(Orchard.keyAction(Qt.Key_Space, Qt.AltModifier), "")
    compare(Orchard.keyAction(Qt.Key_L, Qt.MetaModifier), "")
  }

  function test_previousAndNext_onlyWhenOffered() {
    var calls = []
    var p = {
      canGoPrevious: true, canGoNext: false,
      previous: function() { calls.push("previous") },
      next: function() { calls.push("next") }
    }
    verify(Orchard.previous(p))
    verify(!Orchard.next(p))
    p.canGoNext = true
    verify(Orchard.next(p))
    compare(calls, ["previous", "next"])
    verify(!Orchard.previous(null))
    verify(!Orchard.next(undefined))
  }

  function test_marqueeDuration() {
    compare(Orchard.marqueeDuration(300, 30), 10000)
    compare(Orchard.marqueeDuration(10, 30), 1000)
    compare(Orchard.marqueeDuration(0, 30), 1000)
    compare(Orchard.marqueeDuration(300, 0), 1000)
    compare(Orchard.marqueeDuration(NaN, 30), 1000)
  }
}
