<div align="center">

<img src="packaging/reforged.svg" width="72" alt="">

# UI Reforged

**A modern look for all of Code::Blocks, not just the editor.**

[Download](https://github.com/S-L-A-K-E-R/codeblocks-ui-reforged/releases/latest) · [Make a theme](docs/themes.md) · [Build it](docs/building.md)

<img src="docs/media/themes.webp" width="900" alt="The same project in Code::Blocks, cycling through the eight themes">

</div>

Themes for Code::Blocks usually stop at the source code. UI Reforged covers the whole window: menus, panels, tabs, trees, logs, dialogs, scroll bars and icons, in one theme that you switch while you work.

| Before | After |
| --- | --- |
| <img src="docs/media/before.webp" alt="Code::Blocks 25.03 as it comes"> | <img src="docs/media/after.webp" alt="The same window with UI Reforged and the Cobalt theme"> |

## Install

<img src="docs/media/installer.webp" width="560" alt="Choosing a theme in the installer and pressing Install">

1. Download `UIReforged-Setup.exe` from the [latest release](https://github.com/S-L-A-K-E-R/codeblocks-ui-reforged/releases/latest).
2. Choose a theme and press **Install**.

The installer finds Code::Blocks by itself. If it can't, press **Browse** or drop the Code::Blocks folder on the window. It checks that your version fits, keeps a copy of your settings, and needs no administrator rights unless you install for everyone.

You need **Code::Blocks 25.03, 64-bit, on Windows**. The installer isn't signed yet, so Windows may show a SmartScreen warning.

<details>
<summary>Install from inside Code::Blocks instead</summary>

Download `UIReforged.cbplugin`, open **Plugins > Manage plugins > Install new**, untick **Install system-wide** and choose the file. To update later, use the installer with Code::Blocks closed.

</details>

## What you get

**Theme studio.** `Ctrl+Shift+T` opens it. Themes, accent colour, corners and spacing all change while you look.

<img src="docs/media/theme-studio.webp" width="900" alt="Switching themes and corners in the theme studio">

**Command palette.** `Ctrl+Shift+P` finds any menu command, any file of the open projects and any theme.

<img src="docs/media/command-palette.webp" width="900" alt="Browsing the menus, opening a file from the palette, then switching theme">

**A calmer window.** One top bar holds the menus, the search box, the build target and the run buttons. A rail on the left switches between projects, symbols, files, search and logs. A new start page lists your recent work.

<img src="docs/media/welcome.webp" width="900" alt="The new start page in the Citron theme">

**84 new icons**, drawn for this project, that follow the theme.

**Your choice, piece by piece.** Prefer the classic toolbars, your own syntax colours or the normal scroll bars? Each has a switch in the theme studio.

## Themes

| Dark | | Light | |
| --- | --- | --- | --- |
| **Cobalt** | Deep blue, warm strings | **Citron** | Fresh zest on white |
| **Carbon** | Neutral graphite, copper light | **Calcite** | Quiet, neutral, all day |
| **Cherenkov** | Reactor-pool teal | **Cassini** | Sand rings, long evenings |
| **Cinnabar** | Ink, paper and one loud red | | |
| **Chlorophyll** | Forest floor at dusk | | |

A theme is one small text file. Press **Make my own theme** in the studio to start from the current one, or read the [theme guide](docs/themes.md).

## Remove it

Run the installer again and choose **Remove**, or use the Windows app list. Your toolbars, layout and syntax colours come back as they were.

## Status

This is version 0.1. It was developed and tested with Code::Blocks 25.03 built from its official source, running under Wine; every picture here was recorded there. It has not yet been tried widely on real Windows machines, so [reports](https://github.com/S-L-A-K-E-R/codeblocks-ui-reforged/issues) with your Windows version and a screenshot are very welcome.

If Code::Blocks doesn't finish starting, the plugin stays off the next time, so you can always get back in.

## Licence

[GPL-3.0-or-later](LICENSE), like Code::Blocks. This is an independent project, not made or endorsed by the Code::Blocks team.
