#!/usr/bin/env bash
# Build the pinned fio release locally. System packages are installed only on request.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build=${BUILD_DIR:-"$root/build"}
if [[ ${1:-} == --system ]]; then
  if [[ "$(uname)" != Linux ]] || ! command -v apt-get >/dev/null; then
    echo "--system requires Debian or Ubuntu" >&2; exit 2
  fi
  sudo apt-get update
  sudo apt-get install -y --no-install-recommends build-essential cmake ninja-build \
      python3 python3-venv curl ca-certificates util-linux zlib1g-dev liblz4-dev \
      libzstd-dev libsnappy-dev libaio-dev
  shift
fi
if [[ $# -gt 0 ]]; then echo "Usage: bash scripts/install.sh [--system]" >&2; exit 2; fi
for tool in cc c++ python3 cmake ninja make tar; do
  command -v "$tool" >/dev/null || { echo "Missing $tool. See docs/setup.md." >&2; exit 1; }
done
python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3,10) else "Python 3.10+ required")'
mkdir -p "$build"
scratch=$(mktemp -d "$build/.fio.XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT
if [[ -n "${FIO_ARCHIVE:-}" ]]; then
  cp "$FIO_ARCHIVE" "$scratch/fio.tar.gz"
else
  curl -fLSs --retry 3 -o "$scratch/fio.tar.gz" \
    https://codeload.github.com/axboe/fio/tar.gz/refs/tags/fio-3.38
fi
python3 - "$scratch/fio.tar.gz" <<'PY'
import hashlib, pathlib, sys
expected = '73b3ca18a66fb88a90dae73b9994fdd18d35161d914ffe2089380760af5533cf'
if hashlib.sha256(pathlib.Path(sys.argv[1]).read_bytes()).hexdigest() != expected:
    sys.exit("Unexpected fio archive checksum. Check the source before building.")
PY
tar -xzf "$scratch/fio.tar.gz" -C "$scratch"
(
  cd "$scratch/fio-fio-3.38"
  ./configure --disable-native
  make -j"${JOBS:-4}" fio
  test "$(./fio --version)" = "fio-3.38"
  if [[ $(uname) == Linux ]]; then ./fio --enghelp=io_uring >/dev/null; fi
)
mkdir -p "$build/fio"
install -m 755 "$scratch/fio-fio-3.38/fio" "$build/fio/fio"
echo "Installed fio-3.38 under $build/fio"
if ! command -v uv >/dev/null; then echo "Install uv on your plotting host (see docs/setup.md)."; fi
