#!/usr/bin/env bash
set -euo pipefail

version="${1:?usage: install-tmux.sh VERSION PREFIX}"
prefix="${2:?usage: install-tmux.sh VERSION PREFIX}"
case "${version}" in
    3.2) checksum=664d345338c11cbe429d7ff939b92a5191e231a7c1ef42f381cebacb1e08a399 ;;
    3.8a) checksum=fabf29af2d69e2760f3d07aed912f281907290a25ec4459e31e4b8cff154d0c9 ;;
    *) echo "No pinned checksum for tmux ${version}" >&2; exit 2 ;;
esac
staging="$(mktemp -d /tmp/lazytmux-tmux-build.XXXXXX)"
trap 'rm -rf "${staging}"' EXIT
curl -fsSL --retry 3 -o "${staging}/tmux.tar.gz" \
    "https://github.com/tmux/tmux/releases/download/${version}/tmux-${version}.tar.gz"
(
    cd "${staging}"
    echo "${checksum}  tmux.tar.gz" | sha256sum -c -
    tar -xzf tmux.tar.gz
    cd "tmux-${version}"
    ./configure --prefix="${prefix}"
    make -j"${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
    make install
)
"${prefix}/bin/tmux" -V
