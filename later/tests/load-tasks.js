// Tasks.js is written for QML, which has no exports, so evaluate it and hand
// back its functions.
const fs = require("node:fs")
const path = require("node:path")

const source = fs.readFileSync(path.join(__dirname, "..", "Tasks.js"), "utf8").replace(/^\.pragma library$/m, "")
module.exports = new Function(source +
  "\nreturn { parse, serialize, add, rename, setNote, toggle, remove, move, rows, activeCount }")()
