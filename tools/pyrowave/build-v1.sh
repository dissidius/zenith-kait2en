#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(realpath -m "${1:-$root/build-pyrowave-v1}")"
pin=a32b05e03d70826b19d4d11ff74fe166ed74371b
granite=53090429539bf3404250d18fe58db971f0907c04
mkdir -p "$work"
src="$work/pyrowave"
stage="$work/stage"
if [[ -e "$src" || -e "$stage" || -e "$work/build" ]]; then
  echo "Use a fresh build directory: $work" >&2
  exit 1
fi
git init "$src"
git -C "$src" remote add origin https://github.com/Themaister/pyrowave.git
git -C "$src" fetch --depth 1 origin "$pin"
git -C "$src" checkout --detach FETCH_HEAD
test "$(git -C "$src" rev-parse HEAD)" = "$pin"
git init "$src/Granite"
git -C "$src/Granite" remote add origin https://github.com/Themaister/Granite.git
git -C "$src/Granite" fetch --depth 1 origin "$granite"
git -C "$src/Granite" checkout --detach FETCH_HEAD
test "$(git -C "$src/Granite" rev-parse HEAD)" = "$granite"
git -C "$src/Granite" submodule update --init --depth 1 third_party/volk third_party/khronos/vulkan-headers
cmake -S "$src" -B "$work/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$stage" \
  -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_INCLUDEDIR=include \
  -DCMAKE_INSTALL_BINDIR=bin -DCMAKE_INSTALL_DATAROOTDIR=share \
  -DPYROWAVE_DEVEL=OFF -DPYROWAVE_UTILS=OFF
cmake --build "$work/build" --parallel "$(nproc)"
cmake --install "$work/build"
c++ -std=c++20 -O3 -Wall -Wextra "$root/tools/pyrowave/benchmark.cpp" \
  -I"$stage/include" -L"$stage/lib" -Wl,-rpath,'$ORIGIN/../lib' \
  -lpyrowave-shared -o "$stage/bin/zenith-pyrowave-bench"
cp "$work/build/pyrowave-c-test" "$stage/bin/"
cp "$work/build/pyrowave-c-interop-test" "$stage/bin/"
mkdir -p "$stage/licenses"
cp "$src/LICENSE" "$stage/licenses/PyroWave-LICENSE"
# Carry notices for vendored dependencies with their relative paths.
(cd "$src/Granite"; find . -type f \( -iname 'LICENSE*' -o -iname 'COPYING*' -o -iname 'NOTICE*' \) -exec cp --parents {} "$stage/licenses/" \;)
cp "$root/docs/kait2en-pyrowave.md" "$stage/README.md"
printf 'pyrowave=%s\ngranite=%s\nzenith=%s\n' "$pin" "$granite" "$(git -C "$root" rev-parse HEAD)" > "$stage/VERSIONS"
git -C "$src/Granite" submodule status >> "$stage/VERSIONS"
cat > "$stage/run" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
case "${1:-}" in
  pyrowave-device-validation|pyrowave-c-test|pyrowave-c-interop-test|zenith-pyrowave-bench) ;;
  *) echo "Specify a bundled tool: pyrowave-device-validation, pyrowave-c-test, pyrowave-c-interop-test, zenith-pyrowave-bench" >&2; exit 2 ;;
esac
tool="$1"; shift
export LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$root/bin/$tool" "$@"
EOF
chmod +x "$stage/run"
"$stage/run" zenith-pyrowave-bench --help
"$stage/run" pyrowave-device-validation --help
tar -C "$stage" -czf "$work/zenith-pyrowave-v1-fedora45-x86_64.tar.gz" .
sha256sum "$work/zenith-pyrowave-v1-fedora45-x86_64.tar.gz" > "$work/zenith-pyrowave-v1-fedora45-x86_64.tar.gz.sha256"
