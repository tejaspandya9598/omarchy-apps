# Later

A to-do list in the Omarchy bar, for tasks to get to eventually. Super + Z opens it over whatever is on screen, ready to type. It's the slow companion to Tock, whose list is for the session being timed.

Tasks stay until they're deleted. Ticked ones move under Done, which is folded each time the panel opens. A task can carry a short note, which shows while the task is highlighted.

## Keys

The list can be worked with the left hand alone.

| Key | In the add box | In the list |
|-----|----------------|-------------|
| Enter | Add the task | Tick or untick; on Done, open or fold it |
| Space | | Same as Enter |
| Tab | Go to the list | Go to the add box |
| `S` / `W`, Down / Up | Down goes to the list | Next / previous task |
| Shift + `S` / `W`, Shift + Down / Up | | Move the task down / up |
| `E` | | Rename |
| `R` | | Edit the note |
| `X`, Delete | | Delete the task (there is no undo) |
| Escape | Close | Close |

While renaming or editing a note, Enter saves and Escape cancels. Closing the panel any other way saves the edit, and keeps a half-typed task in the box for next time.

## Where the list is

`~/.local/share/later/tasks.json`, or wherever `LATER_TASKS` points. It's saved after every change. If Later can't read or understand the file, it says so and never writes to it. If a change can't be saved, it says so and doesn't make it; words you typed stay in the add box.

## Install

From this folder, which has to stay where it is afterwards:

```bash
mkdir -p ~/.config/omarchy/plugins
ln -s "$PWD" ~/.config/omarchy/plugins/linuxtej.later
omarchy-shell shell reloadPlugins
omarchy bar put linuxtej.later --section right
```

And in `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + Z", "Later", { panel = "linuxtej.later" })
```

To uninstall, run `omarchy plugin remove linuxtej.later` and delete that line. The list stays where it is.

The shell doesn't notice edits through the link, so run `omarchy-shell shell reloadPlugins` after changing the code.

## Tests

`bin/test` needs node and an installed Omarchy. `tests/panel.test.js` runs the real panel in an invisible window, with `tests/harness/KeyboardPanel.qml` standing in for the shell's popup, which needs a compositor.

## License

[MIT](LICENSE)
