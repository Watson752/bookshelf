#!/usr/bin/env bash
# Installs the libraries, and builds the program unless it was saved by an earlier run.
. "$GITHUB_ACTION_PATH/action/common.sh"

as_root=()
[ "$(id -u)" -eq 0 ] || as_root=(sudo)
packages=(g++ cmake make pkg-config libwebp-dev libyaml-cpp-dev libcurl4-openssl-dev)
install() { "${as_root[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends "${packages[@]}" >"$work/apt.log" 2>&1; }
# The list of packages on the runner may be too old, so refresh it if needed.
install || { "${as_root[@]}" apt-get update -qq && install; } || { cat "$work/apt.log"; fail "Can't install the libraries."; }

if [ -x "$program" ]; then
    echo "Using the program built earlier."
    exit 0
fi
cmake -S "$source_folder" -B "$work/cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build "$work/cmake" --target bookshelf --parallel "$(nproc)"
mkdir -p "$(dirname "$program")"
cp "$work/cmake/bookshelf" "$program"
