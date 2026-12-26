#!/bin/bash
# Makes a new project with every package of the list, builds it for Debug and Release, and runs its test.
# It downloads the packages, so the test suites leave this to the releases.
#
#   tools/check_packages.sh <auxid>
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT

set -euo pipefail
auxid=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
list=$(cd "$(dirname "$0")/../packages" && pwd)
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"

"$auxid" new every_package --yes > new.log 2>&1 || { cat new.log; exit 1; }
cd every_package
for file in "$list"/*.toml; do
  if grep -q '^replaced_by' "$file"; then continue; fi # Only for projects that have it already.
  "$auxid" add package "$(basename "$file" .toml)" > ../add.log 2>&1 || { cat ../add.log; exit 1; }
done
"$auxid" build
"$auxid" build --release
"$auxid" test
echo "every package builds"
