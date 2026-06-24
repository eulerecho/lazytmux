#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_dir="$(cd "${script_dir}/.." && pwd)"
cd "${repo_dir}"
source "${script_dir}/presets.sh"

build_type="${1:-Debug}"
target="${2:-}"
build_args=(--build --preset "$(lazytmux_preset_name "${build_type}")")
if [[ -n "${target}" ]]; then
    build_args+=(--target "${target}")
fi
cmake "${build_args[@]}"
