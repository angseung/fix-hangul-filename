# fix-hangul-filename

A small Windows command-line tool that fixes **decomposed Hangul file names**.
The executable is `fix-hangul-filename.exe`. The repository also builds
`compare-dirs.exe`, which compares two folder trees and writes the
differences to CSV (see [Compare two directories](#compare-two-directories-compare-dirs)).

Files created on macOS (or copied via some cloud drives, ZIP tools, NAS
shares) store Korean names in Unicode **NFD** form, where each syllable is
split into separate jamo (`한` → `ᄒ` + `ᅡ` + `ᆫ`). On Windows these names
look broken (`ㅎㅏㄴㄱㅡㄹ`), sort incorrectly, and break search.
`fix-hangul-filename` walks a directory tree and renames such files and folders to
the composed **NFC** form.

- Recursively processes **all files and folders at any depth** under the
  given directory
- **Dry run by default** – nothing is changed unless `--fix` is given
- Renames the deepest entries first, so folders and their contents are both
  handled in one pass
- Never overwrites: if the NFC name already exists, the entry is reported as
  a conflict and skipped
- Detects names that were **cut off** (e.g. longer than 255 characters after
  copying from macOS) and asks `y/N` before renaming each of them
- Only Hangul is composed; other NFD text (e.g. `e` + combining accent) is
  left as is
- Unicode-safe command line (`wmain`), UTF-8 console output, long-path aware
- Single `.exe` (uses the standard MSVC runtime, which is present on most
  Windows systems; otherwise install the
  [VC++ Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist))

---

## 1. Install the MSVC toolchain (without the Visual Studio IDE)

You only need the **Build Tools for Visual Studio**, which ship the MSVC
compiler, Windows SDK, CMake and Ninja without the full IDE.

### Option A – winget (recommended)

Open **PowerShell as Administrator** and run one of the following.

Build Tools 2026 (latest):

```powershell
winget install -e --id Microsoft.VisualStudio.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.VC.CMake.Project --includeRecommended"
```

Build Tools 2022:

```powershell
winget install -e --id Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.VC.CMake.Project --includeRecommended"
```

| Component ID                                         | What it installs                          |
|------------------------------------------------------|-------------------------------------------|
| `Microsoft.VisualStudio.Workload.VCTools`            | "Desktop development with C++" workload   |
| `Microsoft.VisualStudio.Component.VC.Tools.x86.x64`  | MSVC x64/x86 compiler and linker          |
| `Microsoft.VisualStudio.Component.VC.CMake.Project`  | CMake + Ninja bundled with the toolchain  |
| `--includeRecommended`                               | Windows SDK and other recommended parts   |

### Option B – installer GUI

1. Go to <https://visualstudio.microsoft.com/downloads/> and, under
   **Tools for Visual Studio**, download **Build Tools for Visual Studio**.
2. Run `vs_BuildTools.exe`.
3. Select the **Desktop development with C++** workload. Make sure
   *MSVC ... x64/x86 build tools*, *Windows 11 SDK* and
   *C++ CMake tools for Windows* are checked on the right.
4. Click **Install**.

### Verify

Open **"x64 Native Tools Command Prompt for VS"** (or
**"Developer PowerShell for VS"**) from the Start menu and run:

```bat
cl
cmake --version
ninja --version
```

All three must be found. These tools are only on `PATH` inside a developer
prompt. To get the same environment in a normal terminal, run `vcvars64.bat`:

```bat
:: Build Tools 2026
"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
:: Build Tools 2022
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
```

---

## 2. Build

All commands below are run **from a developer prompt** in the repository root.
The project uses `CMakePresets.json` (Ninja + `cl.exe`).

```bat
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release
```

The executables are written to `build\msvc-release\bin\` (`fix-hangul-filename.exe`, `compare-dirs.exe`).

### Available presets

| Configure / build preset | Description                                        |
|--------------------------|----------------------------------------------------|
| `msvc-debug`             | MSVC x64 Debug, with tests                         |
| `msvc-release`           | MSVC x64 Release, with tests                       |
| `msvc-release-notest`    | MSVC x64 Release, no tests (no download needed)    |
| `posix-debug`            | GCC/Clang Debug on Linux/macOS (development)       |
| `posix-release`          | GCC/Clang Release on Linux/macOS (development)     |

Test presets exist for `msvc-debug`, `msvc-release`, `posix-debug` and
`posix-release`.

### Tests (GoogleTest + CTest)

Unit tests use **GoogleTest** and are registered with CTest through
`gtest_discover_tests`, so each test case shows up as its own CTest test.

GoogleTest is found in this order:

1. An installed package (`find_package(GTest CONFIG)`), e.g. from vcpkg.
2. Otherwise it is downloaded from GitHub with `FetchContent` (v1.17.0).

On a machine without internet access, either build without tests:

```bat
cmake --preset msvc-release-notest
cmake --build --preset msvc-release-notest
```

or point CMake to a local copy of the GoogleTest sources:

```bat
cmake --preset msvc-release -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=C:/src/googletest
```

### Install (optional)

```bat
cmake --install build\msvc-release
```

Installs `fix-hangul-filename.exe` and `compare-dirs.exe` to `install\msvc-release\bin\`.

---

## 3. VS Code

The repository includes a `.vscode` folder:

| File                    | Purpose                                                      |
|-------------------------|--------------------------------------------------------------|
| `extensions.json`       | Recommends *C/C++* and *CMake Tools*                         |
| `settings.json`         | Makes CMake Tools use `CMakePresets.json`, enables the test explorer |
| `c_cpp_properties.json` | IntelliSense: C++20, include path `include/` (+ GoogleTest headers) |
| `tasks.json`            | Configure / Build (`Ctrl+Shift+B`) / Test tasks using the active preset |
| `launch.json`           | Debug the tool in dry-run mode (asks for a directory)        |

1. Install the recommended extensions.
2. Open the folder. CMake Tools sets up the MSVC environment automatically for
   the `msvc-*` presets, so VS Code does not need to be started from a
   developer prompt.
3. Pick a configure preset (`CMake: Select Configure Preset`), then build.

---

## 4. Usage

```text
fix-hangul-filename [options] <directory>

Options:
  --fix          Actually rename (default is dry run)
  -h, --help     Show this help
  --version      Show version
```

### Dry run (default)

```bat
fix-hangul-filename.exe "D:\Shared\From Mac"
```

```text
Root : D:\Shared\From Mac
Mode : DRY RUN (no changes)

[DRY-RUN]   FILE  D:\Shared\From Mac\사진\2026년 여행\제주도\바다.jpg
               -> D:\Shared\From Mac\사진\2026년 여행\제주도\바다.jpg
[DRY-RUN]   DIR   D:\Shared\From Mac\사진\2026년 여행\제주도
               -> D:\Shared\From Mac\사진\2026년 여행\제주도
[DRY-RUN]   DIR   D:\Shared\From Mac\사진\2026년 여행
               -> D:\Shared\From Mac\사진\2026년 여행
[CONFLICT]  FILE  D:\Shared\From Mac\중복.txt
               -> D:\Shared\From Mac\중복.txt  (target already exists, skipped)
[DRY-RUN]   DIR   D:\Shared\From Mac\사진
               -> D:\Shared\From Mac\사진
[DRY-RUN]   FILE  D:\Shared\From Mac\보고서_최종.docx
               -> D:\Shared\From Mac\보고서_최종.docx

Scanned    : 8
Candidates : 6
Truncated  : 0
Conflicts  : 1
Errors     : 0

Dry run only. Re-run with --fix to apply.
```

Each entry is printed with its **full current path** and, on the `->` line,
the **full path right after that entry is renamed**. Entries are listed
deepest first, in the order they are renamed, so parent folders appear on
later lines. The current path is shown in its original NFD
form; depending on the console font it may already look composed.

### Apply the changes

```bat
fix-hangul-filename.exe --fix "D:\Shared\From Mac"
```

Lines are printed as `[RENAMED]` instead of `[DRY-RUN]`.

### Truncated names (confirmation)

A name that is 255 characters in NFC on macOS can be up to 765 characters in
NFD, but Windows allows only 255 UTF-16 characters per name. When such a file
is copied to Windows, its name is cut off at the limit, often in the middle of
a syllable and without its extension. Composing it cannot bring back what was
cut off, so the result is still broken.

An entry is flagged as `[TRUNCATED]` if its name

- is 255 UTF-16 characters long (the Windows limit), or
- still contains conjoining jamo after composition (a syllable was cut off).

In dry-run mode these are only listed. With `--fix` the tool asks for each one:

```text
[TRUNCATED] FILE  D:\Shared\From Mac\아주 긴 회의록 제목 ... 2026년 하
               -> D:\Shared\From Mac\아주 긴 회의록 제목 ... 2026년 하  (name may be truncated, 255 chars)
               Rename anyway? [y/N]: n
[SKIPPED]   FILE  D:\Shared\From Mac\아주 긴 회의록 제목 ... 2026년 하
               -> D:\Shared\From Mac\아주 긴 회의록 제목 ... 2026년 하  (kept original name)
```

`y` / `yes` renames the entry, `n` / `no` or just Enter keeps the original
name. If the input ends without an answer (e.g. `< NUL`), the answer is
treated as `n`, so unattended runs never rename truncated entries.

### Output tags

| Tag          | Meaning                                                   |
|--------------|-----------------------------------------------------------|
| `[DRY-RUN]`  | Would be renamed (dry run)                                |
| `[RENAMED]`  | Renamed successfully (`--fix`)                            |
| `[CONFLICT]` | An entry with the NFC name already exists; skipped        |
| `[TRUNCATED]`| Name may be cut off; listed (dry run) or asked `y/N` (`--fix`) |
| `[SKIPPED]`  | Truncated entry kept as is (answered `n`)                 |
| `[ERROR]`    | Rename or traversal failed (e.g. file in use, no access)  |

### Exit codes

| Code | Meaning                                          |
|------|--------------------------------------------------|
| `0`  | Success, no conflicts or errors                  |
| `1`  | Finished, but at least one conflict or error     |
| `2`  | Invalid arguments or directory not found         |

### Notes

- The **root directory itself is not renamed**, only its contents.
- Directory symlinks/junctions are **not followed**; the link itself is
  renamed if its own name is decomposed.
- Folders you cannot read are skipped silently.
- Files that are open in another program cannot be renamed on Windows and
  are reported as `[ERROR]`. Close them and run again; already-fixed entries
  are simply not found the second time.
- For paths longer than 260 characters, Windows long path support must be
  turned on; see [Long paths](#long-paths-over-260-characters).
- Always review the dry-run output first, and keep a backup of important data.

### Long paths (over 260 characters)

By default, Windows programs cannot use paths longer than 260 characters
(`MAX_PATH`). Deep folder trees copied from macOS often go over this limit,
because NFD names are longer than the same names in NFC.

Both executables declare `longPathAware` in their manifest
(`src/app.manifest`), but Windows only honors it when the system-wide
**`LongPathsEnabled`** setting is on. If it is off, entries in long paths are
not found or are reported as `[ERROR]`.

Check the setting (`1` = on, `0` or "property does not exist" = off):

```powershell
Get-ItemPropertyValue 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' -Name LongPathsEnabled
```

```bat
reg query HKLM\SYSTEM\CurrentControlSet\Control\FileSystem /v LongPathsEnabled
```

In `cmd`, `0x1` means on.

Turn it on once, in **PowerShell as Administrator**:

```powershell
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem" -Name LongPathsEnabled -Value 1 -PropertyType DWORD -Force
```

On managed PCs the same setting is also available as a group policy:
*Computer Configuration → Administrative Templates → System → Filesystem →
Enable Win32 long paths*. Policy may override the registry value, so ask your
administrator if the value goes back to `0`.

The setting applies to programs started after the change. Open a new
terminal (or sign out and back in) before running the tools again.

> Explorer and some other programs do not support long paths even with this
> setting on, so files deep in a tree may still be hard to open there.

### Compare two directories (compare-dirs)

`compare-dirs.exe` compares every file under two directories that should have
the same folder layout (e.g. an original and its copy) and writes the
differences to a CSV file.

```text
compare-dirs [options] <dir_a> <dir_b>

Options:
  -o, --output <file>  CSV file to write (default: compare-dirs.csv)
  --all                Also list identical files
  --no-progress        Do not show the progress bar
  -h, --help           Show this help
  --version            Show version
```

```bat
compare-dirs.exe -o result.csv "D:\Original" "E:\Copy from Mac"
```

How entries are compared:

1. Entries are **paired by relative path**. Hangul in every path component is
   composed to NFC first, so an NFD name (copied from macOS) pairs with the
   same NFC name. NFD–NFD and NFC–NFC pairs work as usual.
2. File pairs with a **different size** are reported without being read.
3. Files with the **same size are compared byte by byte**, stopping at the
   first difference (no hashing; no false matches, and the first differing
   offset is reported).
4. A directory that exists on one side only, or that is a file on the other
   side, is reported **once**; its contents are not listed.
5. Symlinks/junctions are not followed and are reported as errors.

The CSV is UTF-8 **with BOM** (Hangul shows correctly in Excel), CRLF line
endings, one row per entry, sorted by relative path:

| Column              | Meaning                                                         |
|---------------------|-----------------------------------------------------------------|
| `status`            | `identical`, `content_differs`, `size_differs`, `only_in_a`, `only_in_b`, `type_mismatch`, `error` |
| `kind`              | `file`, `dir`, `other`, or e.g. `file/dir` for a type mismatch   |
| `relative_path`     | Pairing key (NFC)                                               |
| `a_path`, `b_path`  | Absolute paths as stored on disk                                |
| `a_size`, `b_size`  | Size in bytes (files only)                                      |
| `size_diff`         | `b_size - a_size`                                               |
| `a_mtime`, `b_mtime`| Last modified time, ISO 8601 local time with UTC offset         |
| `newer`             | `a`, `b` or `same`                                              |
| `mtime_diff_sec`    | `b_mtime - a_mtime` in seconds                                  |
| `first_diff_offset` | First differing byte (`content_differs` only)                   |
| `name_normalized`   | `yes` if the two names differ only in NFD/NFC form              |
| `error`             | Read errors, unreadable folders, names that collide after NFC   |

While running, a tqdm-style progress line is shown on the console (stderr):
the number of entries while each tree is scanned, then the comparison
progress by bytes, with files done, elapsed time, estimated time left and
read speed:

```text
Comparing  61%|████████████▎       | 18/31 files, 359.00 MiB/585.00 MiB [00:03<00:02, 98.50 MiB/s]
```

The progress line is shown only when stderr is a console, so it does not end
up in redirected output; `--no-progress` turns it off. Errors found during
the run are printed after the progress line (and are also in the CSV).

At the end the console shows a summary (files compared, identical,
differences per status, errors).

| Exit code | Meaning                                  |
|-----------|------------------------------------------|
| `0`       | No differences and no errors             |
| `1`       | Differences or errors found              |
| `2`       | Invalid arguments or directory not found |
| `3`       | The CSV file could not be written        |

---

## 5. Development environment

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
gersemi -i CMakeLists.txt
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

## 6. Project layout

```text
.
├── CMakeLists.txt                # project options + add_subdirectory
├── CMakePresets.json
├── .clang-format                 # Google style + include grouping
├── .editorconfig
├── .gersemirc                    # CMake formatting (gersemi)
├── .pre-commit-config.yaml       # gersemi + clang-format hooks
├── .vscode/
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
