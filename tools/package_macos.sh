#!/bin/bash
# Builds, tests and packages auxid on a Mac with an ARM64 processor. CI does the same for Linux and Windows.
#
#   tools/package_macos.sh            makes out/auxid-arm64-darwin.tar.gz
#   tools/package_macos.sh v1.2.3     also adds it to the draft that CI made for this tag, and publishes the release
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT

set -euo pipefail
cd "$(dirname "$0")/.."

tag=${1:-}
jobs=${JOBS:-6}
repo=auxid-org/auxid-cli
name=auxid-arm64-darwin
build=out/build/$name

if [ -n "$tag" ]; then
  grep -q "VERSION ${tag#v})" CMakeLists.txt || { echo "CMakeLists.txt has another version than $tag"; exit 1; }
  if [ "$(git rev-parse HEAD)" != "$(git rev-parse "$tag^{commit}")" ] || [ -n "$(git status --porcelain)" ]; then
    echo "check out $tag first, without changes"
    exit 1
  fi
  [ "$(gh release view "$tag" -R $repo --json isDraft --jq .isDraft)" = true ] || { echo "there is no draft for $tag"; exit 1; }
fi

# Without a target version, the programs only run on the macOS that built them.
cmake --preset $name -Dauxid_cli_PORTABLE=ON -DCMAKE_OSX_DEPLOYMENT_TARGET="${MACOS:-14.0}"
cmake --build --preset $name --config Release -j "$jobs"
# SKIP leaves out suites, such as "sanitize" where macOS does not allow debugging. CI runs all of them on Linux.
ctest --preset $name --output-on-failure -j4 ${SKIP:+-E "$SKIP"}

package=out/package
rm -rf "${package:?}/$name"
mkdir -p $package
cmake --install $build --config Release --component auxid --strip --prefix $package/$name
if otool -L $package/$name/bin/* | grep -E '/opt/homebrew|/usr/local'; then
  echo "this would only run where Homebrew has the same LLVM"
  exit 1
fi
python3 tests/cli/install.py $build/bin/Release/auxid-validator $package/$name
tools/check_packages.sh $package/$name/bin/auxid
tar -czf out/$name.tar.gz -C $package $name
ls -lh out/$name.tar.gz

if [ -n "$tag" ]; then
  all=$(mktemp -d)
  gh release download "$tag" -R $repo -p 'auxid-*' -D "$all"
  cp out/$name.tar.gz "$all"
  (cd "$all" && shasum -a 256 auxid-*.tar.gz auxid-*.zip > SHA256SUMS && cat SHA256SUMS)
  [ "$(wc -l < "$all/SHA256SUMS")" -eq 3 ] || { echo "a package is missing"; exit 1; }
  gh release upload "$tag" -R $repo --clobber "$all/$name.tar.gz" "$all/SHA256SUMS"
  gh release edit "$tag" -R $repo --draft=false
fi
