# Test fixtures

`pi-gen-trixie/config.txt` and `pi-gen-trixie/cmdline.txt` are the boot files
pi-gen puts on a new Raspberry Pi OS Trixie arm64 image, copied unchanged from
`stage1/00-boot-files/files/` in
[RPi-Distro/pi-gen](https://github.com/RPi-Distro/pi-gen), branch `arm64`,
commit `ac7da68` (2026-11-30). pi-gen is © Raspberry Pi (Trading) Ltd. under
the BSD 3-Clause licence.

`test-key/mfruitos-archive-test.asc` is the public half of the throwaway test
key that signed the mFruit OS archive from 2026-12-18 until the real key
replaced it, and `test-key/archive/` is the index of `trixie` that it signed on
2026-12-28, copied unchanged from
<https://mengkungkao.github.io/mFruit/dists/trixie/>. The tests show with them
that a system without the test key in its keyring refuses such an archive. No
private key is here, and none is needed.
