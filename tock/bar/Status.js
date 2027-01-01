.pragma library

// Reads the file Tock keeps while it's hidden (Session::status in
// src/session.cpp) and works out what the bar shows from it.

// The status, or null for anything that isn't one.
function parse(raw) {
  var status
  try { status = JSON.parse(raw) } catch (e) { return null }
  if (!status || !Number.isInteger(status.pid)) return null
  if (status.state === "running" && Number.isFinite(status.zeroAt)) return status
  if (status.state === "paused" && Number.isFinite(status.ms)) return status
  return status.state === "finished" ? status : null
}

function milliseconds(status, now) {
  if (status.state === "finished") return 0
  if (status.state === "paused") return Math.max(0, status.ms)
  return Math.max(0, status.countingUp ? now - status.zeroAt : status.zeroAt - now)
}

// Part of a second left still counts as one, as on Tock's cards.
function label(status, now) {
  if (!status) return ""
  var seconds = milliseconds(status, now) / 1000
  seconds = status.countingUp ? Math.floor(seconds) : Math.ceil(seconds)
  function two(number) { return String(number).padStart(2, "0") }
  var hours = Math.floor(seconds / 3600)
  var minutes = Math.floor(seconds / 60) % 60
  return (hours > 0 ? hours + ":" + two(minutes) : minutes) + ":" + two(seconds % 60)
}

// Milliseconds until the label of a running timer next changes.
function untilNext(status, now) {
  var part = milliseconds(status, now) % 1000
  return status.countingUp ? 1000 - part : part || 1000
}
