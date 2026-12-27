#!/bin/sh
set -eu
umask 077
file=${1:?digest path required}
mkdir -p "$(dirname "$file")"
tmp=$(mktemp "$file.XXXXXX")
trap 'rm -f "$tmp"' EXIT
password=$(openssl rand -hex 12)
test "${#password}" -eq 24
digest=$(printf 'kvm:OrangePi-KVM:%s' "$password" | md5sum)
printf 'kvm:OrangePi-KVM:%s\n' "${digest%% *}" > "$tmp"
mv -f "$tmp" "$file"
printf 'KVM user: kvm\nKVM password: %s\n' "$password"
