# Make a theme

A theme is a text file with 24 colours. Everything else, from hover states to scroll bars, is worked out from them.

## Start from an existing one

1. Open the theme studio with `Ctrl+Shift+T` and pick the theme closest to what you want.
2. Press **Make my own theme**. A copy opens in the editor.
3. Change the colours, save, and press **Reload themes** in the studio.

Your themes live in `%APPDATA%\CodeBlocks\reforged`. Any `.theme` file you put there shows up in the studio, so sharing a theme means sending one file. A file with the same name as a built-in theme replaces it.

## The file

```ini
[theme]
name    = Citron
author  = Your name
tagline = Fresh zest on white
kind    = light          # light or dark
order   = 3              # position in the studio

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

Aim for a contrast of at least 4.5 between `text` and `panel`, and between each syntax colour and `editor`.

## Icons

Put an `.svg` file with the name of a [built-in icon](../icons) in the same folder to replace it. Icons use a 24 × 24 view box. `currentColor` becomes the text colour and `var(--accent)` the accent.

## Add your theme to the project

Put the file in [`themes/`](../themes) and open a pull request with a screenshot.
