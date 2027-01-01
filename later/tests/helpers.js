const assert = require("node:assert/strict")
const fs = require("node:fs")
const os = require("node:os")
const path = require("node:path")
const { execFile } = require("node:child_process")
const T = require("./load-tasks.js")

function folder(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "later-test-"))
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }))
  return dir
}

// Runs the shell.qml in `dir` offscreen, in a Quickshell of its own, and
// returns the JSON it prints after "RESULT".
// `fullDisk` mounts a tiny, full disk on that folder, seen only by this run.
async function quickshell(dir, env, { fullDisk } = {}) {
  const command = ["timeout", "20", "quickshell", "-p", dir, "--no-color"]
  if (fullDisk) command.unshift("unshare", "--user", "--map-root-user", "--mount", "sh", "-c", `
    mount -t tmpfs -o size=16k tmpfs "$0" && printf %s "$1" > "$0/tasks.json" || exit 1
    cat /dev/zero > "$0/filler" 2>/dev/null
    shift; exec "$@"`, fullDisk, T.serialize(T.add([], "one")))
  const output = await new Promise(resolve => execFile(command[0], command.slice(1),
    { env: { ...process.env, QT_QPA_PLATFORM: "offscreen", QT_QUICK_BACKEND: "software", QT_QPA_PLATFORMTHEME: "",
      QT_STYLE_OVERRIDE: "", ...env } },
    (error, stdout, stderr) => resolve(stdout + stderr)))
  const line = output.split("\n").find(l => l.includes("RESULT "))
  assert.ok(line, "no result from quickshell:\n" + output)
  const result = JSON.parse(line.slice(line.indexOf("RESULT ") + 7))
  assert.equal(result.failed, undefined)
  return { result, output }
}

module.exports = { folder, quickshell }
