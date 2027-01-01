#!/bin/sh
# Fail if code outside hardware/ names a gpiochip number or an SPI device node.
# Such values belong in hardware/profiles/ (see docs/AGENTS.md). docs/ is not
# code and is skipped. Neither is packages/<name>/upstream/ ours: it is a
# vendor's source, unchanged.
set -eu

cd "$(git rev-parse --show-toplevel)"

# The bracket keeps this file from matching its own pattern.
pattern='gpiochip[0-9]|/dev/spi[d]ev'

if git grep -nIiE "$pattern" -- . ':(exclude)hardware/' ':(exclude)docs/' \
	':(exclude,glob)packages/*/upstream/**'; then
	echo "hardware-guard: move the values above into hardware/profiles/" >&2
	exit 1
fi
echo "hardware-guard: ok"
