#!/bin/sh
# Installs auxid into ~/.auxid, or into $AUXID_HOME. Run it again to update. To remove auxid, delete that folder.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT

set -eu

stop() {
  echo "auxid: $1" >&2
  exit 1
}

# In a function, so that nothing runs if only a part of this file arrives.
main() {
  home=${AUXID_HOME:-$HOME/.auxid}
  from=${AUXID_FROM:-https://github.com/auxid-org/auxid-cli/releases/latest/download}

  case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) target=arm64-darwin ;;
    Linux-x86_64) target=x64-linux ;;
    *) stop "there is no ready-built version for $(uname -s) on $(uname -m) yet. The README says how to build it" ;;
  esac
  if [ -e "$home" ] && [ ! -x "$home/bin/auxid" ]; then
    stop "$home exists, and is not auxid"
  fi

  mkdir -p "$(dirname "$home")"
  new=$(mktemp -d "$home.new.XXXXXX")
  trap 'rm -rf "$new"' EXIT
  name=auxid-$target
  echo "downloading $name"
  curl -fsSL "$from/$name.tar.gz" -o "$new/$name.tar.gz" || stop "could not download $from/$name.tar.gz"
  curl -fsSL "$from/SHA256SUMS" -o "$new/sums" || stop "could not download $from/SHA256SUMS"
  grep " $name.tar.gz\$" "$new/sums" > "$new/sum" || stop "SHA256SUMS does not have $name.tar.gz"
  if command -v sha256sum > /dev/null; then check="sha256sum"; else check="shasum -a 256"; fi
  (cd "$new" && $check -c sum > /dev/null 2>&1) || stop "the download is damaged. Nothing was changed"
  tar -xzf "$new/$name.tar.gz" -C "$new"
  "$new/$name/bin/auxid" --version || stop "it does not run on this computer. Nothing was changed"

  if [ -e "$home" ]; then
    mv "$home" "$new/old"
  fi
  mv "$new/$name" "$home"
  echo "installed in $home"
  case ":$PATH:" in
    *":$home/bin:"*) ;;
    *) echo "Add it to your PATH: export PATH=\"$home/bin:\$PATH\"" ;;
  esac
  echo "Then run 'auxid doctor' to see what is missing on this computer"
}

main
