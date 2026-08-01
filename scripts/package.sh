#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_dir="$(cd "${script_dir}/.." && pwd)"
build_dir="${repo_dir}/build/enable_tsan_false-enable_coverage_false/Release"
output_dir="${1:-${repo_dir}/build/packages}"
mkdir -p "${output_dir}"
output_dir="$(cd "${output_dir}" && pwd)"
staging="$(mktemp -d /tmp/lazytmux-package.XXXXXX)"
trap 'rm -rf "${staging}"' EXIT

version="$("${build_dir}/lazytmux" --version | awk '{print $2}')"
name="lazytmux-${version}-linux-$(uname -m)"
root="${staging}/${name}"
cmake --install "${build_dir}" --prefix "${root}"
mkdir -p "${root}/lib" "${root}/share/doc/lazytmux/licenses"
while read -r library; do
    case "${library}" in
        */libstdc++.so.*|*/libgcc_s.so.*)
            cp -L "${library}" "${root}/lib/"
            ;;
    esac
done < <(ldd "${root}/bin/lazytmux" | awk '/=> \/.* / {print $3}')
for package in libstdc++6 libgcc-s1; do
    copyright="/usr/share/doc/${package}/copyright"
    if [[ ! -r "${copyright}" ]]; then
        echo "Missing runtime copyright file: ${copyright}" >&2
        exit 1
    fi
    cp -L "${copyright}" "${root}/share/doc/lazytmux/licenses/${package}.txt"
done
if ldd "${root}/bin/lazytmux" | grep -Eq 'not found|\.conan'; then
    echo "Archive has an unresolved or build-directory dependency" >&2
    exit 1
fi
tar -C "${staging}" -czf "${output_dir}/${name}.tar.gz" "${name}"
(
    cd "${output_dir}"
    sha256sum "${name}.tar.gz" > "${name}.tar.gz.sha256"
)
echo "${output_dir}/${name}.tar.gz"
