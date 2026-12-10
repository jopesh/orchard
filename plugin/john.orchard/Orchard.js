.pragma library

// Helpers for the Orchard bar widget. Everything here is pure, so the tests in
// tests/ run it without a player or a bar.

// The bus name Orchard owns while it runs (src/mpris.cpp).
var BUS_NAME = "org.mpris.MediaPlayer2.orchard"

var MAX_TEXT = 256
var MAX_URL = 2048

// Control characters, line and paragraph separators, and bidirectional
// controls: a track title holding them could break lines or display
// reordered.
// Built from a string: the QML lexer takes a U+2028 in a regex literal for a
// line break.
var UNSAFE_RE = new RegExp("[\\u0000-\\u001f\\u007f-\\u009f\\u2028\\u2029\\u061c\\u200e\\u200f\\u202a-\\u202e\\u2066-\\u2069\\ufeff]", "g")

// The Orchard player among Quickshell's MPRIS players, or null when Orchard
// isn't running.
function findPlayer(players) {
  if (!players) return null
  for (var i = 0; i < players.length; i++) {
    var p = players[i]
    if (p && String(p.dbusName || "") === BUS_NAME) return p
  }
  return null
}

// Metadata text bounded and stripped of characters that could reorder or
// break it. Cut on a code point, never inside a surrogate pair.
function clean(value, max) {
  var limit = max > 0 ? max : MAX_TEXT
  var s = String(value === undefined || value === null ? "" : value)
  if (s.length > limit * 4) s = s.slice(0, limit * 4)
  s = s.replace(UNSAFE_RE, " ").replace(/\s+/g, " ").trim()
  if (s.length <= limit) return s
  var cut = limit
  var code = s.charCodeAt(cut - 1)
  if (code >= 0xd800 && code <= 0xdbff) cut--
  return s.slice(0, cut).trim() + "…"
}

// Text that reads the same whether a sink shows it plainly or as rich text:
// the characters markup is made of become look-alikes that mean nothing to a
// parser. For sinks whose text format the plugin can't set (the bar tooltip).
function neutralizeMarkup(value) {
  return String(value === undefined || value === null ? "" : value)
    .replace(/&/g, "\uff06")
    .replace(/</g, "\u2039")
    .replace(/>/g, "\u203a")
}

// "Title — Artist", "Title", or the fallback when nothing is loaded.
function tooltip(title, artist, fallback) {
  var t = clean(title)
  var a = clean(artist)
  if (!t) return neutralizeMarkup(clean(fallback))
  return neutralizeMarkup(a ? t + " — " + a : t)
}

// Only http(s) and file URLs, without whitespace or control characters, are
// loaded as album art; anything else draws the placeholder.
function artUrl(value) {
  var s = String(value === undefined || value === null ? "" : value)
  if (s.length === 0 || s.length > MAX_URL) return ""
  if (/[\s\u0000-\u001f\u007f-\u009f]/.test(s)) return ""
  if (!/^(https?:\/\/[^\/?#]+|file:\/\/\/)/i.test(s)) return ""
  return s
}

// Seconds as m:ss, or h:mm:ss from an hour up. `digit` writes a number in the
// language's digits (Commons.I18n.formatNumber); plain digits without it.
function formatTime(seconds, digit) {
  var fmt = typeof digit === "function" ? digit : function(n) { return String(n) }
  var total = Math.floor(Number(seconds))
  if (!isFinite(total) || total < 0) total = 0
  total = Math.min(total, 359999)
  var h = Math.floor(total / 3600)
  var m = Math.floor((total % 3600) / 60)
  var s = total % 60
  function pad(n) { return n < 10 ? fmt(0) + fmt(n) : fmt(n) }
  return h > 0 ? fmt(h) + ":" + pad(m) + ":" + pad(s) : fmt(m) + ":" + pad(s)
}

// How far through the track, from 0 to 1.
function progress(position, length) {
  var p = Number(position)
  var l = Number(length)
  if (!isFinite(p) || !isFinite(l) || l <= 0) return 0
  return Math.max(0, Math.min(1, p / l))
}

function canToggle(player) {
  return !!(player && (player.canTogglePlaying || player.canPlay || player.canPause))
}

function togglePlayback(player) {
  if (!player) return false
  if (player.canTogglePlaying) player.togglePlaying()
  else if (player.isPlaying && player.canPause) player.pause()
  else if (!player.isPlaying && player.canPlay) player.play()
  else return false
  return true
}

// What a key pressed in the open card does: "toggle", "previous", "next",
// "show", "close", "nextPanel", "previousPanel", or "" for a key the card
// leaves alone. Keys held with
// Ctrl, Alt or Super are left alone, so they reach the shell's own bindings.
// Left and Right follow the transport row, which isn't mirrored for
// right-to-left languages.
function keyAction(key, modifiers) {
  if ((modifiers || 0) & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return ""
  switch (key) {
  case Qt.Key_Space:
  case Qt.Key_K:
  case Qt.Key_MediaTogglePlayPause:
  case Qt.Key_MediaPlay:
  case Qt.Key_MediaPause:
    return "toggle"
  case Qt.Key_Left:
  case Qt.Key_J:
  case Qt.Key_MediaPrevious:
    return "previous"
  case Qt.Key_Right:
  case Qt.Key_L:
  case Qt.Key_MediaNext:
    return "next"
  case Qt.Key_Return:
  case Qt.Key_Enter:
  case Qt.Key_O:
    return "show"
  case Qt.Key_Escape:
    return "close"
  case Qt.Key_Tab:
    return (modifiers || 0) & Qt.ShiftModifier ? "previousPanel" : "nextPanel"
  case Qt.Key_Backtab:
    return "previousPanel"
  }
  return ""
}

function previous(player) {
  if (!player || !player.canGoPrevious) return false
  player.previous()
  return true
}

function next(player) {
  if (!player || !player.canGoNext) return false
  player.next()
  return true
}

// How long one marquee turn takes, in ms, to cover `distance` points at
// `speed` points a second. Never under a second, so a barely-long line
// doesn't flick past.
function marqueeDuration(distance, speed) {
  if (!(distance > 0) || !(speed > 0)) return 1000
  return Math.max(1000, Math.round(distance / speed * 1000))
}
