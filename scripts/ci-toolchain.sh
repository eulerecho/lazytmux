#!/usr/bin/env bash
# Provision the ephemeral Ubuntu 24.04 x86_64 GitHub Actions runner.
set -euo pipefail

: "${RUNNER_TEMP:?This script is for GitHub Actions runners}"
: "${GITHUB_PATH:?This script is for GitHub Actions runners}"
cd "${RUNNER_TEMP}"

curl -fsSL --retry 3 https://apt.llvm.org/llvm-snapshot.gpg.key -o llvm.asc
fingerprint="$(gpg --show-keys --with-colons llvm.asc | awk -F: '$1=="pub" {primary=1} $1=="fpr" && primary {print $10; primary=0}')"
if [[ "${fingerprint}" != 6084F3CF814B57C1CF12EFD515CF4D18AF4F7421 ]]; then
    echo "Unexpected LLVM archive signing key" >&2
    exit 1
fi
sudo install -m 0644 llvm.asc /etc/apt/keyrings/lazytmux-llvm.asc
echo 'deb [signed-by=/etc/apt/keyrings/lazytmux-llvm.asc] https://apt.llvm.org/noble/ llvm-toolchain-noble-23 main' \
    | sudo tee /etc/apt/sources.list.d/lazytmux-llvm.list > /dev/null
sudo apt-get update
sudo apt-get install -y clang-23 libclang-rt-23-dev llvm-23 g++ "$@"

version=4.5.2
archive="cmake-${version}-linux-x86_64.tar.gz"
curl -fsSL --retry 3 -o "${archive}" \
    "https://github.com/Kitware/CMake/releases/download/v${version}/${archive}"
echo "0a00a79ae6bf9f829d9b88a9b1a770db7a5d6fc188cc18cdec698916ec9c257a  ${archive}" | sha256sum -c -
tar -xzf "${archive}"
echo "${RUNNER_TEMP}/cmake-${version}-linux-x86_64/bin" >> "${GITHUB_PATH}"
