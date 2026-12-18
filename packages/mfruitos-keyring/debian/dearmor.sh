#!/bin/sh
# Write the binary form of armored OpenPGP public keys to standard output, the
# same bytes as `gpg --dearmor`. Each file must hold one public key block.
# Used by debian/rules and by build/archive/publish.sh.
set -eu

if [ $# -eq 0 ]; then
	echo "usage: dearmor.sh <file.asc>..." >&2
	exit 2
fi

for file in "$@"; do
	blocks=$(grep -c '^-----BEGIN PGP PUBLIC KEY BLOCK-----$' "$file" || true)
	if [ "$blocks" != 1 ]; then
		echo "dearmor.sh: $file must hold exactly one public key block" >&2
		exit 1
	fi
	# Skip the armor headers, which end at the first empty line, and the
	# checksum line, which starts with "=".
	awk '
		/^-----BEGIN PGP PUBLIC KEY BLOCK-----$/ { inside = 1; headers = 1; next }
		/^-----END PGP PUBLIC KEY BLOCK-----$/ { inside = 0; next }
		inside && headers { if ($0 == "") headers = 0; next }
		inside && !/^=/ { print }
	' "$file" | base64 -d
done
