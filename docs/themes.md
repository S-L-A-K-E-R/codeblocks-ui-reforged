# Make a theme

Press `Ctrl+Shift+T` to open the theme studio, pick the theme closest to what you want, then press **Edit colours**.

<img src="media/colour-editor.webp" width="900" alt="Changing the accent and the background in the colour editor">

- Click a part on the left and choose its colour on the right. The whole window follows.
- **Fill in the rest** makes a full theme from two colours: the code background and the accent.
- Drag the target onto anything on your screen to take its colour.
- A warning sign marks colours that are hard to read. **Fix it for me** changes just enough.
- `Ctrl+Z` goes back a step.

Editing a built-in theme makes a copy, so you can't break anything.

## Share it

| | |
| --- | --- |
| **Share** | Offers your theme to the [community gallery](../community/README.md) on GitHub |
| **Export** | Writes a `.theme` file, or a `.zip` with your icons, corners, sizes and effects too |
| **Import** | Takes in such files. You can also drop them on the studio |
| `Ctrl+C`, `Ctrl+V` | Copy the theme as text, for a chat or forum, and paste one |

## The file

Your themes are text files in `%APPDATA%\CodeBlocks\reforged`. When you edit one in Code::Blocks, every save shows at once. A file with the same name as a built-in theme replaces it.

```ini
[theme]
name    = Citron
author  = Your name
tagline = Fresh zest on white
kind    = light          # light or dark

[ui]
chrome     = #f1f4e2     # top bar, rail and status bar
panel      = #f9fbf0     # side panels, dialogs and menus
editor     = #ffffff     # behind the code, lists and text boxes
raised     = #e6ebcf     # buttons and other raised parts
line       = #d5dcb9     # borders
text       = #26301b
muted      = #67724f     # secondary text
accent     = #5f7f00     # active tab, switches, main button
on_accent  = #ffffff     # text on the accent
selection  = #e3efa8

[signals]
red    = #c43d2b         # errors, breakpoints
green  = #3f7d1e         # run
yellow = #9a6f00         # warnings
blue   = #2467a6         # information

[syntax]
comment      = #717d5e
doc          = #5f7a48   # documentation comments
keyword      = #4d7300
type         = #00758a
string       = #b34a00
character    = #a35a00
number       = #8a3fa0
preprocessor = #7a6400
operator     = #47523a
function     = #1f5fa8
```

All colours are needed. A theme with a missing or mistyped colour is left out of the list.

## Icons

Put `.svg` files in `%APPDATA%\CodeBlocks\reforged\icons`, named like the [built-in icon](../icons) they replace, and press **Reload files** in the **Appearance** tab. Icons use a 24 × 24 view box. `currentColor` becomes the text colour, `var(--accent)` the accent, and `var(--red)`, `var(--green)`, `var(--yellow)` and `var(--blue)` the signal colours. Lines of width 1.6 follow the **Icon lines** setting.

The logo at the top left is Code::Blocks' own. A file named `logo.svg` in that folder replaces it.

**Export** as a whole setup packs your icons together with your theme.

## Your own gallery

A class, club or fork can have a gallery of its own. Set `gallery` in the `reforged` section of `default.conf` to a GitHub project such as `someone/their-fork`, or to the address of a gallery file. `python tools/check_themes.py themes.txt` writes that file from the `community` folder.
