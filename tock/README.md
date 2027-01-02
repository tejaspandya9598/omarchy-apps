# Tock

![Tock counting down from 50 minutes](docs/screenshot.png)

A countdown timer and stopwatch with split-flap digits on a dark screen. It opens full screen on the laptop's built-in display, so it can sit beside an external monitor while you work.

Type a duration and press Space to count down; it stops at `00:00:00` and does nothing else. Press Space at `00:00:00` to count up instead. While it is counting, hidden or not, the screensaver and lock wait; when it is paused or stopped, they work as usual.

It can also drop down over whatever you're doing, on a hotkey (see [Drop-down](#drop-down)). Hide it and the timer carries on, with the time in the bar. A countdown that ends while Tock is hidden sends a notification.

Above the timer sits a to-do list. Press `T` to add a task, then tick tasks off from the keyboard or with a click. The list is saved in `~/.local/share/tock/tasks.json` (or wherever `TOCK_TASKS` points). A ticked task stays for the rest of the session and is gone the next time Tock opens.

## Keys

| Key | Action |
|-----|--------|
| `0`–`9` | Type the time, filling from the right (`5 0 0 0` is 50 minutes) |
| Up / Down | Add or remove 5 minutes |
| Backspace | Remove the last digit |
| Space | Start or pause; from zero, count up |
| `R` | Reset to zero |
| `T` | Add a task; Enter saves it, Escape cancels |
| Tab | Move into or out of the task list |
| Arrows | In the list: move between tasks |
| Space, Enter | In the list: tick or untick |
| `E` | In the list: rename the task |
| Delete | In the list: remove the task |
| `?` | Show or hide the shortcuts |
| Escape | Hide; a running timer carries on (in the list, go back to the timer) |
| `Q` | Quit |

Hiding Tock with nothing set or counting quits it.

## Build

```bash
bin/test
cmake --install build --prefix ~/.local
```

## Drop-down

`tock --drop` shows or hides the drop-down. In `~/.config/hypr/bindings.lua`, give it a key:

```lua
o.bind("SUPER + D", "Tock", "tock --drop")
```

In `~/.config/hypr/hyprland.lua`, place it under the bar (26 is the bar's height):

```lua
local tock = { class = "^tock$", title = "^Tock drop-down$" }
o.window(tock, {
  float = true,
  pin = true,
  size = { "monitor_h", "monitor_h*0.5" },
  move = { "(monitor_w-monitor_h)/2", 26 },
  border_size = 0,
  dim_around = true,
  animation = "slide top",
})
if hl.plugin.hyprbars then
  hl.window_rule({ match = { class = tock.class, title = tock.title }, ["hyprbars:no_bar"] = true })
end
```

The time in the bar is an Omarchy plugin, in `bar/`. From this folder:

```bash
mkdir -p ~/.config/omarchy/plugins
ln -s "$PWD/bar" ~/.config/omarchy/plugins/linuxtej.tock
omarchy-shell shell reloadPlugins
omarchy bar put linuxtej.tock --section right
```
