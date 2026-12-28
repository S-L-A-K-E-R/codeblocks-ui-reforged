# The installer

`UIReforged-Setup.exe` is one file with everything inside. It needs no internet connection.

It looks for Code::Blocks in the registry, among running programs and in the usual folders. You can also press **Browse**, or drop the folder or `codeblocks.exe` on the window. Before it installs, it checks that Code::Blocks is the 64-bit 25.03 and has every function the plugin uses.

| | Only me | Everyone on this PC |
| --- | --- | --- |
| Plugin | `%APPDATA%\CodeBlocks\share\codeblocks\plugins` | `share\CodeBlocks\plugins` in the Code::Blocks folder |
| Administrator rights | No | Yes |

An update keeps the theme you have, unless you click another one.

Your settings are copied to `default.conf.before-reforged` first, next to the original in `%APPDATA%\CodeBlocks`.

## Command line

For classrooms and scripts:

```bat
UIReforged-Setup.exe /S /all /theme=calcite
UIReforged-Setup.exe /S /dir="D:\Tools\CodeBlocks"
UIReforged-Setup.exe /S /uninstall
```

| Switch | |
| --- | --- |
| `/S` | No window |
| `/dir="..."` | Folder of `codeblocks.exe`, if it isn't found by itself |
| `/all` | For everyone on this PC |
| `/theme=name` | Theme to start with |
| `/uninstall` | Remove |

| Exit code | |
| --- | --- |
| 0 | Done |
| 1 | Failed |
| 2 | No suitable Code::Blocks found |
| 3 | Code::Blocks is running; close it first |
