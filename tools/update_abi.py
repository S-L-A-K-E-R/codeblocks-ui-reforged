#!/usr/bin/env python3
"""Refreshes plugin/abi/*.def after the plugin starts using new Code::Blocks or wxWidgets functions.

    python tools/update_abi.py "C:/Program Files/CodeBlocks"

Takes the object files in build/plugin, finds what they still miss, and looks up which of the
two libraries offers it. Only names are written; nothing from the libraries is copied.
"""
import pathlib
import re
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def exports(path):
    """{name: is_data} for a 64-bit DLL."""
    raw = path.read_bytes()
    head = struct.unpack_from('<I', raw, 0x3c)[0]
    count, optional = struct.unpack_from('<H', raw, head + 6)[0], struct.unpack_from('<H', raw, head + 20)[0]
    sections = []
    for i in range(count):
        at = head + 24 + optional + 40 * i
        size, address, stored, offset = struct.unpack_from('<IIII', raw, at + 8)
        sections.append((address, max(size, stored), offset, struct.unpack_from('<I', raw, at + 36)[0]))

    def offset(address):
        for start, size, where, flags in sections:
            if start <= address < start + size:
                return address - start + where, bool(flags & 0x20000000)
        return None, False
    table = offset(struct.unpack_from('<I', raw, head + 24 + 112)[0])[0]
    functions, name_table, ordinals = struct.unpack_from('<III', raw, table + 28)
    result = {}
    for i in range(struct.unpack_from('<I', raw, table + 24)[0]):
        name = offset(struct.unpack_from('<I', raw, offset(name_table)[0] + 4 * i)[0])[0]
        ordinal = struct.unpack_from('<H', raw, offset(ordinals)[0] + 2 * i)[0]
        address = struct.unpack_from('<I', raw, offset(functions)[0] + 4 * ordinal)[0]
        result[raw[name:raw.index(b'\0', name)].decode()] = not offset(address)[1]
    return result


def main():
    folder = pathlib.Path(sys.argv[1])
    objects = sys.argv[2] if len(sys.argv) > 2 else ROOT / 'build/plugin'
    nm = 'x86_64-w64-mingw32-nm' if sys.platform != 'win32' else 'nm'
    listing = subprocess.run([nm, *map(str, pathlib.Path(objects).glob('*.o'))], capture_output=True, text=True).stdout
    wanted = {re.sub(r'^(__imp_|\.refptr\.)', '', name) for name in re.findall(r'^ +U (\S+)$', listing, re.M)}
    for library in (folder / 'codeblocks.dll', folder / 'wxmsw32u_gcc_custom.dll'):
        offered = exports(library)
        used = sorted(wanted & offered.keys())
        target = ROOT / 'plugin/abi' / (library.stem + '.def')
        target.parent.mkdir(exist_ok=True)
        target.write_text(f'LIBRARY "{library.name}"\nEXPORTS\n' + ''.join(f'    {name}{" DATA" if offered[name] else ""}\n' for name in used))
        print(target.relative_to(ROOT), len(used))


main()
