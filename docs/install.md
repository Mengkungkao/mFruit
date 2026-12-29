# Install mFruit OS with Raspberry Pi Imager

mFruit OS has its own list for Raspberry Pi Imager. Once Imager reads it, you
pick mFruit OS like any other operating system, and Imager's settings (user,
Wi-Fi, SSH, locale) work as they do for Raspberry Pi OS.

The list is at:

```
https://mengkungkao.github.io/mFruit/imager/os-list.json
```

Each release replaces it with the newest image.

> **mFruit OS 0.1 (v0.1.0) is for test devices only.** It trusts only the
> throwaway test key that signs the archive today. Once the archive is signed
> with the real key, a card with this image gets no mFruit OS updates until you
> run the commands under
> [A device that missed step a](security/keys.md#a-device-that-missed-step-a).

## Add the list to Imager

**Imager 2.0 or later:**

1. Open **App Options**.
2. Next to **Content Repository**, choose **Edit**.
3. Choose **Use custom URL** and enter the address above.
4. Choose **Apply & Restart**.

**Any version, from a terminal:**

```sh
rpi-imager --repo https://mengkungkao.github.io/mFruit/imager/os-list.json
```

To go back to Raspberry Pi's own list, choose **Use the official Raspberry Pi
operating system repository** in the same dialog, or start Imager without
`--repo`.

## Write the card

1. **Device:** Raspberry Pi 4. Other boards are not tested yet, so the list
   offers only this one.
2. **Operating system:** mFruit OS 0.1 (64-bit).
3. **Storage:** your microSD card. Everything on it is erased.
4. **Customisation:** set a user name and password, and your Wi-Fi network
   with its country. Turn on SSH if you want to log in over the network.

Imager downloads the image, writes it, and checks it.

## First boot

The first boot takes a minute or two longer than later ones while the root
file system grows to fill the card. Then mFruit OS shows its login prompt.

- **With Imager's settings,** log in with the user you set. Wi-Fi connects
  and SSH is on if you asked for it.
- **Without them,** mFruit OS asks for a user name and password before the
  first login. Wi-Fi stays off until its country is set: run
  `sudo raspi-config`, then **Localisation Options** > **WLAN Country**.
  Ethernet works without it.

The first login shows a welcome message. mFruit OS checks for updates once a
day and shows at login how many are waiting. To install them:

```sh
sudo apt update && sudo apt full-upgrade
```

## Already running Raspberry Pi OS?

You can turn Raspberry Pi OS Lite (Trixie, 64-bit) into mFruit OS without a
new card: see [convert.md](convert.md).
