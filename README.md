<div align="center">

<img src="packaging/reforged.svg" width="72" alt="">

# UI Reforged

**A modern look for all of Code::Blocks, not just the editor.**

[Download](https://github.com/S-L-A-K-E-R/codeblocks-ui-reforged/releases/latest) · [Make a theme](docs/themes.md) · [Community themes](community/README.md) · [Build it](docs/building.md)

<img src="docs/media/themes.webp" width="900" alt="The same project in Code::Blocks, cycling through the ten themes">

</div>

Themes for Code::Blocks usually stop at the source code. UI Reforged covers the whole window: menus, panels, tabs, trees, logs, dialogs, scroll bars and icons, in one theme that you switch while you work.

| Before | After |
| --- | --- |
| <img src="docs/media/before.webp" alt="Code::Blocks 25.03 as it comes"> | <img src="docs/media/after.webp" alt="The same window with UI Reforged and the Cinder theme"> |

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

**Theme studio.** `Ctrl+Shift+T` opens it. Choose a theme, then make it yours: accent, corners, spacing, font, text size, icon style, and where the side rail goes.

<img src="docs/media/theme-studio.webp" width="900" alt="Switching themes and appearance in the theme studio">

**Colour editor.** Change any of the 24 colours and watch the whole window follow. Or set just two and let it work out the rest. It points out text that would be hard to read.

<img src="docs/media/colour-editor.webp" width="900" alt="Making a new theme in the colour editor">

**Liquid glass.** Menus and the command palette are frosted glass that bends the light at its edges. Set the transparency, the frost and the bend, or switch it off. Text stays readable: bright spots behind a menu are toned down.

<img src="docs/media/effects.webp" width="900" alt="Glass menus, and the sliders that shape them">

**Quick, smooth motion.** Menus, windows, panels and theme changes arrive with a short curve instead of a jump. Choose Fade, Glide or Spring, and a speed for each kind, or none at all. A single glint passes over the Code::Blocks logo when the program opens and when you point at it. If animations are off in Windows, they are off here too.

**Community gallery.** Try on themes that other people made, keep the ones you like, and offer yours to everyone in a few clicks.

<img src="docs/media/community.webp" width="900" alt="Trying on themes from the community gallery">

**Command palette.** `Ctrl+Shift+P` finds any menu command, any file of the open projects and any theme.

<img src="docs/media/command-palette.webp" width="900" alt="Browsing the menus, opening a file from the palette, then switching theme">

**A calmer window.** One top bar holds the menus, the search box, the build target and the run buttons. A rail on the left switches between projects, symbols, files, search and logs. A new start page lists your recent work.

<img src="docs/media/welcome.webp" width="900" alt="The new start page in the Cinder theme">

**84 new icons**, drawn for this project, that follow the theme.

**Your choice, piece by piece.** Prefer the classic toolbars, your own syntax colours or the normal scroll bars? Each has a switch in the studio.

## Themes

| Dark | | Light | |
| --- | --- | --- | --- |
| **Cinder** | Cool dark gray, clear blue | **Cloud** | Clean white, cool gray |
| **Carbon** | Neutral graphite, copper light | **Calcite** | Quiet, neutral, all day |
| **Cobalt** | Deep blue, warm strings | **Citron** | Fresh zest on white |
| **Cherenkov** | Reactor-pool teal | **Cassini** | Sand rings, long evenings |
| **Cinnabar** | Ink, paper and one loud red | | |
| **Chlorophyll** | Forest floor at dusk | | |

The gallery adds five more to start with: Comet, Cocoa, Coral, Cyanotype and the high-contrast Contrast. [Add yours](community/README.md), no programming needed.

## Remove it

Run the installer again and choose **Remove**, or use the Windows app list. Your toolbars, layout and syntax colours come back as they were.

## Status

This is version 0.3. It was developed and tested with Code::Blocks 25.03 built from its official source, running under Wine; every picture here was recorded there. It has not yet been tried widely on real Windows machines, so [reports](https://github.com/S-L-A-K-E-R/codeblocks-ui-reforged/issues) with your Windows version and a screenshot are very welcome.

If Code::Blocks doesn't finish starting, the plugin stays off the next time, so you can always get back in.

The gallery is only fetched when you open the **Community** tab. Nothing else goes online, and nothing is sent.

## Contribute

Themes, screenshots of things that look wrong, and code are all welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

## Licence

[GPL-3.0-or-later](LICENSE), like Code::Blocks. This is an independent project, not made or endorsed by the Code::Blocks team.
