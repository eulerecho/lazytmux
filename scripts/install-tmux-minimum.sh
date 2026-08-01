#!/usr/bin/env bash
set -euo pipefail

prefix="${1:?usage: install-tmux-minimum.sh PREFIX}"
staging="$(mktemp -d /tmp/lazytmux-tmux-build.XXXXXX)"
trap 'rm -rf "${staging}"' EXIT
curl -fsSL --retry 3 -o "${staging}/tmux.tar.gz" https://github.com/tmux/tmux/releases/download/3.2/tmux-3.2.tar.gz
echo '664d345338c11cbe429d7ff939b92a5191e231a7c1ef42f381cebacb1e08a399  tmux.tar.gz' > "${staging}/SHA256SUMS"
(
    cd "${staging}"
    sha256sum -c SHA256SUMS
    tar -xzf tmux.tar.gz
    cd tmux-3.2
    ./configure --prefix="${prefix}"
    make -j"${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
    make install
)
"${prefix}/bin/tmux" -V
