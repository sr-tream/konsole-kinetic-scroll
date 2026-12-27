# konsole-kinetic-scroll

A Konsole plugin for kinetic (inertial) scrolling: flick with two fingers on the
touchpad, and the terminal keeps scrolling and slows down smoothly.

- Works in the scrollback, in programs like `less` that get arrow keys, and in those
  that handle the mouse themselves (vim, tmux, htop).
- Putting the fingers back on the touchpad stops it, as does any key, click or
  further scrolling. This needs a compositor with hold gestures, such as KWin.
- If the fingers rest before they are lifted, nothing continues.
- It ends as well when a program starts or exits, so that a shell does not get
  what was meant for `less`.
- Mouse wheels are not affected, nor is changing the font size with `Ctrl`.

Turn it off and on with **Plugins → Kinetic Scrolling**. A shortcut can be
assigned in **Settings → Configure Keyboard Shortcuts**.

## Configuration

In `~/.config/konsolerc`, read when Konsole is started:

```ini
[KineticScrollPlugin]
Enabled=true
TimeConstant=325
```

`TimeConstant` is the time in milliseconds (50 to 2000) in which the velocity drops
to 37%. Both the distance and the duration grow with it.

## Limitations

- Wayland only. On X11, Qt does not tell when the fingers leave the touchpad.
- Konsole scrolls by whole lines, and so does this plugin.
- Plugins are loaded by Konsole itself, not by the terminal in Dolphin or Kate.

## Install (Arch / CachyOS)

```sh
mkdir konsole-kinetic-scroll && cd konsole-kinetic-scroll
curl -O https://raw.githubusercontent.com/sr-tream/konsole-kinetic-scroll/main/PKGBUILD
makepkg -si
```

The `PKGBUILD` fetches the repository itself. Do not run `makepkg` in a clone, it
uses `src/` as its working directory.

Or without a package:

```sh
git clone https://github.com/sr-tream/konsole-kinetic-scroll.git
cd konsole-kinetic-scroll
./build.sh                          # clones matching konsole source, builds
pkexec cmake --install build        # installs into /usr/lib/qt6/plugins/konsoleplugins
```

Quit every Konsole window and reopen, the running process won't pick up new
plugins.

**Rebuild after every update of Konsole.** The plugin is linked against the
libraries of exactly one version and is not loaded by any other.

Build dependencies: `cmake`, `extra-cmake-modules`, `git`, `wayland-protocols`,
`qt6-base`, `kconfig`, `kcoreaddons`, `ki18n`, `kxmlgui`, `wayland` and the
installed `konsole` itself.

## How it works

- `KineticScroller` is an event filter that watches the wheel events of all
  terminals. When a touchpad gesture ends, it goes on with wheel events of its own
  (`Qt::ScrollMomentum`), so Konsole treats them like real ones.
- `VelocityTracker` and `Fling` in `Kinetics` are the math: the average velocity of
  the last 100 ms, followed by an exponential decay.
- `HoldGesture` uses the Wayland protocol `pointer-gestures-unstable-v1` directly,
  because Qt has no support for hold gestures.

`ctest --test-dir build` runs the tests. They scroll in a real Konsole window by
way of a small Wayland compositor with a simulated touchpad, which is part of the
tests. Nothing appears on the screen.

## License

MIT — see [LICENSE](LICENSE).
