#!/usr/bin/env bash
# ./release.sh <version> "<what is new>"   build, sign, publish
# ./release.sh --dry-run <version>         build and sign only
set -euo pipefail
cd "$(dirname "$0")"

repo=endorfin/racing-club-dyno
key=${DYNO_KEY:-$HOME/.config/racing-club-dyno/signing-key.pem}

fail() {
  echo "$*" >&2
  exit 1
}

publish=true
if [ "${1:-}" = --dry-run ]; then
  publish=false
  shift
fi
version=${1:-}
notes=${2:-}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "usage: ./release.sh [--dry-run] <version> \"<what is new>\""
[ -r "$key" ] || fail "signing key missing: $key"
cmp -s <(openssl pkey -in "$key" -pubout) firmware/signing-key.pub.pem ||
  fail "firmware/signing-key.pub.pem does not belong to $key: no board would accept this update"
if $publish; then
  [ -n "$notes" ] || fail "say what is new: ./release.sh $version \"...\""
  [ -z "$(git status --porcelain -- . ':!version.txt' ':!*.md' ':!release.sh')" ] || fail "commit the firmware first"
  git fetch -q origin main
  [ "$(git rev-parse HEAD)" = "$(git rev-parse FETCH_HEAD)" ] || fail "push the commits first, GitHub tags what it has"
fi

latest=$(gh release list --repo $repo --exclude-drafts --exclude-pre-releases --limit 1 --json tagName --jq '.[0].tagName // ""')
newest=$(printf '%s\n' "${latest#v}" "$version" | sort -V | tail -1)
[ "$version" != "${latest#v}" ] && [ "$newest" = "$version" ] || fail "$version is not newer than $latest"

echo "$version" >version.txt
./build.sh

checksum=$(shasum -a 256 dist/dyno.bin | cut -d' ' -f1)
message="racing-club-dyno $version $checksum"
printf '%s' "$message" | openssl dgst -sha256 -sign "$key" -out dist/dyno.sig
printf '%s' "$message" | openssl dgst -sha256 -verify firmware/signing-key.pub.pem -signature dist/dyno.sig >/dev/null ||
  fail "the signature does not verify"

if ! $publish; then
  echo "dist/"
  exit
fi

gh release create "v$version" --repo $repo --title "$version" --notes "$notes" --latest dist/*
echo "commit version.txt ($version)"
