# lazytmux

A lazygit-style TUI for tmux. It gives you one focused view for server status,
sessions, windows, panes, snapshots, and captured pane output.

```
prefix L -> lazytmux popup -> jump between panels -> act on tmux objects
```

> **[v0.4.0](docs/v0.4.md)** upgrades the UI to FTXUI 7 and updates the Linux build tools.
> Existing shortcuts and configuration files still work. The minimum tmux version is 3.2.

## Linux Archive

The archive targets x86_64 Linux with glibc 2.39 or newer (Ubuntu 24.04+).
It includes the C++ runtime libraries. tmux 3.2+ must be installed separately.
To verify and unpack a downloaded archive:

```bash
sha256sum -c lazytmux-<version>-linux-x86_64.tar.gz.sha256
tar -xzf lazytmux-<version>-linux-x86_64.tar.gz
./lazytmux-<version>-linux-x86_64/bin/lazytmux
```

Keep `bin/` and `lib/` together when moving the installation. Source builds
can produce the same archive with `./scripts/package.sh` after a Release build.

## Install From Source

Requirements:

- Linux
- tmux 3.2+
- CMake 3.24+ (CI uses 4.5.2)
- Clang with C++23 support and GNU libstdc++ (CI uses [LLVM 23](https://apt.llvm.org/))
- [uv](https://docs.astral.sh/uv/) for Python tooling
- tmux-resurrect, optional, for snapshots and `lazytmux save`

The first build downloads the pinned dependencies and creates a default Conan
profile if one doesn't exist. The scripts prefer Clang 23 and also look for
Clang 19–22. Set `CC` and `CXX` to select a specific compiler.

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

Bare `lazytmux` launches the TUI in a terminal at least 60x18. Below 100x30,
a compact layout shows the focused panel; all panels remain accessible.
With no server running, press `2` then `n` to create the first session. Opening the TUI alone
does not start a server. `lazytmux tui` is also available for scripts and aliases.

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
T                 materialize a configured template
g                 search all sessions, windows, and panes with a preview
p                 pick a session or create a project session
:                 command prompt (Tab completion, Up/Down history)
Esc               cancel a background snapshot operation
```

Panel-specific keys:

```text
sessions:   n new, R rename, Enter attach/switch, s switch, x kill
windows:    n new, R rename, Enter switch, x kill, m move, L layout
panes:      Enter switch, s split horizontal, v split vertical, z zoom, b break, x kill
            J join into another window, S swap, o rotate, L layout
snapshots:  s save, Enter restore, x delete
```

Create prompts ask for a name and working directory. `Ctrl-U` clears a prompt,
`Ctrl-W` removes the previous word, and `Esc` cancels. Unicode editing preserves
graphemes; `Home` and `End` move to the ends of the input. Bracketed paste is
literal text, never shortcuts. Pasted line breaks become spaces; pastes over
64 KiB are discarded. Destructive actions ask
for confirmation. Switch actions need a client on the selected server; when
outside that server, use `Enter` in Sessions to attach first.

`T` picks a configured template, working directory, and session name. `p` picks
an existing session or starts the new-project flow. Directory choices include
the current directory and optional zoxide results, with manual entry available.
Pickers accept fuzzy text, arrow keys, Enter, and Esc; Ctrl-U clears the filter.

`g` searches the selected server by session/window name, pane command, or working
directory. It previews the selected pane and Enter switches or attaches directly
to that target. Read-only tmux queries run in the background with a 500 ms cache;
the last result remains visible during refresh. Snapshot lists refresh separately.

Command mode accepts a guarded subset of tmux commands with positional arguments:

```text
new-session scratch /tmp
rename-session "old name" "new name"
kill-pane %12
move-window @4 work
join-pane %12 @8
rotate-window @8 up
save
```

Tab cycles supported commands and known targets. Up/Down recalls up to 100
commands for the current TUI run. A leading `-t TARGET` is also accepted where
a target is expected. Commands use the same confirmation and hosting-pane guards
as panel actions. Shell commands, tmux command sequences, and unlisted commands
are rejected. See [the command reference](docs/v0.3.md#command-mode).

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
standard plugin paths (`~/.tmux/plugins`, `~/.config/tmux/plugins`, or
`~/.local/share/tmux/plugins`). Snapshots use the selected server's
`@resurrect-dir` when set. Otherwise, an existing `~/.tmux/resurrect` takes
precedence, followed by `$XDG_DATA_HOME/tmux/resurrect` or
`~/.local/share/tmux/resurrect`.

TUI save and restore run in the background with a 120-second limit. Esc cancels
the operation. Quit and handoff cancel it and wait for child-process cleanup;
deletion is blocked while it runs. Cancellation kills the script's process group
and reaps its direct child. Restore errors or cancellation restore the previous
`last` link, but cannot undo partially restored tmux sessions. Keep a client
attached to the selected server. Restore rejects paths containing whitespace
or glob characters before changing the link; tmux-resurrect does not quote
all of those paths.
Save errors or cancellation can leave a partial snapshot. Save and restore
report script stderr as failure even when the script exits zero.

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

[keys]
"app.global_search" = "Ctrl-p"
"app.project_picker" = "Ctrl-o"
"windows.move_picker" = "M"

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

Malformed configuration falls back to defaults with a warning. Session visits
are persisted under `$XDG_STATE_HOME/lazytmux/frecency.json` (or
`~/.local/state/lazytmux/frecency.json`) and loaded on startup for ranking.
Shortcut overrides replace defaults; `"none"` disables a binding. One to four
space-separated keys form a chord. Unknown bindings or conflicting keys/prefixes
produce a startup warning and use the default keymap. Help shows the active
bindings. See [shortcut identifiers](docs/v0.3.md#shortcut-configuration).

## Build Details

The helper scripts wrap this Conan/CMake flow:

```bash
uv sync --locked --group dev
export CC=clang-23 CXX=clang++-23
uv run --locked conan profile detect --exist-ok
uv run --locked conan install . \
    -s build_type=Debug \
    -s compiler=clang \
    -s compiler.version=23 \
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
./scripts/package.sh
./scripts/test-package.sh build/packages/*.tar.gz
```

Coverage uses the same Clang 23 toolchain in a separate build directory with
source-based instrumentation enabled:

```bash
# On Ubuntu 24.04 with the LLVM 23 repository enabled
# sudo apt-get install clang-23 libclang-rt-23-dev llvm-23 g++
./scripts/coverage.sh
```

The HTML report lands at `build/coverage/html/index.html`, and LCOV output lands
at `build/coverage/lcov.info`. CI uploads that LCOV file to Codecov with
`codecov/codecov-action@v7.2.0`. Configure the repository secret `CODECOV_TOKEN`
unless tokenless uploads are enabled for the repo in Codecov.

Sanitizers go through Conan options:

```bash
LAZYTMUX_ASAN=1 LAZYTMUX_UBSAN=1 ./scripts/configure.sh Debug
./scripts/build.sh Debug
./scripts/test.sh Debug

LAZYTMUX_TSAN=1 ./scripts/configure.sh
LAZYTMUX_TSAN=1 ./scripts/build.sh
LAZYTMUX_TSAN=1 ./scripts/test.sh
```

ASan and TSan together is a configure error. The helper enforces it.
Configuration regenerates the CMake cache so changed Conan options take effect.
CI runs ASan/UBSan and isolated tmux tests, then tests an installed Release binary
with system tmux, tmux 3.2, and tmux 3.8a. It checks the Linux archive in an
Ubuntu 24.04 container without a compiler or build dependencies.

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
