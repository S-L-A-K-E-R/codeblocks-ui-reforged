#!/usr/bin/env python3
"""Builds UI Reforged: the plugin (.cbplugin) and the installer (.exe).

    python build.py            build everything into dist/
    python build.py plugin     only the plugin
    python build.py clean

Needs Python 3.8+ and a 64-bit MinGW-w64 g++ (12 or newer), on Windows or Linux.
Headers of Code::Blocks 25.03 and wxWidgets 3.2.7 are downloaded once into build/deps.
Nothing has to be compiled but this repository: plugin/abi/*.def lists the functions the
plugin takes from the two libraries, which is all the linker wants to know.
"""
import concurrent.futures
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent
BUILD, DIST, DEPS = ROOT / 'build', ROOT / 'dist', ROOT / 'build' / 'deps'
VERSION = (ROOT / 'VERSION').read_text().strip()
DOWNLOADS = {
    'wxWidgets-3.2.7': (
        ['https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.7/wxWidgets-3.2.7.tar.bz2'],
        '69a1722f874d91cd1c9e742b72df49e0fab02890782cf794791c3104cee868c6', ('include/',)),
    'codeblocks_25.03': (
        ['http://archive.ubuntu.com/ubuntu/pool/universe/c/codeblocks/codeblocks_25.03%2Bdfsg.orig.tar.xz',
         'http://deb.debian.org/debian/pool/main/c/codeblocks/codeblocks_25.03%2Bdfsg.orig.tar.xz'],
        '7f773ba895b9f21585647975742229388ab22130ead0e40425f7cf41ca8eccd9',
        ('src/include/', 'src/sdk/wxscintilla/include/')),
}
WARNINGS = ('-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-cast-function-type '
            '-Wno-deprecated-copy -Wno-ignored-attributes -Wno-ignored-qualifiers -Wno-deprecated-declarations').split()
DEFINES = '-D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE'.split()
STATIC = '-static -static-libgcc -static-libstdc++ -s'.split()


def tool(name):
    """Finds a MinGW tool, with or without the cross-compiler prefix."""
    for candidate in (f'x86_64-w64-mingw32-{name}-posix', f'x86_64-w64-mingw32-{name}', name):
        if shutil.which(candidate) and not (candidate == name and os.name != 'nt'):
            return candidate
    sys.exit(f'{name} was not found. Install MinGW-w64 (64-bit) and put its bin folder on PATH.')


def run(*command):
    result = subprocess.run([str(part) for part in command], capture_output=True, text=True)
    if result.stdout or result.stderr:
        print(result.stdout + result.stderr, end='')
    if result.returncode:
        sys.exit(f'failed: {" ".join(str(part) for part in command[:6])} ...')


def fetch(name):
    """Downloads one dependency, checks it, and unpacks only its headers."""
    target = DEPS / name
    if target.exists():
        return target
    urls, digest, wanted = DOWNLOADS[name]
    DEPS.mkdir(parents=True, exist_ok=True)
    archive = DEPS / (name + '.tar')
    for url in urls:
        try:
            print('downloading', url)
            urllib.request.urlretrieve(url, archive)
            break
        except OSError as error:
            print('  ', error)
    else:
        sys.exit(f'{name} could not be downloaded.')
    if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
        sys.exit(f'{name}: the download does not match its checksum.')
    partial = DEPS / (name + '.part')
    shutil.rmtree(partial, ignore_errors=True)
    with tarfile.open(archive) as tar:
        for member in tar:
            inner = member.name.split('/', 1)[-1]
            if member.isfile() and inner.startswith(wanted):
                path = partial / inner
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(tar.extractfile(member).read())
    archive.unlink()
    partial.rename(target)
    return target


def compile_all(sources, folder, flags):
    folder.mkdir(parents=True, exist_ok=True)
    headers = max(path.stat().st_mtime for path in [ROOT / 'VERSION', *sources[0].parent.glob('*.h')])
    objects, stale = [], []
    for source in sources:
        output = folder / (source.stem + '.o')
        objects.append(output)
        if not output.exists() or output.stat().st_mtime < max(source.stat().st_mtime, headers):
            stale.append((source, output))
    compiler = tool('g++')
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        for _ in pool.map(lambda job: run(compiler, *flags, '-c', job[0], '-o', job[1]), stale):
            pass
    return objects


