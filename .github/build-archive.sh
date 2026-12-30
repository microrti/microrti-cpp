#!/bin/sh
# Builds the archive of one platform: the core with cargo, the three libraries, their tests, the installed package,
# and the core alone. From the root of the repository:
#   .github/build-archive.sh <platform> <licences of the third parties> [options of CMake...]
# leaves dist/microrti-cpp-<version>-<platform>.tar.gz (.zip on Windows). It runs in the containers of the Linux
# platforms and on the machines of the others, with sh, CMake and cargo.
set -eu
platform=$1
licences=$2
shift 2
version=$(sed -n 's/^project(microrti-cpp VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
name=microrti-cpp-$version-$platform
build=build-$platform
case "$platform" in
  # The C++ run-time library of a Debug federate is another one on Windows: it needs Debug libraries.
  windows-*) configurations="Release Debug" ;;
  *) configurations=Release ;;
esac

rm -rf "$build" "dist/$name"
# The same directories on every platform: some distributions have lib64.
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DMICRORTI_WERROR=ON -DBUILD_SHARED_LIBS=ON \
  -DCMAKE_INSTALL_LIBDIR=lib -DMICRORTI_REQUIRE_CLANG=ON "$@"
for configuration in $configurations; do
  cmake --build "$build" --config "$configuration" --parallel "${JOBS:-4}"
  # Without a server: the CI runs the tests of the network, on every one of these systems but musl.
  MAY_SKIP="test_core_network test_core_exit_* test_core_unload_*_network_*" \
    .github/run-tests.sh "$build" -C "$configuration" --parallel "${JOBS:-4}"
  cmake --install "$build" --config "$configuration" --prefix "dist/$name" --strip
done
cp "$licences" "dist/$name/share/doc/microrti-cpp/THIRD-PARTY-LICENSES.txt"
cp README.md CHANGELOG.md "dist/$name/share/doc/microrti-cpp/"

cmake --install "$build" --config Release --prefix "dist/$name" --component core
case "$platform" in
  windows-*) (cd dist && cmake -E tar cf "$name.zip" --format=zip "$name") ;;
  *) (cd dist && cmake -E tar czf "$name.tar.gz" "$name") ;;
esac
ls -l dist
