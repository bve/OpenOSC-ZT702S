#!/bin/sh
# OpenOSC's "What's new" of every release since the port's last one (zt702s-notes.awk filtering each), oldest first.
# Usage: sh .github/zt702s-notes.sh <tag> <previous port tag, or empty>
TAG=$1
FROM=$(printf '%s' "$2" | sed -nE 's/^(v[0-9]+[.][0-9]+[.][0-9]+)-702s.*/\1/p')
TAGS=$TAG
if [ -n "$FROM" ]; then
  TAGS=$(gh release list -R bve/OpenOSC --exclude-drafts --limit 60 --json tagName --jq '.[].tagName' \
    | grep -E '^v[0-9]+[.][0-9]+[.][0-9]+$' | { cat; echo "$FROM"; echo "$TAG"; } | sort -uV \
    | sed -n "/^$FROM\$/,/^$TAG\$/p" | grep -vx "$FROM")
fi
for T in $TAGS; do
  NOTES=$(gh release view "$T" -R bve/OpenOSC --json body --jq .body | awk -f .github/zt702s-notes.awk)
  [ -n "$NOTES" ] || continue # Nothing for this device in it.
  [ "$TAGS" = "$TAG" ] || printf '### [OpenOSC %s](https://github.com/bve/OpenOSC/releases/tag/%s)\n\n' "${T#v}" "$T"
  printf '%s\n\n' "$NOTES"
done
