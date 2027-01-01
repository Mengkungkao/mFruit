#!/bin/sh
# The conversion test, inside a container made from the Raspberry Pi OS Lite
# image. tests/conversion/run.sh starts it as root, with:
#
#   /t      tests/conversion/
#   /test   the test archive (site/), its TLS certificate (tls/) and the
#           commands of docs/convert.md (bootstrap.sh)
#   /pi     platform/pi/, the raspi-config wrapper
#   /boot-files  tests/fixtures/pi-gen-trixie/: Raspberry Pi OS's stock
#           config.txt and cmdline.txt, which the image's root file system,
#           the container's, does not have
#
# The archive is served at its real address, https://mengkungkao.github.io/,
# which the container resolves to itself, so that the page's commands run
# unchanged.
set -eu

export DEBIAN_FRONTEND=noninteractive

echo "== Serve the test archive at https://mengkungkao.github.io/mFruit/"
cp /test/tls/cert.pem /usr/local/share/ca-certificates/mfruitos-test.crt
update-ca-certificates >/dev/null 2>&1
python3 /t/serve.py /test/www /test/tls &
for _ in 1 2 3 4 5 6 7 8 9 10; do
	if curl -fs -o /dev/null https://mengkungkao.github.io/mFruit/index.html; then
		break
	fi
	sleep 1
done
curl -fsS -o /dev/null https://mengkungkao.github.io/mFruit/index.html

echo "== Raspberry Pi OS as it is"
sed -n 's/^PRETTY_NAME=//p' /etc/os-release
apt-get update -q
mkdir -p /tmp/before
dpkg-query -W -f '${Package} ${Version}\n' | grep -v '^mfruitos-' >/tmp/before/packages
apt-get -s -o Debug::NoLocking=1 full-upgrade >/tmp/before/upgrade

echo "== docs/convert.md, step 2"
# apt asks before it installs; the page leaves the answer to the reader.
echo 'APT::Get::Assume-Yes "true";' >/etc/apt/apt.conf.d/90mfruitos-test
# A conffile prompt would need an answer on standard input, and there is none:
# if the page's sources file differs from the package's, the install fails.
sh -eux /test/bootstrap.sh </dev/null
rm /etc/apt/apt.conf.d/90mfruitos-test

echo "== docs/convert.md, step 3"
sh /t/check.sh --before /tmp/before

echo "== base-files upgrades land beside mFruit OS's files"
apt-get install -y -q --reinstall base-files >/dev/null
sh -c '. /etc/os-release && test "$ID" = mfruitos'
sh -c '. /etc/os-release.debian && test "$ID" = debian'
echo "PASS: reinstalling base-files keeps /etc/os-release"

echo "== Removing mfruitos-branding brings back Debian's files"
apt-get remove -y -q mfruitos-minimal mfruitos-branding >/dev/null
sh -c '. /etc/os-release && test "$ID" = debian'
grep -q '^Debian ' /etc/issue
test ! -e /etc/os-release.debian
test ! -e /etc/issue.debian
if dpkg-divert --list | grep mfruitos-branding; then
	echo "FAIL: mfruitos-branding left a diversion"
	exit 1
fi
if run-parts /etc/update-motd.d | grep 'mFruit OS'; then
	echo "FAIL: the login message still names mFruit OS"
	exit 1
fi
echo "PASS: removal restores Debian's /etc/os-release and /etc/issue"

echo "== And installing it again"
apt-get install -y -q mfruitos-minimal >/dev/null
sh /t/check.sh --before /tmp/before

echo "== raspi.py drives raspi-config"
mkdir -p /boot/firmware
cp /boot-files/config.txt /boot-files/cmdline.txt /boot/firmware/
# The image makes its user at first boot. raspi-config logs in automatically
# as the user with ID 1000.
id -u 1000 >/dev/null 2>&1 || useradd -m -u 1000 mfruit
sh /t/raspi-tools.sh /pi/raspi.py

echo "== mfruitos-pi-dev, the programming tools and examples"
sh /t/pi-dev.sh /t

echo "== mfruitos-venv, mfruit-venv"
sh /t/venv.sh /t

echo "== mfruitos-whisplay-drivers, the driver of the Whisplay HAT Plus"
sh /t/whisplay.sh
