# lazytmux

A lazygit-style TUI for tmux. It gives you one focused view for server status,
sessions, windows, panes, snapshots, and captured pane output.

```
prefix L -> lazytmux popup -> jump between panels -> act on tmux objects
```

> **Status:** under active development. Source installation is the only supported
> installation path right now; packaged binary releases are not published yet.
> The interface can still change before v0.1.

## Install From Source

Requirements:

- Linux
- tmux 3.2+
- CMake 3.24+
- Clang 19 with GNU libstdc++ for C++23
- [uv](https://docs.astral.sh/uv/) for Python tooling
- tmux-resurrect, optional, for snapshots and `lazytmux save`

Build and install locally:

```bash
LAZYTMUX_BUILD_TESTS=0 ./scripts/configure.sh Release
./scripts/build.sh Release lazytmux
cmake --install build/enable_tsan_false-enable_coverage_false/Release --prefix ~/.local
```

Run the installed binary:

```bash
lazytmux
```

Or run the local build directly:

```bash
./build/enable_tsan_false-enable_coverage_false/Release/lazytmux
```

Bare `lazytmux` launches the TUI. `lazytmux tui` is kept as an explicit command
for scripts and aliases.

To open it as a tmux popup, add this to your tmux config:

```tmux
bind-key L display-popup -E -w 95% -h 90% 'lazytmux'
```

Use `-L <name>` or `-S <path>` before the command when you need a specific tmux
server:

```bash
lazytmux -L work
lazytmux -S /tmp/tmux-1000/default
```

## TUI Keys

```text
Tab / Shift-Tab   focus next / previous panel
0-5               focus main, status, sessions, windows, panes, snapshots
j / k             move down / up in the focused list
Right / l         drill into the related child panel
Left / h          move back to the related parent panel
/ or f            filter the focused list
Enter             open, switch, or restore the selected item
r                 refresh
q                 quit
?                 show keybindings
```

Panel-specific keys:

```text
sessions:   Enter attach, s switch, x kill
windows:    Enter switch, x kill
panes:      Enter switch, s split horizontal, v split vertical, z zoom, b break, x kill
snapshots:  Enter restore, x delete
```

## Commands

```bash
lazytmux
lazytmux tui
lazytmux --help
lazytmux --version
lazytmux attach <session>
lazytmux save
lazytmux list-templates
lazytmux materialize <template> <dir>
lazytmux -L <name> materialize <template> <dir>
lazytmux -S <path> materialize <template> <dir>
```

`save` uses tmux-resurrect when its save script is installed at one of the
standard plugin paths. Snapshots are read from the tmux-resurrect data directory
under `$XDG_DATA_HOME/tmux/resurrect` or `~/.local/share/tmux/resurrect`.

## Configuration

Configuration is loaded from:

```text
$XDG_CONFIG_HOME/lazytmux/config.toml
~/.config/lazytmux/config.toml
```

Example:

```toml
[theme]
border_style = "plain"
focus_border = "#b8bb26"
body_text = "#ebdbb2"

[templates.dev]
windows = [
  { name = "editor", command = "nvim" },
  { name = "server", command = "npm run dev" },
  { name = "shell" },
]
```

Supported theme keys:

```text
focus_border, focus_title, status_text, accent_info, accent_warn,
accent_error, selected_bg, prompt_accent, header_text, border_accent,
body_text, border_style
```

Supported border styles:

```text
plain, rounded, double, thick, quadrant_inside, quadrant_outside
```

## Build Details

The helper scripts wrap this Conan/CMake flow:

```bash
uv sync --group dev
CC=clang-19 CXX=clang++-19 uv run conan install . \
    -s build_type=Debug \
    -s compiler=clang \
    -s compiler.version=19 \
    -s compiler.libcxx=libstdc++11 \
    -s compiler.cppstd=23 \
    --build=missing
cmake --preset conan-enable_tsan_false-enable_coverage_false-debug
cmake --build --preset conan-enable_tsan_false-enable_coverage_false-debug
ctest --preset conan-enable_tsan_false-enable_coverage_false-debug --output-on-failure
```

## Develop

```bash
./scripts/format.sh --check
./scripts/format.sh
./scripts/test.sh Debug
./scripts/test.sh Debug -L live
```

Coverage uses the same Clang 19 toolchain in a separate build directory with
source-based instrumentation enabled:

```bash
# Ubuntu 24.04 package names:
# sudo apt-get install clang-19 llvm-19 g++
./scripts/coverage.sh
```

The HTML report lands at `build/coverage/html/index.html`, and LCOV output lands
at `build/coverage/lcov.info`. CI uploads that LCOV file to Codecov with
`codecov/codecov-action@v6.0.0`; configure the repository secret `CODECOV_TOKEN`
unless tokenless uploads are enabled for the repo in Codecov.

Sanitizers go through Conan options:

```bash
LAZYTMUX_TSAN=1 ./scripts/configure.sh
LAZYTMUX_TSAN=1 ./scripts/build.sh
LAZYTMUX_TSAN=1 ./scripts/test.sh
```

ASan and TSan together is a configure error. The helper enforces it.

## Layout

```text
include/lazytmux/    Public headers.
src/                 Implementation.
tests/               GoogleTest suite.
examples/            Small UI demos.
cmake/               Reusable CMake helpers.
scripts/             Build, test, and format wrappers.
```

## License

MIT. See [LICENSE](./LICENSE).
