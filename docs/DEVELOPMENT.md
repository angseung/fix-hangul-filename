# Development

Notes for working on fix-hangul-filename itself. For building and using the
tools, see the [README](../README.md). All commands are run from the
repository root.

## 1. Development environment

Formatting is enforced with [pre-commit](https://pre-commit.com/) hooks
(`.pre-commit-config.yaml`):

| Hook           | Version | Applies to                       | Config          |
|----------------|---------|----------------------------------|-----------------|
| `gersemi`      | 0.17.1  | `CMakeLists.txt`, `*.cmake`      | `.gersemirc`    |
| `clang-format` | 19.1.7  | C/C++ sources and headers        | `.clang-format` |

`.editorconfig` sets UTF-8, LF line endings and 2-space indentation for
editors.

### Install the tools with uv

Install [uv](https://docs.astral.sh/uv/) first, if needed:

```powershell
winget install -e --id astral-sh.uv
```

Then install the tools (versions match the pinned hooks):

```powershell
uv tool install pre-commit
uv tool install clang-format==19.1.7
uv tool install gersemi==0.17.1
```

If the commands are not found afterwards, run `uv tool update-shell` and
open a new terminal.

> pre-commit creates its own environments for the hooks, so the global
> `clang-format` and `gersemi` are only needed for editor integration
> (e.g. format on save in VS Code) or for running them by hand.

### Enable the hooks

In the repository root:

```powershell
pre-commit install            # run the hooks on every git commit
pre-commit run --all-files    # check the whole tree once
```

To format manually without committing:

```powershell
clang-format -i src/*.cpp include/fix_hangul_filename/*.h tests/*.cpp
gersemi -i CMakeLists.txt src/CMakeLists.txt tests/CMakeLists.txt
```

### Tool locations (for antivirus / application allowlists)

If security software blocks the tools, allow these folders. Confirm the
actual paths on your machine with the commands in the last column.

| What                                   | Default location (Windows)            | Check with          |
|----------------------------------------|---------------------------------------|---------------------|
| Tool launchers (`*.exe`)               | `%USERPROFILE%\.local\bin`            | `uv tool dir --bin` |
| Tool environments (real binaries)      | `%APPDATA%\uv\data\tools`             | `uv tool dir`       |
| Python used by uv                      | `%APPDATA%\uv\python`                 | `uv python dir`     |
| uv cache                               | `%LOCALAPPDATA%\uv\cache`             | `uv cache dir`      |
| pre-commit hook environments           | `%USERPROFILE%\.cache\pre-commit`     | see below           |

The hook environments live in randomly named `repoXXXXXXXX` folders that
change when a hook version changes, so allow the whole
`.cache\pre-commit` folder. To list the executables the hooks actually run:

```powershell
Get-ChildItem "$env:USERPROFILE\.cache\pre-commit" -Recurse -Include clang-format.exe,gersemi.exe,python.exe -ErrorAction SilentlyContinue | Select-Object FullName
```

---

## 2. Project layout

```text
.
├── CMakeLists.txt                # project options + add_subdirectory
├── CMakePresets.json
├── .clang-format                 # Google style + include grouping
├── .editorconfig
├── .gersemirc                    # CMake formatting (gersemi)
├── .pre-commit-config.yaml       # gersemi + clang-format hooks
├── .vscode/
├── docs/
│   └── DEVELOPMENT.md            # this file
├── include/fix_hangul_filename/
│   ├── dir_comparer.h            # Two-tree comparison and CSV output
│   ├── hangul_composer.h         # NFD -> NFC Hangul composition
│   └── name_fixer.h              # Directory scan and rename
├── src/
│   ├── CMakeLists.txt            # core library + executables
│   ├── compare_dirs_main.cpp     # compare-dirs CLI entry point
│   ├── dir_comparer.cpp
│   ├── hangul_composer.cpp
│   ├── name_fixer.cpp
│   ├── main.cpp                  # CLI entry point (wmain on Windows)
│   └── app.manifest              # longPathAware
└── tests/                        # GoogleTest
    ├── CMakeLists.txt
    ├── dir_comparer_test.cpp
    ├── hangul_composer_test.cpp
    └── name_fixer_test.cpp
```

### How the composition works

The tool uses the algorithm from the Unicode Standard §3.12
(*Conjoining Jamo Behavior*):

```text
LV  = 0xAC00 + (L - 0x1100) * 588 + (V - 0x1161) * 28
LVT = LV + (T - 0x11A7)
```

Only modern conjoining jamo (`U+1100–U+1112`, `U+1161–U+1175`,
`U+11A8–U+11C2`) are composed. Lone jamo and compatibility jamo
(`U+3131…`) are left untouched.
