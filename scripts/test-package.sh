#!/usr/bin/env bash
set -euo pipefail

archive="$(realpath "${1:?usage: test-package.sh ARCHIVE [--isolated]}")"
staging="$(mktemp -d /tmp/lazytmux-package-test.XXXXXX)"
trap 'rm -rf "${staging}"' EXIT
(
    cd "$(dirname "${archive}")"
    sha256sum -c "$(basename "${archive}").sha256"
)
tar -xzf "${archive}" -C "${staging}"
root="$(find "${staging}" -mindepth 1 -maxdepth 1 -type d -print -quit)"
for dependency in ftxui nlohmann_json tomlplusplus utf8proc; do
    test -d "${root}/share/doc/lazytmux/licenses/${dependency}"
done
test -s "${root}/share/doc/lazytmux/licenses/tomlplusplus/LICENSE"
test -s "${root}/share/doc/lazytmux/docs/v0.4.md"
mkdir "${staging}/home"
env -i PATH=/usr/bin:/bin HOME="${staging}/home" "${root}/bin/lazytmux" --version
env -i PATH=/usr/bin:/bin HOME="${staging}/home" "${root}/bin/lazytmux" --help > /dev/null
env -i PATH=/usr/bin:/bin HOME="${staging}/home" "${root}/bin/lazytmux" list-templates
if [[ "${2:-}" == "--isolated" ]]; then
    isolation=(bwrap --unshare-all --die-with-parent --clearenv --ro-bind "${root}" /app --proc /proc --dev /dev --tmpfs /tmp)
    while read -r library; do
        case "$(basename "${library}")" in
            libc.so.*|libm.so.*|ld-linux*.so.*)
                isolation+=(--ro-bind "${library}" "${library}")
                ;;
        esac
    done < <(ldd "${root}/bin/lazytmux" | awk '/=> \/.* / {print $3} /^[[:space:]]*\/.*ld-linux/ {print $1}')
    "${isolation[@]}" /app/bin/lazytmux --version
    "${isolation[@]}" /app/bin/lazytmux --help > /dev/null
fi
echo "Archive runs from a relocated directory with a clean environment."
