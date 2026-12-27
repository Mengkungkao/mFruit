#!/bin/sh
# Runs as root in a container made from the image's root file system;
# check-image.sh starts it. It checks what mFruit OS adds to Raspberry Pi OS
# Lite: os-release, the mfruitos-* packages, the archive in APT, the desktop,
# and that the image holds no password, private key or Wi-Fi network.
set -eu

fail() { echo "inside: FAIL: $*" >&2; exit 1; }
ok() { echo "check-image: ok: $*"; }

# shellcheck disable=SC1091
. /etc/os-release
[ "$NAME" = "mFruit OS" ] || fail "os-release NAME=$NAME"
[ "$ID" = mfruitos ] || fail "os-release ID=$ID"
[ "$ID_LIKE" = debian ] || fail "os-release ID_LIKE=$ID_LIKE"
[ "$VERSION_CODENAME" = trixie ] || fail "os-release VERSION_CODENAME=$VERSION_CODENAME"
ok "os-release: $PRETTY_NAME (ID=$ID, ID_LIKE=$ID_LIKE, VERSION_CODENAME=$VERSION_CODENAME)"

# The packages the stage installs, and the ones they bring.
packages="mfruitos-keyring mfruitos-archive mfruitos-branding mfruitos-minimal
	mfruitos-boot-config mfruitos-plymouth-theme mfruitos-pi-dev mfruitos-venv
	mfruitos-firstboot mfruitos-update
	mfruitos-desktop mfruitos-greeter mfruitos-session mfruitos-shell
	mfruitos-theme mfruitos-desktop-theme mfruitos-settings mfruitos-core
	mfruitos-system"
for p in $packages; do
	status=$(dpkg-query -W -f '${Status}' "$p" 2>/dev/null || true)
	[ "$status" = "install ok installed" ] || fail "$p: ${status:-not installed}"
done
# shellcheck disable=SC2086 # one word per package
changed=$(dpkg --verify $packages 2>&1 || true)
[ -z "$changed" ] || fail "files of mfruitos-* packages differ from the packages: $changed"
# shellcheck disable=SC2086
versions=$(dpkg-query -W -f '${Package} ${Version}, ' $packages | sed 's/, $//')
ok "installed, files as packaged: $versions"

# APT reads the archive, and each mfruitos-* package comes from it.
apt-get update --error-on=any >/tmp/apt-update.log 2>&1 || { cat /tmp/apt-update.log; fail "apt-get update"; }
grep -q 'https://mengkungkao.github.io/mFruit trixie InRelease' /tmp/apt-update.log ||
	{ cat /tmp/apt-update.log; fail "apt-get update did not read the mFruit OS archive"; }
for p in $packages; do
	policy=$(apt-cache policy "$p")
	installed=$(echo "$policy" | sed -n 's/^  Installed: //p')
	candidate=$(echo "$policy" | sed -n 's/^  Candidate: //p')
	[ "$installed" = "$candidate" ] || fail "$p: installed $installed, candidate $candidate"
	# The installed version, at the pin's priority, and the archive below it.
	echo "$policy" | grep -Fqx " *** $installed 1001" || fail "$p $installed is not at priority 1001: $policy"
	echo "$policy" | sed -n '/^ \*\*\* /{n;p;}' | grep -q ' https://mengkungkao\.github\.io/mFruit trixie/main ' ||
		fail "$p $installed does not come from the mFruit OS archive: $policy"
done
ok "apt-get update reads https://mengkungkao.github.io/mFruit trixie with no errors or warnings; every mfruitos-* package is its newest version there, at priority 1001"
echo "check-image: apt-get full-upgrade would: $(apt-get -s full-upgrade | grep -E '^[0-9]+ upgraded')"

# What the packages set up.
theme=$(plymouth-set-default-theme)
[ "$theme" = mfruitos ] || fail "Plymouth theme is $theme"
n=$(find /usr/share/doc/mfruitos/examples -name '*.py' | wc -l)
[ "$n" -eq 4 ] || fail "want 4 examples in /usr/share/doc/mfruitos/examples, found $n"
command -v mfruit-venv >/dev/null || fail "no mfruit-venv"
ok "Plymouth theme mfruitos, 4 examples, mfruit-venv"

# The desktop: greetd is the display manager, and the login screen becomes
# the default once Raspberry Pi's first-boot user setup is done. What
# Settings only recommends is there, as mfruitos-desktop depends on it.
case $(readlink /etc/systemd/system/display-manager.service || true) in
	*/greetd.service) ;;
	*) fail "greetd is not the display manager" ;;
esac
[ "$(systemctl is-enabled mfruitos-boot-to-desktop.service)" = enabled ] ||
	fail "mfruitos-boot-to-desktop.service is not enabled"