def build_plugin():
    wx, cb = fetch('wxWidgets-3.2.7'), fetch('codeblocks_25.03')
    # wxWidgets' stock settings plus the one change Code::Blocks insists on.
    setup = BUILD / 'setup' / 'wx' / 'setup.h'
    setup.parent.mkdir(parents=True, exist_ok=True)
    text = (wx / 'include/wx/msw/setup.h').read_text()
    text = text.replace('#define wxUSE_GRAPHICS_DIRECT2D 0', '#define wxUSE_GRAPHICS_DIRECT2D wxUSE_GRAPHICS_CONTEXT')
    if not setup.exists() or setup.read_text() != text:
        setup.write_text(text)

    includes = [cb / 'src/include', cb / 'src/sdk/wxscintilla/include', cb / 'src/include/tinyxml',
                cb / 'src/include/scripting/include', wx / 'include', BUILD / 'setup']
    flags = ['-std=gnu++17', '-O2', '-mthreads', *WARNINGS, *DEFINES, '-DHAVE_W32API_H', '-D__WXMSW__', '-DWXUSINGDLL',
             '-DBUILDING_PLUGIN', '-DwxUSE_UNICODE']
    for include in includes:
        flags += ['-isystem', include]
    objects = compile_all(sorted((ROOT / 'plugin').glob('*.cpp')), BUILD / 'plugin', flags)

    libraries = []
    for definition in sorted((ROOT / 'plugin/abi').glob('*.def')):
        library = BUILD / f'lib{definition.stem}.a'
        run(tool('dlltool'), '-d', definition, '-l', library)
        libraries.append(library)
    dll = BUILD / 'UIReforged.dll'
    run(tool('g++'), '-shared', *STATIC, '-o', dll, *objects, *libraries,
        *'-lgdiplus -lcomctl32 -luxtheme -lgdi32 -lmsimg32 -lole32 -luuid -loleacc -lwinhttp -lshell32'.split())

    resources = BUILD / 'UIReforged.zip'
    with zipfile.ZipFile(resources, 'w', zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('manifest.xml', (ROOT / 'packaging/manifest.xml.in').read_text().replace('@VERSION@', VERSION))
        for path in sorted([*(ROOT / 'themes').glob('*.theme'), *(ROOT / 'icons').glob('*.svg')]):
            archive.write(path, path.name)
    DIST.mkdir(exist_ok=True)
    package = DIST / 'UIReforged.cbplugin'
    with zipfile.ZipFile(package, 'w', zipfile.ZIP_DEFLATED) as archive:
        archive.write(dll, dll.name)
        archive.write(resources, resources.name)
    print(package.relative_to(ROOT), f'{package.stat().st_size // 1024} KB')


def build_installer():
    work = BUILD / 'installer'
    work.mkdir(parents=True, exist_ok=True)
    lines = [f'1 ICON "{(ROOT / "packaging/reforged.ico").as_posix()}"',
             f'1 24 "{(ROOT / "installer/setup.manifest").as_posix()}"',
             f'101 RCDATA "{(BUILD / "UIReforged.dll").as_posix()}"',
             f'102 RCDATA "{(BUILD / "UIReforged.zip").as_posix()}"']
    lines += [f'{200 + i} RCDATA "{path.as_posix()}"' for i, path in enumerate(sorted((ROOT / 'themes').glob('*.theme')))]
    numbers = ','.join((VERSION + '.0').split('.'))
    lines.append(f'''1 VERSIONINFO
FILEVERSION {numbers}
PRODUCTVERSION {numbers}
BEGIN
  BLOCK "StringFileInfo" BEGIN BLOCK "040904b0" BEGIN
    VALUE "ProductName", "UI Reforged for Code::Blocks"
    VALUE "FileDescription", "UI Reforged Setup"
    VALUE "FileVersion", "{VERSION}"
    VALUE "ProductVersion", "{VERSION}"
    VALUE "LegalCopyright", "S-L-A-K-E-R and contributors, GPL-3.0-or-later"
  END END
  BLOCK "VarFileInfo" BEGIN VALUE "Translation", 0x409, 1200 END
END''')
    script = work / 'setup.rc'
    script.write_text('\n'.join(lines) + '\n')
    compiled = work / 'setup.res.o'
    run(tool('windres'), script, '-O', 'coff', '-o', compiled)
    flags = ['-std=gnu++17', '-Os', *WARNINGS, *DEFINES, f'-DREFORGED_VERSION=L"{VERSION}"']
    objects = compile_all(sorted((ROOT / 'installer').glob('*.cpp')), work, flags)
    DIST.mkdir(exist_ok=True)
    program = DIST / 'UIReforged-Setup.exe'
    run(tool('g++'), '-mwindows', '-municode', *STATIC, '-o', program, *objects, compiled,
        *'-lgdiplus -lgdi32 -lshell32 -lshlwapi -lole32 -luuid -lversion -ladvapi32'.split())
    print(program.relative_to(ROOT), f'{program.stat().st_size // 1024} KB')


if __name__ == '__main__':
    goal = sys.argv[1] if len(sys.argv) > 1 else 'all'
    if goal == 'clean':
        shutil.rmtree(BUILD, ignore_errors=True)
        shutil.rmtree(DIST, ignore_errors=True)
    elif goal in ('all', 'plugin'):
        build_plugin()
        if goal == 'all':
            build_installer()
    else:
        sys.exit(__doc__)
