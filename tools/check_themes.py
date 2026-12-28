#!/usr/bin/env python3
"""Checks every theme and gathers the community themes for the gallery.

    python tools/check_themes.py                 check themes/ and community/
    python tools/check_themes.py gallery.txt     also write the gallery file

Missing or mistyped colours are errors. Low contrast is an error for the themes
shipped with the plugin and a warning for community themes: their look, their call.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
COLOURS = ('chrome panel editor raised line text muted accent on_accent selection red green yellow blue comment doc '
           'keyword type string character number preprocessor operator function').split()
# ink, paper, ratio: the same limits as in plugin/theme.cpp
LIMITS = [('text', 'panel', 4.5), ('text', 'editor', 4.5), ('text', 'selection', 4.5), ('muted', 'panel', 4.5), ('on_accent', 'accent', 4.5), ('accent', 'panel', 3.0),
          *((name, 'editor', 3.0) for name in 'red green yellow blue comment doc'.split()),
          *((name, 'editor', 4.5) for name in 'keyword type string character number preprocessor operator function'.split())]


def parse(path):
    values = {}
    for line in path.read_text(encoding='utf-8-sig').splitlines():
        line = line.strip()
        if line and line[0] not in '#;[' and '=' in line:
            key, value = line.split('=', 1)
            values[key.strip().lower()] = re.split(r'\s#', value.strip(), maxsplit=1)[0].strip()
    return values


def luminance(colour):
    parts = [int(colour[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    r, g, b = (v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4 for v in parts)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(a, b):
    low, high = sorted((luminance(a), luminance(b)))
    return (high + 0.05) / (low + 0.05)


def check(path, strict):
    errors, warnings = [], []
    if not re.fullmatch(r'[a-z0-9][a-z0-9-]{0,39}', path.stem):
        errors.append('the file name may only have small letters, digits and hyphens')
    if path.stat().st_size > 16384:
        errors.append('the file is larger than 16 KB')
    values = parse(path)
    for key in ('name', 'author', 'tagline', 'kind'):
        if not values.get(key):
            errors.append(f'"{key}" is missing')
        elif len(values[key]) > 60:
            errors.append(f'"{key}" is longer than 60 characters')
    if values.get('kind') not in ('dark', 'light'):
        errors.append('"kind" must be dark or light')
    bad = [key for key in COLOURS if not re.fullmatch(r'#[0-9a-fA-F]{6}', values.get(key, ''))]
    if bad:
        errors.append('missing or not written as #rrggbb: ' + ', '.join(bad))
    else:
        for ink, paper, ratio in LIMITS:
            found = contrast(values[ink], values[paper])
            if found < ratio:
                (errors if strict else warnings).append(f'{ink} on {paper} has a contrast of {found:.1f}; aim for {ratio}')
    return values, errors, warnings


def main():
    failed, names, gallery = False, {}, []
    for folder, strict in (('themes', True), ('community', False)):
        for path in sorted((ROOT / folder).glob('*')):
            where = path.relative_to(ROOT).as_posix()
            if path.name == 'README.md':
                continue
            if path.suffix != '.theme':
                print(f'ERROR   {where}: only .theme files belong here')
                failed = True
                continue
            values, errors, warnings = check(path, strict)
            for key in (path.stem, values.get('name', '').lower()):
                if names.setdefault(key, where) != where:
                    errors.append(f'the name "{key}" is taken by {names[key]}')
            for text in errors:
                print(f'ERROR   {where}: {text}')
            for text in warnings:
                print(f'warning {where}: {text}')
            failed |= bool(errors)
            if folder == 'community':
                gallery.append(f'=== {path.stem}\n{path.read_text(encoding="utf-8-sig").strip()}\n')
    if failed:
        sys.exit(1)
    if len(sys.argv) > 1:
        pathlib.Path(sys.argv[1]).write_text(''.join(gallery), encoding='utf-8', newline='\n')
    print(f'{len(gallery)} community themes, all fine')


if __name__ == '__main__':
    main()
