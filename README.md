# Omarchy apps

Small, keyboard-first apps for [Omarchy](https://omarchy.org), the Arch Linux desktop built on Hyprland.

| Folder | What it is | Opens with |
|--------|------------|------------|
| [`tock`](tock) | A countdown timer and stopwatch with split-flap digits, and a to-do list for the session. Full screen, or dropped down over your work with the time in the bar while it's hidden | The app launcher, or Super + D |
| [`later`](later) | A to-do list in the bar, with short notes, for tasks to get to eventually | Super + Z |

## Which systems

| | Tock | Later |
|---|------|-------|
| Made for | Omarchy | Omarchy |
| Tested on | Omarchy 4.6.3, aarch64 (Apple silicon) | Omarchy 4.6.3, aarch64 (Apple silicon) |
| x86_64 | Not tested. It's built from source, so nothing in it is tied to aarch64 | Not tested. It's QML and JavaScript, so there's nothing to compile |
| Other Linux desktops | Not supported | Won't run: it's a plugin for Omarchy's shell |
| macOS, Windows | No | No |

## Install

Get the code and keep it somewhere permanent, because Later and Tock's bar widget run from this folder:

```bash
git clone https://github.com/tejaspandya9598/omarchy-apps.git
cd omarchy-apps
```

### Tock

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-wayland
cd tock
bin/build
cmake --install build --prefix ~/.local
```

It's then in the app launcher as Tock. For the Super + D drop-down and the time in the bar, follow [Drop-down](tock/README.md#drop-down) in its README.

To uninstall it, delete the lines you added to `~/.config/hypr`, then:

```bash
omarchy plugin remove linuxtej.tock
rm ~/.local/bin/tock ~/.local/share/applications/tock.desktop ~/.local/share/icons/hicolor/scalable/apps/tock.svg
rm -r ~/.local/share/licenses/tock
```

### Later

From the `omarchy-apps` folder:

```bash
mkdir -p ~/.config/omarchy/plugins
ln -s "$PWD/later" ~/.config/omarchy/plugins/linuxtej.later
omarchy-shell shell reloadPlugins
omarchy bar put linuxtej.later --section right
```

For the hotkey, add this line to `~/.config/hypr/bindings.lua`:

```lua
o.bind("SUPER + Z", "Later", { panel = "linuxtej.later" })
```

To uninstall it, run `omarchy plugin remove linuxtej.later` and delete that line.

Each app's own README has its keys and where it saves its data. Uninstalling either app leaves your lists in `~/.local/share/tock` and `~/.local/share/later`.

## Tests

Run `bin/test` in `tock` or `later`. Later's tests also need `nodejs`.

## License

Each app is under the MIT license in its folder.
