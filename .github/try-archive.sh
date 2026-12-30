#!/bin/sh
# Tries an archive of a release where there is no Rust: with a C++ compiler and CMake 3.21 or later. From the root
# of the repository:
#   .github/try-archive.sh <archive> [options of CMake...]
# 1. builds and runs a federate with the unpacked package (tests/package/federate);
# 2. compiles the C++ sources again on the core of the archive alone, and runs their tests.
set -eu
archive=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
if command -v cargo > /dev/null; then
  echo "cargo is here ($(command -v cargo)): this must be tried without Rust"
  exit 1
fi
work=${TRY_DIRECTORY:-try}
rm -rf "$work"
mkdir -p "$work/unpacked"
# In a directory whose name has a space.
mkdir "$work/some where"
(cd "$work/unpacked" && cmake -E tar xf "$archive")
mv "$work/unpacked"/* "$work/some where/package"
package=$(cd "$work/some where/package" && pwd)
case "$archive" in
  *windows*) configurations="Release Debug RelWithDebInfo"; core=$(cygpath -m "$package")/core/microrti_core.dll
    package=$(cygpath -m "$package") ;;
  *) configurations=Release; core=$package/core/libmicrorti_core.a ;;
esac
test -s "$package/share/doc/microrti-cpp/THIRD-PARTY-LICENSES.txt"
test -s "$package/share/doc/microrti-cpp/LICENSE"

echo "== a federate with the package"
cmake -S tests/package/federate -B "$work/federate" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$package" "$@"
for configuration in $configurations; do
  cmake --build "$work/federate" --config "$configuration" --parallel "${JOBS:-4}"
  ctest --test-dir "$work/federate" -C "$configuration" --output-on-failure
done

echo "== the C++ sources on the core alone"
cmake -S . -B "$work/again" -DCMAKE_BUILD_TYPE=Release "-DMICRORTI_CORE_LIBRARY=$core" "$@"
cmake --build "$work/again" --config Release --parallel "${JOBS:-4}"
# Without a server nor, in most containers, a Clang: the exports were checked where the archive was built.
MAY_SKIP="test_core_network test_core_exit_* test_core_unload_*_network_* exports_every-declaration" \
  .github/run-tests.sh "$work/again" -C Release --parallel "${JOBS:-4}"
echo "the archive works"
