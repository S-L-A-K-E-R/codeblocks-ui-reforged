#!/usr/bin/env python3
"""Writes the Reforged icon set to icons/*.svg.

Every icon sits on a 24 x 24 grid with a 1.6 stroke. `currentColor` follows the
theme's text colour, `var(--accent)` its accent, and `var(--red|green|yellow|blue)`
its signal colours. Edit an entry below (or any .svg directly) and rebuild.
"""
import pathlib
A = 'stroke="var(--accent)"'
F = 'fill="var(--accent)" fill-opacity="0.22"'
def tint(name): return f'stroke="var(--{name})" fill="var(--{name})" fill-opacity="0.22"'
def p(d, extra=''): return f'<path d="{d}" {extra}/>'
def c(x, y, r, extra=''): return f'<circle cx="{x}" cy="{y}" r="{r}" {extra}/>'
def r(x, y, w, h, rx=0, extra=''): return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" {extra}/>'
PAGE = p('M13.5 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8.5z') + p('M13.5 3v5.5H19')
DISK = p('M5 4h11l4 4v11a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1z')
LENS = c(10.5, 10.5, 6.5) + p('M15.5 15.5L20.5 20.5')
FOLDER = 'M3 18V6.5A1.5 1.5 0 0 1 4.5 5H9l2.5 2.5h8A1.5 1.5 0 0 1 21 9v9a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 18z'
def badge(d): return p(d, A)
ICONS = {
 # files
 'file-new': PAGE + badge('M12 11.5v6M9 14.5h6'),
 'file-open': p('M3 18V6.5A1.5 1.5 0 0 1 4.5 5H9l2.5 2.5h7A1.5 1.5 0 0 1 20 9v1.5') + p('M3 18.5L5.5 11.5a1.5 1.5 0 0 1 1.4-1h14.1l-2.6 7.9a1.5 1.5 0 0 1-1.4 1H4a1 1 0 0 1-1-.9z', A + ' ' + F),
 'file-save': DISK + p('M8 4v5h7V4') + p('M8 20v-6h8v6', A + ' ' + F),
 'file-save-as': DISK + p('M8 4v5h7V4') + badge('M9 17l6-5'),
 'file-save-all': p('M8 3.5h9l4 4V16a1 1 0 0 1-1 1H8a1 1 0 0 1-1-1V4.5a1 1 0 0 1 1-1z') + p('M10.5 17v-4.5h7V17', A + ' ' + F) + p('M4 8v11.5a1 1 0 0 0 1 1h12'),
 'file-close': PAGE + badge('M9.5 12.5l5 5M14.5 12.5l-5 5'),
 'file-print': p('M7 9V3.5h10V9') + r(3.5, 9, 17, 8, 1.5) + r(7, 14, 10, 6.5, 0.5, A + ' ' + F),
 'history-clear': p('M4 12a8 8 0 1 0 2.5-5.8L4 8.5') + p('M4 4v4.5h4.5') + badge('M10 10l4.5 4.5M14.5 10L10 14.5'),
 'exit': p('M14 4H6a1.5 1.5 0 0 0-1.5 1.5v13A1.5 1.5 0 0 0 6 20h8') + badge('M10 12h10.5M17 8.5l3.5 3.5-3.5 3.5'),
 # edit
 'undo': p('M9 14.5L4 9.5l5-5') + p('M4 9.5h10a5.5 5.5 0 0 1 0 11h-3', A),
 'redo': p('M15 14.5l5-5-5-5') + p('M20 9.5H10a5.5 5.5 0 0 0 0 11h3', A),
 'cut': c(6.5, 18, 2.5, A) + c(17.5, 18, 2.5, A) + p('M8 16L17 3.5M16 16L7 3.5'),
 'copy': r(8.5, 8.5, 12, 12, 2, A + ' ' + F) + p('M5.5 15.5h-.5a1.5 1.5 0 0 1-1.5-1.5V5A1.5 1.5 0 0 1 5 3.5h9A1.5 1.5 0 0 1 15.5 5v.5'),
 'paste': p('M8.5 5H6.5A1.5 1.5 0 0 0 5 6.5v13A1.5 1.5 0 0 0 6.5 21h11a1.5 1.5 0 0 0 1.5-1.5v-13A1.5 1.5 0 0 0 17.5 5h-2') + r(8.5, 3, 7, 4, 1) + badge('M9 12h6M9 16h4'),
 'bookmark': p('M6.5 4.5A1.5 1.5 0 0 1 8 3h8a1.5 1.5 0 0 1 1.5 1.5V21L12 16.5 6.5 21z', A + ' ' + F),
 # search
 'find': LENS,
 'find-files': p('M20 9.5V8a1.5 1.5 0 0 0-1.5-1.5H11L8.5 4H4.5A1.5 1.5 0 0 0 3 5.5V17a1.5 1.5 0 0 0 1.5 1.5H9') + c(15, 14.5, 4, A) + badge('M18 17.5l3 3'),
 'find-next': c(10, 9.5, 5.5) + p('M14 13.5l2 2') + badge('M19.5 13v7M16.5 17.5l3 3 3-3'),
 'find-prev': c(10, 9.5, 5.5) + p('M14 13.5l2 2') + badge('M19.5 21v-7M16.5 17l3-3 3 3'),
 'replace': p('M4 8.5h11.5M12.5 5l3.5 3.5-3.5 3.5') + badge('M20 15.5H8.5M11.5 12l-3.5 3.5 3.5 3.5'),
 'replace-files': p('M20 10V8a1.5 1.5 0 0 0-1.5-1.5H11L8.5 4H4.5A1.5 1.5 0 0 0 3 5.5V17a1.5 1.5 0 0 0 1.5 1.5H7') + badge('M11 14h9M17.5 11.5L20 14M20 18.5h-9M13.5 21L11 18.5'),
 'goto': p('M4 6h16M4 18h16') + badge('M4 12h11M12 8.5l3.5 3.5-3.5 3.5'),
 # build and debug
 'build': p('M14.5 6.5a4 4 0 0 1 5.3-3.3l-2.5 2.5.5 2.5 2.5.5 2.3-2.3', A) + p('M20.3 8.7a4 4 0 0 1-5 2L7.2 18.8a2 2 0 0 1-2.9-2.9l8.1-8.1', '') + p('M12.5 7.8a4 4 0 0 1 2-3.9', ''),
 'run': p('M7 4.8v14.4a.8.8 0 0 0 1.2.7l11.6-7.2a.8.8 0 0 0 0-1.4L8.2 4.1a.8.8 0 0 0-1.2.7z', tint('green')),
 'build-run': p('M12 5.5v13a.7.7 0 0 0 1.1.6l8.4-6.5a.7.7 0 0 0 0-1.2l-8.4-6.5a.7.7 0 0 0-1.1.6z', tint('green')) + c(6, 12, 3, A) + badge('M6 5.5v2M6 16.5v2M2.5 9.5l1 .7M8.5 14l1 .7M2.5 14.5l1-.7M8.5 10l1-.7'),
 'rebuild': p('M20 11.5A8 8 0 0 0 5.5 7.5L4 9') + p('M4 4.5V9h4.5') + p('M4 12.5A8 8 0 0 0 18.5 16.5L20 15', A) + p('M20 19.5V15h-4.5', A),
 'stop': r(5.5, 5.5, 13, 13, 2.5, tint('red')),
 'pause': r(6, 5, 4, 14, 1, tint('yellow')) + r(14, 5, 4, 14, 1, tint('yellow')),
 'debug': p('M8 9.5a4 4 0 0 1 8 0v5.5a4 4 0 0 1-8 0z', tint('green')) + p('M12 11v7.5M9.5 6L8 4M14.5 6L16 4M8 10.5L4.5 8.5M8 13.5H4M8 16l-3.5 2.5M16 10.5l3.5-2M16 13.5h4M16 16l3.5 2.5'),
 'run-to': p('M4 5.5v13l8-6.5z', tint('green')) + p('M16 4.5v15') + badge('M19.5 4.5v15'),
 'step-over': p('M3.5 14.5a8.5 8.5 0 0 1 15.5-3.5') + p('M19.5 5.5V11H14') + c(12, 18, 2, A + ' ' + F),
 'step-into': p('M12 3v9.5M7.5 8.5l4.5 4.5 4.5-4.5') + c(12, 18.5, 2, A + ' ' + F),
 'step-out': p('M12 13.5V4M7.5 8L12 3.5 16.5 8') + c(12, 18.5, 2, A + ' ' + F),
 'next-inst': p('M3.5 13a8.5 8.5 0 0 1 15.5-3') + p('M19.5 4.5V10H14') + badge('M7 18h1M11.5 18h1M16 18h1'),
 'step-inst': p('M12 3v9M7.5 8l4.5 4.5L16.5 8') + badge('M7 18.5h1M11.5 18.5h1M16 18.5h1'),
 'windows': r(3.5, 4.5, 17, 15, 2) + p('M3.5 9h17') + p('M10.5 9v10.5', A),
 'info': c(12, 12, 8.5) + badge('M12 11.5V16M12 8v.1'),
 'idea': p('M9 17h6M10 20.5h4') + p('M9 17c0-2-3-3.5-3-7.5a6 6 0 0 1 12 0c0 4-3 5.5-3 7.5z', A + ' ' + F),
 'plug': p('M8.5 3v5M15.5 3v5M12 16v5') + p('M6 8h12v2.5a6 6 0 0 1-12 0z', A + ' ' + F),
 'gear': c(12, 12, 3, A + ' ' + F) + p('M10.3 3.5h3.4l.5 2.6 1.7 1 2.5-.9 1.7 2.9-2 1.7v2.2l2 1.7-1.7 2.9-2.5-.9-1.7 1-.5 2.6h-3.4l-.5-2.6-1.7-1-2.5.9-1.7-2.9 2-1.7v-2.2l-2-1.7 1.7-2.9 2.5.9 1.7-1z'),
 'target': c(12, 12, 8) + c(12, 12, 3.5, A + ' ' + F) + p('M12 2v3M12 19v3M2 12h3M19 12h3'),
 'missing': r(4, 4, 16, 16, 2) + badge('M8.5 8.5l7 7M15.5 8.5l-7 7'),
 # places
 'folder': p(FOLDER), 'folder-open': p('M3 18V6.5A1.5 1.5 0 0 1 4.5 5H9l2.5 2.5h7A1.5 1.5 0 0 1 20 9v1.5') + p('M3 18.5L5.5 11.5a1.5 1.5 0 0 1 1.4-1h14.1l-2.6 7.9a1.5 1.5 0 0 1-1.4 1H4a1 1 0 0 1-1-.9z', A + ' ' + F),
 'folder-virtual': p(FOLDER, 'stroke-dasharray="3 2.2"'),
 'workspace': r(3.5, 3.5, 7, 7, 1.5) + r(13.5, 3.5, 7, 7, 1.5) + r(3.5, 13.5, 7, 7, 1.5) + r(13.5, 13.5, 7, 7, 1.5, A + ' ' + F),
 'project': p('M12 3l8 4.5v9L12 21l-8-4.5v-9z', A + ' ' + F) + p('M4 7.5l8 4.5 8-4.5M12 12v9'),
 'file': PAGE, 'file-source': PAGE + badge('M10.5 12L8.5 14.5l2 2.5M13.5 12l2 2.5-2 2.5'), 'file-header': PAGE + badge('M9.5 12v6M14.5 12v6M9.5 15h5'),
 'file-modified': PAGE + c(12, 15, 2, tint('yellow')), 'file-missing': PAGE + p('M9.5 12.5l5 5M14.5 12.5l-5 5', 'stroke="var(--red)"'),
 'file-locked': PAGE + r(8.5, 13.5, 7, 5, 1, A + ' ' + F) + badge('M10 13.5V12a2 2 0 0 1 4 0v1.5'),
 # shell
 'projects': p('M12 3l8 4.5v9L12 21l-8-4.5v-9z') + p('M4 7.5l8 4.5 8-4.5M12 12v9', A),
 'symbols': c(6.5, 6.5, 3) + c(17.5, 17.5, 3, A + ' ' + F) + p('M6.5 9.5V16a1.5 1.5 0 0 0 1.5 1.5h6.5'),
 'files': p(FOLDER), 'open-files': p('M8.5 3.5h7l4.5 4.5v8a1.5 1.5 0 0 1-1.5 1.5h-10A1.5 1.5 0 0 1 7 16V5a1.5 1.5 0 0 1 1.5-1.5z') + p('M15.5 3.5V8H20') + p('M4 7.5V19a1.5 1.5 0 0 0 1.5 1.5H16', A),
 'terminal': r(3, 4.5, 18, 15, 2) + badge('M7 10l3 2.5L7 15M12.5 15.5h4.5'),
 'palette': p('M12 3.5a8.5 8.5 0 1 0 0 17c1.5 0 2-1 1.6-2.2-.5-1.6.5-2.8 2.1-2.8h1.8a3 3 0 0 0 3-3c0-5-3.9-9-8.5-9z') + c(8, 11, 1.1, A + ' ' + F) + c(11.5, 7.5, 1.1, A + ' ' + F) + c(16, 9.5, 1.1, A + ' ' + F),
 'command': p('M5 7l5 5-5 5') + badge('M12.5 17.5h7'), 'home': p('M4 11l8-7 8 7v8.5a1 1 0 0 1-1 1h-4.5V14.5h-5v6H5a1 1 0 0 1-1-1z'),
 'more': c(6, 12, .8) + c(12, 12, .8) + c(18, 12, .8), 'menu': p('M4 7h16M4 12h16M4 17h16'),
 'close': p('M6.5 6.5l11 11M17.5 6.5l-11 11'), 'check': p('M5 12.5l4.5 4.5L19 7.5'),
 'chevron-down': p('M7 10l5 5 5-5'), 'chevron-right': p('M10 7l5 5-5 5'), 'chevron-up': p('M7 14l5-5 5 5'), 'chevron-left': p('M14 7l-5 5 5 5'),
 'pin': p('M9 4h6l-.7 5.5 3.2 3V14h-11v-1.5l3.2-3z') + p('M12 14v6.5', A), 'maximize': r(5, 5, 14, 14, 1), 'restore': r(5, 8.5, 10.5, 10.5, 1) + p('M8.5 8.5V5H19v10.5h-3.5'), 'minimize': p('M5 12h14'),
 'warning': p('M12 4L2.8 19.5h18.4z', tint('yellow')) + p('M12 10v4.5M12 17v.1'), 'error': c(12, 12, 8.5, tint('red')) + p('M9 9l6 6M15 9l-6 6'),
 'question': c(12, 12, 8.5, tint('blue')) + p('M9.5 9.5a2.5 2.5 0 1 1 3.6 2.3c-.8.4-1.1.9-1.1 1.7M12 16.5v.1'), 'success': c(12, 12, 8.5, tint('green')) + p('M8 12.5l2.8 2.8L16 9.5'),
 'case': p('M3 17.5L7.5 6 12 17.5M4.5 14h6') + c(17, 14.5, 3, A) + badge('M20 11v7'), 'regex': p('M14.5 5v8M11 7l7 4M18 7l-7 4', A) + c(7, 17, 1.5), 'highlight': p('M9 14.5l-3 3H3.5v2.5H9l2.5-3') + p('M9 14.5L17.5 4 21 7.5 11.5 17z', A + ' ' + F),
 'selection': p('M4 7V4h3M17 4h3v3M20 17v3h-3M7 20H4v-3', '') + badge('M8 9.5h8M8 14.5h5'), 'edit': p('M4 20l1-4.5L16.5 4 20 7.5 8.5 19z') + badge('M14 6.5l3.5 3.5'),
 'flag': p('M5.5 21V4') + p('M5.5 4.5c4-2 7 2 13 0v9c-6 2-9-2-13 0z', A + ' ' + F), 'reforged': p('M15 6V5.5A1.5 1.5 0 0 0 13.5 4h-8A1.5 1.5 0 0 0 4 5.5v8A1.5 1.5 0 0 0 5.5 15H6') + r(9, 9, 11, 11, 1.5, 'stroke="var(--accent)" fill="var(--accent)"'),
}
out = pathlib.Path(__file__).resolve().parent.parent / 'icons'
out.mkdir(exist_ok=True)
for name, body in ICONS.items():
    (out / f'{name}.svg').write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24" fill="none" '
        'stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">'
        + body + '</svg>\n')
print(len(ICONS), 'icons')
