# Build it

You need Python 3.8 or newer and a 64-bit MinGW-w64 `g++`, version 12 or newer, on Windows or Linux.

```
python build.py
```

The results are in `dist`: `UIReforged-Setup.exe` and `UIReforged.cbplugin`. The first run downloads the headers of Code::Blocks 25.03 and wxWidgets 3.2.7 and checks them. Neither has to be compiled.

On Ubuntu, the compiler is `sudo apt install g++-mingw-w64-x86-64-posix`.

## How it works

Code::Blocks draws itself with native Windows controls that take their colours from Windows. The plugin sits between the two:

- **Native controls** are subclassed as they are created and painted by the plugin (`native.cpp`, `hooks.cpp`, `menus.cpp`, `scrollbars.cpp`). Requests for system colours from Code::Blocks and wxWidgets are answered from the theme. Other programs aren't affected.
- **Panels and tabs** use the drawing classes that wxWidgets offers for this (`art.cpp`).
- **Source code** gets a colour set that exists only in memory (`editor.cpp`), so your own syntax colours stay untouched.
- **Glass** (`glass.cpp`) is drawn by the plugin itself, so it looks the same on every version of Windows. Just before a menu appears, the screen behind it is copied, blurred, bent at the edges and tinted.
- **Motion** (`motion.cpp`) plays menus inside their own window. Dialogs fade in as layered windows, and changes to the main window are covered by a picture of the old one that fades away. Fading runs on threads of its own, so a busy program can't leave a window half visible.
- **The theme studio** (`studio.cpp`) and the colour editor (`maker.cpp`) are drawn on a shared base (`board.cpp`). `theme.cpp` reads, writes, imports and exports themes. `gallery.cpp` fetches the community themes.
- **The modern layout** is added to the main window as two docked panes (`shell.cpp`). While Code::Blocks closes, the plugin takes them out, so the saved layout is always the original one.

| Folder | |
| --- | --- |
| `plugin` | The plugin |
| `installer` | The installer, plain Win32 |
| `themes`, `icons` | What the plugin loads at start |
| `community` | Themes for the gallery. GitHub gathers them on the `gallery` branch |
| `plugin/abi` | Names of the library functions the plugin uses |
| `tools` | Scripts that check themes and generate the icons and the lists in `plugin/abi` |

If the linker reports a missing Code::Blocks or wxWidgets function after a change, run:

```
python tools/update_abi.py "C:\Program Files\CodeBlocks"
```

## Release

Change `VERSION`, commit, then push a tag such as `v0.1.0`. GitHub builds both files and attaches them to a release.
