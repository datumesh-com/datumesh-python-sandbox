#!/bin/bash
# Downloads every input listed in SOURCES into DL and checks it against PINS.sha256. A file already in DL with the
# right sha256 is kept. Usage: tools/fetch.sh DL
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd); DL=$1; mkdir -p "$DL"
grep -v '^#' "$HERE/SOURCES" | while read -r f url; do
  [ -n "$f" ] || continue
  want=$(awk -v f="$f" '$2==f{print $1}' "$HERE/PINS.sha256")
  [ -n "$want" ] || { echo "no pin for $f" >&2; exit 1; }
  if [ -f "$DL/$f" ] && [ "$(sha256sum "$DL/$f" | cut -d' ' -f1)" = "$want" ]; then continue; fi
  curl -fsSL --retry 5 -o "$DL/$f.part" "$url"
  got=$(sha256sum "$DL/$f.part" | cut -d' ' -f1)
  [ "$got" = "$want" ] || { echo "$f: sha256 $got, pinned $want ($url)" >&2; rm -f "$DL/$f.part"; exit 1; }
  mv "$DL/$f.part" "$DL/$f"
done
(cd "$DL" && sha256sum -c --quiet "$HERE/PINS.sha256") && echo "all $(wc -l < "$HERE/PINS.sha256") inputs present and checked"
