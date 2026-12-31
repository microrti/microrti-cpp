#!/bin/sh
# Compares tests/native/released/microrti_core.h, with which the tests compare the C interface of the core, with the
# header of the release before the given version. From the root of the repository:
#   .github/check-released-header.sh <version> [<repository>]
# The tags are those of the repository, `origin` by default: the checkout of a workflow has none.
set -eu
version=$1
repository=${2-origin}
copy=tests/native/released/microrti_core.h

# The version itself is left out: its own tag may exist already, and the copy is only taken after it.
before=$({
  git ls-remote --tags --refs "$repository" | sed -n 's|^.*refs/tags/\(v[0-9]*\.[0-9]*\.[0-9]*\)$|\1|p'
  echo "v$version"
} | sort -u -V | sed -n "/^v$version\$/q; p" | tail -1)
if [ -z "$before" ]; then
  echo "::error::$repository has no tag of a release before $version"
  exit 1
fi
git fetch --quiet --depth 1 "$repository" "refs/tags/$before"
if ! git show FETCH_HEAD:native/include/microrti_core.h | diff "$copy" -; then
  echo "::error file=$copy::it is not native/include/microrti_core.h of $before (docs/RELEASING.md, step 6)"
  exit 1
fi
echo "$copy is the header of $before"
