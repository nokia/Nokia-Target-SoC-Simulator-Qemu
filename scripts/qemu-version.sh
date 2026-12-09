#!/bin/sh

set -eu

dir="$1"
pkgversion="$2"
version="$3"

if [ -z "$pkgversion" ]; then
    cd "$dir"
    if [ -e .git ]; then
# TSS ++
        pkgversion=$(git describe --match '[0-9]*.[0-9]*.[0-9]*-[0-9]*.[0-9]*.[0-9]*' --dirty) || :
        if [ -z "$pkgversion" ]; then
          # if TSS version pattern not found, fallback to normal QEMU pattern
# TSS --
            pkgversion=$(git describe --match 'v*' --dirty) || :
        fi
    fi
fi

if [ -n "$pkgversion" ]; then
    fullversion="$version ($pkgversion)"
else
    fullversion="$version"
fi

# TSS ++
if [ -e .git ]; then
  gitbranch=$(git rev-parse --abbrev-ref HEAD)
fi
# TSS -- 

cat <<EOF
#define QEMU_PKGVERSION "$pkgversion"
#define QEMU_FULL_VERSION "$fullversion"
#define GIT_BRANCH "$gitbranch"  // TSS
EOF
