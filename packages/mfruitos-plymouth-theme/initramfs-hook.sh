#!/bin/sh
# initramfs-tools hook, installed as
# /usr/share/initramfs-tools/hooks/mfruitos-plymouth-theme.
#
# The splash at boot comes from the initramfs. plymouth's own hook copies the
# theme that is set into it. This hook names plymouth's as its prerequisite,
# so it runs after it, and fixes two things in the copy:
#
# - For every theme that uses the two-step module, plymouth's hook copies
#   desktop-base's Debian logo over the theme's watermark.png, if desktop-base
#   is installed. This puts the mFruit OS logo back.
# - plymouth's hook adds only the default fonts. This adds Inter, the font
#   the theme names for messages such as fsck's or a disk password prompt.

set -e

PREREQ="plymouth"

prereqs()
{
	echo "${PREREQ}"
}

case "${1}" in
	prereqs)
		prereqs
		exit 0
		;;
esac

theme=/usr/share/plymouth/themes/mfruitos
inter=/usr/share/fonts/opentype/inter/Inter-Regular.otf

# plymouth's hook copies only the theme that is set, so this does nothing
# when another theme is.
if [ ! -d "${DESTDIR}${theme}" ]; then
	exit 0
fi

cp "${theme}/watermark.png" "${DESTDIR}${theme}/watermark.png"

if [ -f "${inter}" ]; then
	mkdir -p "${DESTDIR}${inter%/*}"
	cp "${inter}" "${DESTDIR}${inter}"
	# As plymouth's hook does after adding its fonts. Without a cache,
	# fontconfig still finds the font, only more slowly, so a failure here
	# does not stop the initramfs being built.
	fc-cache -s -f -y "${DESTDIR}" > /dev/null 2>&1 || true
fi