for program in mfruit-shell mfruit-settings greetd cage labwc; do
	command -v "$program" >/dev/null || fail "no $program"
done
for p in bluez network-manager packagekit polkitd; do
	[ "$(dpkg-query -W -f '${Status}' "$p" 2>/dev/null || true)" = "install ok installed" ] || fail "$p is not installed"
done
ok "desktop: greetd is the display manager, boot to the login screen enabled; the shell, Settings, BlueZ, NetworkManager, PackageKit and polkit there"

# No secrets: the repository is public, and so is what a workflow keeps.
# The first user, SSH and Wi-Fi come from Imager's settings or the first-boot
# dialog; Raspberry Pi OS makes the SSH host keys at the first boot.
passwords=$(awk -F: '$2 !~ /^[!*]/ { print $1 }' /etc/shadow)
[ -z "$passwords" ] || fail "accounts with a password, or with an empty one: $passwords"
wifi=$(find /etc/NetworkManager/system-connections -type f 2>/dev/null)
[ -z "$wifi" ] || fail "saved network connections: $wifi"
! grep -qs '^[[:space:]]*network[[:space:]]*=' /etc/wpa_supplicant/wpa_supplicant.conf ||
	fail "a Wi-Fi network in /etc/wpa_supplicant/wpa_supplicant.conf"
ssh=$(find /etc/ssh -name 'ssh_host_*key' 2>/dev/null; find /root /home -name authorized_keys 2>/dev/null)
[ -z "$ssh" ] || fail "SSH keys in the image: $ssh"
# Debian's ssl-cert makes a self-signed certificate's key when it is
# installed; nothing in the image uses it.
private=$(grep -rlsI -e '-----BEGIN [A-Z ]*PRIVATE KEY' /etc /root /home |
	grep -vx /etc/ssl/private/ssl-cert-snakeoil.key || true)
[ -z "$private" ] || fail "private keys in the image: $private"
ok "no secrets: every account locked, no saved network, no SSH keys, no private key"

# SSH is off until the person turns it on, in Imager's settings, raspi-config
# or Settings (docs/security/rules.md).
for u in ssh.service ssh.socket; do
	[ "$(systemctl is-enabled "$u" 2>/dev/null || true)" = disabled ] || fail "$u is on in the image"
done
ok "SSH off: ssh.service and ssh.socket disabled"

# The first boot is still to come: its service is on, the timer it turns on
# is not yet, and none of its marks are in the image.
[ "$(systemctl is-enabled mfruitos-firstboot.service)" = enabled ] || fail "mfruitos-firstboot.service is not enabled"
[ "$(systemctl is-enabled mfruitos-power-check.service)" = enabled ] || fail "mfruitos-power-check.service is not enabled"
[ "$(systemctl is-enabled mfruitos-update-check.timer || true)" = disabled ] ||
	fail "the update timer is on before the first boot"
for f in firstboot-done firstboot-done.new welcome updates; do
	[ ! -e "/var/lib/mfruitos/$f" ] || fail "the image has /var/lib/mfruitos/$f"
done
# Raspberry Pi's first boot is there as Raspberry Pi OS Lite has it: the user
# setup dialog, which pi-gen's rename-user turned on, and cloud-init.
[ "$(systemctl is-enabled userconfig.service 2>/dev/null || true)" = enabled ] || fail "userconfig.service is not enabled"
state=$(systemctl is-enabled cloud-init-main.service 2>/dev/null || true)
case $state in
	enabled | static | indirect | generated) ;;
	*) fail "cloud-init-main.service is $state" ;;
esac
ok "first boot to come: mfruitos-firstboot and power check enabled, update timer off, no marks; cloud-init and userconfig enabled"

# mfruitos-firstboot 0.2 turns cloud-init off once it has set up the first
# boot: its service is on, and cloud-init's off switch is not in the image,
# or cloud-init would not apply Imager's settings at all.
[ "$(systemctl is-enabled mfruitos-cloud-init-done.service 2>/dev/null || true)" = enabled ] ||
	fail "mfruitos-cloud-init-done.service is not enabled"
[ -L /etc/systemd/system/cloud-init.target.wants/mfruitos-cloud-init-done.service ] ||
	fail "cloud-init.target does not want mfruitos-cloud-init-done.service"
[ -x /usr/lib/mfruitos/cloud-init-done ] || fail "no /usr/lib/mfruitos/cloud-init-done"
for f in /etc/cloud/cloud-init.disabled /etc/cloud/cloud-init.disabled.new; do
	[ ! -e "$f" ] || fail "the image has $f: cloud-init would not run at the first boot"
done
ok "cloud-init off after the first boot: mfruitos-cloud-init-done.service enabled for cloud-init.target, no off switch in the image"
