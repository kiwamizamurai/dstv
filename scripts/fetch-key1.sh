#!/bin/sh
# Fetch the DS card (NTR) KEY1 table that dstv needs at build time.
#
# This repository does not contain the table. This script downloads it from a
# public third-party repository, at one pinned commit, and refuses to use the
# file unless its SHA-256 matches. It writes src/key1.h, which is git-ignored.
#
# By running it you fetch that file yourself, from its original source. Check
# that this is permitted where you live and under that project's license.
set -eu

REPO="DS-Homebrew/GodMode9i"
COMMIT="e153f57e102e6f5192c653ded3f81887e80ce798"
FILE="arm9/source/key1.h"
SHA256="e920ac03b39551a6358f9ec0805ec91298bca0bce0ed2b259df4c46048738998"

here=$(cd "$(dirname "$0")" && pwd)
out="$here/../src/key1.h"
url="https://raw.githubusercontent.com/$REPO/$COMMIT/$FILE"

if [ -f "$out" ] && [ "${1:-}" != "--force" ]; then
  echo "src/key1.h already exists (use --force to fetch again)."
  exit 0
fi

tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT

echo "Fetching $REPO @ ${COMMIT%${COMMIT#???????}} : $FILE"
curl -fsSL "$url" -o "$tmp"

if command -v sha256sum >/dev/null 2>&1; then
  got=$(sha256sum "$tmp" | cut -d' ' -f1)
else
  got=$(shasum -a 256 "$tmp" | cut -d' ' -f1)
fi

if [ "$got" != "$SHA256" ]; then
  echo "SHA-256 mismatch: expected $SHA256, got $got. Not installing." >&2
  exit 1
fi

cp "$tmp" "$out"
echo "Wrote src/key1.h (SHA-256 verified)."
