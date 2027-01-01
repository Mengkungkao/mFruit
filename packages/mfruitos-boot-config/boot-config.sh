#!/bin/sh
# Add the mFruit OS settings to the Raspberry Pi boot files, and take them out
# again, without changing any line the user wrote. postinst runs "apply" and
# prerm runs "revert".
#
#   boot-config [--boot DIR] [--state DIR] [--data DIR] apply|revert
#   boot-config --owner PACKAGE --include FILE [...] apply|revert
#
# The second form is for another package that brings firmware settings of its
# own, as /usr/share/PACKAGE/FILE: a block and an include file of its own, by
# the same rules. cmdline.txt is then left alone.
#
# apply
#   copies mfruitos-config.txt to the boot partition;
#   puts a marked block at the top of config.txt that includes it, so every
#   line the user wrote comes after it and wins over the mFruit OS settings;
#   adds the splash options cmdline.txt lacks to the end of its line.
# revert
#   takes out what apply added, as long as it is still as apply wrote it.
#
# The state folder records what apply added. An upgrade never brings back
# anything the user took out, and never changes anything the user edited.
# The options exist for the tests; the defaults are the real paths.
set -eu
export LC_ALL=C

boot=/boot/firmware
state=
data=
action=
owner=mfruitos-boot-config
INCLUDE=mfruitos-config.txt
# The options raspi-config's "Splash Screen" setting adds and removes.
SPLASH='quiet splash plymouth.ignore-serial-consoles'
# Raspberry Pi 5 does not boot with a config.txt over 16 KiB.
MAX_CONFIG=16384
CR=$(printf '\r')

usage() {
	echo "usage: boot-config [--boot DIR] [--state DIR] [--data DIR]" \
		"[--owner PACKAGE --include FILE] apply|revert" >&2
	exit 2
}

while [ $# -gt 0 ]; do
	case $1 in
		--boot | --state | --data | --owner | --include)
			[ $# -ge 2 ] || usage
			case $1 in
				--boot) boot=$2 ;;
				--state) state=$2 ;;
				--data) data=$2 ;;
				--owner) owner=$2 ;;
				--include) INCLUDE=$2 ;;
			esac
			shift 2
			;;
		apply | revert)
			action=$1
			shift
			;;
		*) usage ;;
	esac
done
[ -n "$action" ] || usage
# They go into files, folder names and patterns.
case $owner$INCLUDE in
	*[!a-z0-9.-]*) usage ;;
esac
# The splash options are this package's alone, and no other package may take
# its block or its include file.
case $owner/$INCLUDE in
	mfruitos-boot-config/mfruitos-config.txt) splash=1 ;;
	mfruitos-boot-config/* | */mfruitos-config.txt) usage ;;
	*) splash=0 ;;
esac
state=${state:-/var/lib/$owner}
data=${data:-/usr/share/$owner}
BEGIN="# >>> $owner >>>"
END="# <<< $owner <<<"

config=$boot/config.txt
cmdline=$boot/cmdline.txt
changed=0
tmp=
work=$(mktemp -d)
trap 'rm -rf "$work"; if [ -n "$tmp" ]; then rm -f "$tmp"; fi' EXIT
trap 'exit 1' HUP INT TERM

note() { echo "$owner: $*"; }
warn() { echo "$owner: warning: $*" >&2; }
sum_of() { sha256sum < "$1" | cut -d ' ' -f 1; }
recorded() { cat "$state/$1" 2> /dev/null || :; }
record() { mkdir -p "$state" && echo "$2" > "$state/$1"; }

# The block at the top of config.txt. Its comments must not look like
# "name=value": raspi-config rewrites "#name=..." lines when it sets "name".
block() {
	cat <<- EOF
		$BEGIN
		# mFruit OS settings are in $INCLUDE. Do not edit this block:
		# the $owner package manages it. Put your own settings
		# below it; a setting below overrides the same one in $INCLUDE.
		[all]
		include $INCLUDE
		[all]
		$END
	EOF
}

# Put the contents of file $1 into file $2 on the boot partition: write a
# temporary file next to $2, flush it, rename it over $2 and flush again.
# Some users switch off at the power without shutting down.
put() {
	tmp=$(mktemp "$boot/.mfruitos-boot-config.XXXXXX")
	cat "$1" > "$tmp"
	if [ -e "$2" ]; then
		chmod --reference="$2" "$tmp" 2> /dev/null || :
	else
		chmod 0644 "$tmp" 2> /dev/null || :
	fi
	sync
	mv -f "$tmp" "$2"
	tmp=
	sync
	changed=1
}

# Find the block in config.txt: set $first and $last to the line numbers of
# its markers. Returns 1 if there is no block, 2 if the markers are damaged.
find_block() {
	begins=$(grep -c -E "^$BEGIN$CR?\$" "$config" || :)
	ends=$(grep -c -E "^$END$CR?\$" "$config" || :)
	if [ "$begins" -eq 0 ] && [ "$ends" -eq 0 ]; then
		return 1
	fi
	if [ "$begins" -ne 1 ] || [ "$ends" -ne 1 ]; then
		return 2
	fi
	first=$(grep -n -E "^$BEGIN$CR?\$" "$config" | cut -d : -f 1)
	last=$(grep -n -E "^$END$CR?\$" "$config" | cut -d : -f 1)
	[ "$first" -lt "$last" ] || return 2
}

# Write config.txt with lines $first..$last replaced by the contents of file
# $1. first=1 last=0 puts $1 at the top. Every other byte stays as it was.
replace_lines() {
	{
		if [ "$first" -gt 1 ]; then
			head -n "$((first - 1))" "$config"
		fi
		cat "$1"
		tail -n "+$((last + 1))" "$config"
	} > "$work/config.new"
	put "$work/config.new" "$config"
	size=$(wc -c < "$config")
	if [ "$size" -gt "$MAX_CONFIG" ]; then
		warn "config.txt is $size bytes; Raspberry Pi 5 does not boot when it is over $MAX_CONFIG"
	fi
}

