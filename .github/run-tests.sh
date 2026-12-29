#!/bin/sh
# Runs ctest, and fails too when a test is skipped that nobody said may be: ctest counts it as a success. From the
# root of the repository, with CMake 3.21 or later:
#   [MAY_SKIP="<name> <pattern>..."] .github/run-tests.sh <build directory> [options of ctest...]
# MAY_SKIP is the written list of those, as patterns of the shell. The jobs of the CI have none: they have a server
# (MICRORTI_BIN), for the tests of the network, and a Clang, to read the headers with.
set -eu
build=$1
shift
results=$build/Testing/results.xml
rm -f "$results"
ctest --test-dir "$build" --output-on-failure --no-tests=error --output-junit Testing/results.xml "$@"

# One line for each test, with its name and whether it ran.
sed -n -e 's/^.*<testcase name="\([^"]*\)".* status="notrun".*$/\1/p' \
  -e 's/^.*<testcase name="\([^"]*\)".* status="disabled".*$/\1/p' "$results" > "$results.skipped"
if ! grep -q ' status="run"' "$results"; then
  echo "$results tells of no test that ran"
  exit 1
fi
refused=0
# The patterns are for the names of the tests, not for files.
set -f
while read -r name; do
  admitted=
  for pattern in ${MAY_SKIP-}; do
    # shellcheck disable=SC2254 # a pattern on purpose
    case "$name" in $pattern) admitted=yes ;; esac
  done
  if [ -n "$admitted" ]; then
    echo "skipped, as it may be: $name"
  else
    echo "skipped, and it may not be: $name"
    refused=1
  fi
done < "$results.skipped"
exit $refused