apply_include() {
	new=$(sum_of "$data/$INCLUDE")
	if [ -e "$boot/$INCLUDE" ]; then
		current=$(sum_of "$boot/$INCLUDE")
		if [ "$current" = "$new" ]; then
			:
		elif [ "$current" = "$(recorded include)" ]; then
			put "$data/$INCLUDE" "$boot/$INCLUDE"
		else
			warn "$boot/$INCLUDE was edited, so it is left as it is." \
				"The new version is $data/$INCLUDE."
			return
		fi
	elif [ -n "$(recorded include)" ]; then
		note "$boot/$INCLUDE was deleted by hand; leaving it out"
		return
	else
		put "$data/$INCLUDE" "$boot/$INCLUDE"
	fi
	record include "$new"
}

apply_config() {
	block > "$work/block"
	new=$(sum_of "$work/block")
	found=0
	find_block || found=$?
	case $found in
		0)
			sed -n "${first},${last}p" "$config" > "$work/current"
			current=$(sum_of "$work/current")
			if [ "$current" = "$new" ]; then
				:
			elif [ "$current" = "$(recorded config-block)" ]; then
				replace_lines "$work/block"
			else
				warn "the mFruit OS block in config.txt was edited, so it is left as it is"
				return
			fi
			;;
		1)
			if [ -n "$(recorded config-block)" ]; then
				note "the mFruit OS block was taken out of config.txt by hand; leaving it out"
				return
			fi
			first=1 last=0
			replace_lines "$work/block"
			;;
		*)
			warn "the mFruit OS block markers in config.txt are damaged, so config.txt is left as it is"
			return
			;;
	esac
	record config-block "$new"
}

apply_cmdline() {
	if [ ! -s "$cmdline" ]; then
		warn "$cmdline is missing or empty; not adding the splash options"
		return
	fi
	line=$(sed -n "1{s/$CR\$//;p;}" "$cmdline" | tr '\t' ' ')
	add=
	for opt in $SPLASH; do
		if grep -q -x -F -e "$opt" "$state/cmdline-seen" 2> /dev/null; then
			continue
		fi
		case " $line " in
			*" $opt "*) ;;
			*)
				add="$add $opt"
				mkdir -p "$state" && echo "$opt" >> "$state/cmdline-added"
				;;
		esac
		mkdir -p "$state" && echo "$opt" >> "$state/cmdline-seen"
	done
	if [ -n "$add" ]; then
		sed "1s/$CR\{0,1\}\$/$add&/" "$cmdline" > "$work/cmdline.new"
		put "$work/cmdline.new" "$cmdline"
	fi
}

# Print file $2 with the last whole-word $1 taken out of its first line.
remove_option() {
	re=$(printf '%s\n' "$1" | sed 's/[][\.*^$/]/\\&/g')
	sed "1{
s/^\(.*\) $re\($CR\{0,1\}\)\$/\1\2/
t
s/^\(.*\) $re \(.*\)\$/\1 \2/
t
s/^$re \(.*\)\$/\1/
t
s/^$re\($CR\{0,1\}\)\$/\1/
}" "$2"
}

revert_cmdline() {
	if [ -s "$state/cmdline-added" ] && [ -s "$cmdline" ]; then
		cp "$cmdline" "$work/cmdline"
		while read -r opt; do
			remove_option "$opt" "$work/cmdline" > "$work/cmdline.new"
			mv "$work/cmdline.new" "$work/cmdline"
		done < "$state/cmdline-added"
		if ! cmp -s "$work/cmdline" "$cmdline"; then
			put "$work/cmdline" "$cmdline"
		fi
	fi
	rm -f "$state/cmdline-added" "$state/cmdline-seen"
}

revert_config() {
	found=0
	find_block || found=$?
	case $found in
		0)
			# Keep any line the user added inside the block.
			block > "$work/block"
			sed -n "${first},${last}p" "$config" | sed "s/$CR\$//" > "$work/current"
			grep -v -x -F -f "$work/block" "$work/current" > "$work/keep" || :
			if [ -s "$work/keep" ]; then
				note "config.txt: keeping the lines that were added inside the mFruit OS block"
			fi
			replace_lines "$work/keep"
			;;
		1) ;;
		*)
			warn "the mFruit OS block markers in config.txt are damaged;" \
				"take the block out of config.txt by hand"
			;;
	esac
	rm -f "$state/config-block"
}

revert_include() {
	if [ -e "$boot/$INCLUDE" ]; then
		current=$(sum_of "$boot/$INCLUDE")
		if [ "$current" = "$(recorded include)" ] || [ "$current" = "$(sum_of "$data/$INCLUDE")" ]; then
			rm -f "$boot/$INCLUDE"
			sync
			changed=1
		else
			note "keeping $boot/$INCLUDE: it was edited"
		fi
	fi
	rm -f "$state/include"
}

if [ ! -e "$config" ]; then
	note "no $config (no Raspberry Pi boot partition mounted); boot files not changed"
	exit 0
fi

case $action in
	apply)
		# The include file goes first, so config.txt never names a missing file.
		apply_include
		apply_config
		if [ "$splash" = 1 ]; then apply_cmdline; fi
		;;
	revert)
		revert_config
		revert_include
		if [ "$splash" = 1 ]; then revert_cmdline; fi
		rmdir "$state" 2> /dev/null || :
		;;
esac

if [ "$changed" = 1 ]; then
	note "boot files changed: they take effect at the next reboot"
fi
