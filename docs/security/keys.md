# Archive signing key

Every mFruit OS system trusts the mFruit OS APT archive because the archive's
`InRelease` file is signed with this key. Whoever holds the key can send code to
every mFruit OS system, to run as root. If the key is lost, no further updates
can reach those systems. This page tells the owner how to create the key, back
it up and give CI the part it signs with.

`tests/test_keys_doc.py` runs the commands on this page with a throwaway key on
every CI run. If you change a command here, run `make test`, or
`python3 -m pytest tests/test_keys_doc.py` on any machine with GnuPG.

## The parts of the key

| Part | Type | Use | Expires | Where it is kept |
|---|---|---|---|---|
| Primary key | ed25519 | Certify only: creates, extends and revokes subkeys | 10 years | Offline, in an encrypted backup file on two USB sticks |
| Signing subkey | ed25519 | Sign only: signs the archive | 2 years | In GitHub, as a secret that only the publishing workflows can read |
| Revocation certificate | | Revokes the whole key | Never | In the backup and in your password manager |
| Public key | | Lets APT check signatures | | `packages/mfruitos-keyring/keys/mfruitos-archive.asc`, from which the `mfruitos-keyring` package and the copy on the archive's web site are built |

The primary key is never on a computer while that computer is online. If the
CI copy of the subkey leaks, the primary key revokes it and creates a new one.

Other parts of mFruit OS rely on these names:

| What | Name |
|---|---|
| User ID | `mFruit OS Archive Signing Key` |
| GitHub environment | `archive`. Only the branch `main` and tags that match `mfruitos-*/*` can use it. Package release tags are named `<source package>/<version>`. |
| GitHub secret in that environment | `MFRUITOS_ARCHIVE_SIGNING_KEY`: the signing subkey, ASCII-armored, without a passphrase |
| Public key file | `packages/mfruitos-keyring/keys/mfruitos-archive.asc`. Every `.asc` file in that folder goes into the keyring, and `build/archive/publish.sh` refuses to publish an archive that those keys do not accept. The test key's is `mfruitos-archive-test.asc`, in the same folder. |

## Current key

CI signs with the **test key**. There is no real key yet: the next step is
[step a](#a-release-both-public-keys) of the change to it.

| | Real key | Test key |
|---|---|---|
| User ID | `mFruit OS Archive Signing Key` | `mFruit OS TEST archive key - not for users` |
| Primary key fingerprint | not made yet | `50595585BCA2B9A9FCB99374B8D3DCEB61E48F9D` |
| Signing subkey fingerprint | not made yet | `AA5F75F8B5EC92792046716B0112152440FF5CAF` |
| Signing subkey expires | | 2027-12-18 |
| Who trusts it | | Test devices only |

A system may show only fingerprints that are in this table.

## Change from the test key to the real key

A system trusts only the keys in its own `mfruitos-keyring`, and it gets a new
`mfruitos-keyring` only from an archive it trusts. So the order matters: the
real public key goes out first, signed with the test key, and CI switches when
every device has it. The other way round, every device is cut off from updates
at once.

| Step | Who | CI signs with | Devices trust |
|---|---|---|---|
| [a. Release both public keys](#a-release-both-public-keys) | You make the key; the rest can be an agent's work | Test key | Test key |
| [b. Upgrade every test device](#b-upgrade-every-test-device) | You | Test key | Both |
| [c. Switch CI to the real key](#c-switch-ci-to-the-real-key) | You alone | **Real key** | Both |
| [d. Take the test key out](#d-take-the-test-key-out) | An agent can do it | Real key | Real key |

**There is no way back after step c.** GitHub never shows a secret again, and
the secret was the only copy of the test key. A device that step b missed then
needs [the commands below](#a-device-that-missed-step-a).

### a. Release both public keys

1. Do steps 1, 2, 3, 4, 5, 7, 8 and 10 of [Create the key](#create-the-key).
   **Leave out steps 6 and 9.** Step 9 switches CI to the real key, which is
   too early now, and step 6 only makes the copy for it.
2. If an agent does the rest, give it one file, `mfruitos-archive.asc`: the
   public key. Never give it the backup, the passphrase or the USB sticks.
3. `packages/mfruitos-keyring/keys/` now holds two files, one for each key.
   Fill in the table under [Current key](#current-key), add a new version to
   the changelog, and release `mfruitos-keyring`: **Publish package**, then
   **Promote to stable**.

### b. Upgrade every test device

On every device that runs mFruit OS, also the ones in a drawer:

```sh
sudo apt update && sudo apt full-upgrade
```

Then check each one from your clone of the repository:

```sh
tests/device/archive-key.sh <user>@<address> ready
```

It asks for no password and changes nothing on the device. Go on to step c
only when it ends with `all checks passed` for every device.

### c. Switch CI to the real key

Do this yourself: the subkey has no passphrase between steps 6 and 9.

1. Follow [Restore the backup](#restore-the-backup), then do steps 6, 8 and 9
   of [Create the key](#create-the-key).
2. In the repository's Actions tab, run **Sign the archive again** on `main`
   and approve it. From then on the archive is signed with the real key.
3. On each device, run `sudo apt update`. It must show no error and no
   warning about the mFruit OS archive.

The same run signs mFruit OS's catalogue of apps again
([build/catalogue](../../build/catalogue/README.md)), which has the archive's key.
Nothing else needs a new signature: mFruit Store shows Debian's catalogue, which
Debian signs, and it installs through APT, which checks every archive with that
archive's own key.

From now on a package's release tag must be on a commit that has the real
public key. For an older commit the **Publish package** workflow stops with
`is not signed by a key in`, and nothing is published.

### d. Take the test key out

As long as a device trusts the test key, whoever has a copy of it can sign
packages for that device. In your clone of the repository:

<!-- test: drop-test-key -->
```sh
git rm packages/mfruitos-keyring/keys/mfruitos-archive-test.asc
```

Take the test key out of the [Current key](#current-key) table, add a new
version to the changelog, and release `mfruitos-keyring` as in step a. Upgrade
every device as in step b. Then:

```sh
tests/device/archive-key.sh <user>@<address> done
```

It checks that the device updates with the real key only, and that it refuses
an archive that was signed with the test key.

### A device that missed step a

Such a device still trusts only the test key. After step c it gets no more
mFruit OS updates; Debian's and Raspberry Pi's still work. `sudo apt update`
shows `Missing key ..., which is needed to verify signature` for
`mengkungkao.github.io/mFruit`. That may be only a warning, as APT goes on
with the package lists it already has, so the daily update check and the login
message do not notice it.

On that device, in your home folder, fetch the new keyring and look at it:

<!-- test: missed-get -->
```sh
curl -fsSL -o mfruitos-archive-keyring.pgp https://mengkungkao.github.io/mFruit/mfruitos-archive-keyring.pgp
gpg --show-keys mfruitos-archive-keyring.pgp
```

Compare every fingerprint it prints with the [Current key](#current-key) table
of this page **on GitHub**, not with a copy on the device. If one is not in the
table, stop and delete the file. Otherwise:

<!-- test: missed-install -->
```sh
sudo install -m 644 mfruitos-archive-keyring.pgp /usr/share/keyrings/mfruitos-archive-keyring.pgp
rm mfruitos-archive-keyring.pgp
sudo apt update
sudo apt full-upgrade
```

### The v0.1.0 image trusts only the test key

The image of [release v0.1.0](https://github.com/Mengkungkao/mFruit/releases/tag/v0.1.0)
was made on 2026-12-20 and has the test key inside. A card written with it
updates until step c, and never again by itself after that: every new card with
v0.1.0 then needs [the commands above](#a-device-that-missed-step-a) before its
first update. Raspberry Pi Imager offers v0.1.0 until a newer release replaces
it in the list. Make that release after step d, so that its image trusts only
the real key.

## Create the key

This takes about 30 minutes. Work in one terminal window from start to finish,
because the commands share shell variables. If you close the window halfway,
switch the computer off (that erases everything in memory) and start again.

### What you need

- A Linux computer that you own, running Debian, Ubuntu or Raspberry Pi OS,
  with GnuPG 2.2 or later (`gpg --version`). The commands were tested with
  GnuPG 2.4.4 on Ubuntu 24.04 and GnuPG 2.4.7 on Debian Trixie.
- No coding agent on that computer while you do this. An agent runs as you,
  so it can read every file you can, the private key included. Use a computer
  without one, such as a Raspberry Pi with a freshly written card, or close
  every agent session first (`pgrep -af claude` must print nothing).
- The GitHub CLI (`gh`), logged in as the owner of `Mengkungkao/mFruit`
  (`gh auth status`).
- A clone of this repository.
- Two USB sticks. Any file system will do, because the backup file is
  encrypted.
- A new, long passphrase for the key, saved in your password manager. Without
  the passphrase the backups are useless.
- A repository that can have environments. A private repository needs GitHub
  Pro, Team or Enterprise for environments. A public repository can have them
  on any plan. GitHub Pages, which will serve the archive, has the same rule.

While you are still online, install GnuPG:

```sh
sudo apt install gnupg
```

Then disconnect the computer from the network: unplug the cable and switch off
Wi-Fi. Keep it offline until step 9. Switch off swap until the next restart,
so that nothing in memory is written to the disk:

```sh
sudo swapoff -a
```

### 1. Open a keyring in memory

<!-- test: create 1 -->
```sh
work="$(mktemp -d /dev/shm/mfruitos-key.XXXXXX)"
online="$(mktemp -d /dev/shm/mfruitos-online.XXXXXX)"
export GNUPGHOME="$work/gnupg"
export GPG_TTY="$(tty)"
backup="$work/backup" check="$work/check" ci="$work/ci"
mkdir -m 700 "$GNUPGHOME" "$backup" "$check" "$ci"
for home in "$GNUPGHOME" "$check" "$ci"; do echo no-allow-external-cache > "$home/gpg-agent.conf"; done
```

`/dev/shm` is in memory, not on the disk. The private key never reaches the
disk, and switching the computer off erases it.

- `$work` holds everything secret. Step 8 erases it.
- `$GNUPGHOME` is the keyring that holds the new key. `$check` and `$ci` are
  two more keyrings, for steps 5 and 6.
- `$backup` collects the files that go on the USB sticks.
- `$online` collects the only files that may stay on this computer once it is
  online again: the public key, the revocation certificate and the CI copy of
  the subkey.
- `no-allow-external-cache` stops the desktop password manager from offering to
  save the passphrase.

### 2. Create the primary key

<!-- test: create 2 -->
```sh
gpg --quick-generate-key "mFruit OS Archive Signing Key" ed25519 cert 10y
fpr=$(gpg --with-colons --list-secret-keys | awk -F: '$1 == "fpr" { print $10; exit }')
```

A dialog asks for the new passphrase twice. GnuPG asks for the passphrase again
in later steps. Type the same passphrase every time, except where step 6 says
otherwise.

### 3. Add the signing subkey

<!-- test: create 3 -->
```sh
gpg --quick-add-key "$fpr" ed25519 sign 2y
sub=$(gpg --with-colons --list-keys "$fpr" | awk -F: '$1 == "sub" { s = 1 } s && $1 == "fpr" { print $10; s = 0 }' | tail -n 1)
gpg --list-secret-keys --with-subkey-fingerprint "$fpr"
```

The list looks like this, with your own dates and fingerprints:

```text
sec   ed25519 2026-12-18 [C] [expires: 2036-12-15]
      <primary key fingerprint: 40 hexadecimal digits>
uid           [ultimate] mFruit OS Archive Signing Key
ssb   ed25519 2026-12-18 [S] [expires: 2028-12-17]
      <signing subkey fingerprint: 40 hexadecimal digits>
```

`[C]` means that the primary key can only certify. `[S]` means that the subkey
can only sign.

### 4. Collect the backup

<!-- test: create 4 -->
```sh
gpg --armor --export-secret-keys "$fpr" > "$backup/mfruitos-archive-secret.asc"
gpg --armor --export "$fpr" > "$backup/mfruitos-archive.asc"
cp "$GNUPGHOME/openpgp-revocs.d/$fpr.rev" "$backup/mfruitos-archive-revocation.asc"
printf 'primary key     %s\nsigning subkey  %s\n' "$fpr" "$sub" > "$backup/fingerprints.txt"
cp "$backup/mfruitos-archive.asc" "$backup/mfruitos-archive-revocation.asc" "$online/"
```

| File | Contents |
|---|---|
| `mfruitos-archive-secret.asc` | The primary key and the subkey, protected by the passphrase |
| `mfruitos-archive.asc` | The public key |
| `mfruitos-archive-revocation.asc` | The revocation certificate, which GnuPG wrote in step 2 |
| `fingerprints.txt` | Both fingerprints, so that you can tell backups apart |

A revocation certificate cannot sign anything. But anyone who has it can revoke
the key, and that ends the update channel. Keep it as safe as the backup.

### 5. Check that the backup can be restored

<!-- test: create 5 -->
```sh
gpg --homedir "$check" --import "$backup/mfruitos-archive-secret.asc"
gpg --homedir "$check" --list-secret-keys
```

The list must start with `sec`, not `sec#`, and must have an `ssb` line. That
shows the backup holds both private keys. `sec#` would mean the primary key is
missing.

### 6. Make the CI copy of the subkey

CI signs with no person present, so its copy of the subkey has no passphrase.
It holds the subkey only: the primary key stays offline, and your passphrase
never goes to GitHub.

<!-- test: create 6 -->
```sh
gpg --armor --export-secret-subkeys "$sub!" > "$ci/subkey.asc"
gpg --homedir "$ci" --import "$ci/subkey.asc"
grip=$(gpg --homedir "$ci" --with-colons --with-keygrip --list-secret-keys | awk -F: '$1 == "ssb" { s = 1 } s && $1 == "grp" { print $10; s = 0 }')
gpg-connect-agent --homedir "$ci" "PASSWD $grip" /bye
```

The `!` after `$sub` exports that one subkey. The last command removes the
passphrase from this copy only, and prints `OK` when it is done. It opens three
dialogs:

1. Enter the passphrase.
2. "Please enter the new passphrase": leave it empty and press Enter.
3. "You have not entered a passphrase": choose **Yes, protection is not
   needed**. In the terminal dialog it is already selected: press Enter.

Then export the copy and test it:

<!-- test: create 6 -->
```sh
gpg --homedir "$ci" --armor --export-secret-subkeys "$sub!" > "$online/ci-signing-subkey.asc"
gpg --homedir "$ci" --list-secret-keys
gpg --export "$fpr" > "$ci/keyring.gpg"
echo "mFruit OS signing test" |
  gpg --homedir "$ci" --batch --pinentry-mode error --local-user "$sub!" --clearsign |
  gpgv --keyring "$ci/keyring.gpg"
```

- The list must show `sec#`: the primary key is not in this copy, which is
  correct. It must also show `ssb`.
- The test must end with `gpgv: Good signature from "mFruit OS Archive Signing
  Key"`. That shows the copy signs without a passphrase, and the public key
  accepts its signatures.
- If GnuPG reports `signing failed: No pinentry`, the copy still has a
  passphrase. Run the `gpg-connect-agent` command again.

### 7. Copy the backup to the USB sticks

Seal the backup in one encrypted file. When the dialog asks, type the key's
passphrase twice.

<!-- test: create 7 -->
```sh
name="mfruitos-archive-key-$(date +%Y-%m-%d).tar.gpg"
tar -C "$backup" -cf - . | gpg --symmetric --output "$work/$name"
```

Plug in the first stick. `ls /media/$USER/` shows the folder where it is
mounted. Put that folder after `stick=` and run:

<!-- test: create 7 -->
```sh
stick=/media/$USER/YOUR-STICK
cp "$work/$name" "$stick/" && sync
gpg --decrypt "$stick/$name" | tar -tvf -
```

The list must show `./` and the four files from step 4. Eject the stick in the
file manager. Then do the same with the second stick. Keep the two sticks in
two different places, and not next to the computer.

### 8. Erase the private key from this computer

<!-- test: create 8 -->
```sh
for home in "$GNUPGHOME" "$check" "$ci"; do gpgconf --homedir "$home" --kill gpg-agent; done
rm -rf "$work"
unset GNUPGHOME
ls "$online"
```

The list must show only `ci-signing-subkey.asc`, `mfruitos-archive.asc` and
`mfruitos-archive-revocation.asc`. The first is missing if you left out step 6,
the other two if you started from the backup. Now connect the computer to the
network again.

### 9. Store the subkey in GitHub

**This switches CI to the new key.** For the first real key, do it only in
[step c](#c-switch-ci-to-the-real-key) of the change from the test key: a
device that does not have the new public key yet gets no more updates.

Check whether the `archive` environment exists:

<!-- test: create 9 -->
```sh
repo=Mengkungkao/mFruit
gh api "repos/$repo/environments/archive" --jq .name
```

If this prints `archive`, skip the next block. If it says `Not Found (HTTP
404)`, create the environment. It is restricted to the branch `main` and to
package release tags:

<!-- test: create 9 -->
```sh
gh api --method PUT "repos/$repo/environments/archive" \
  -F 'deployment_branch_policy[protected_branches]=false' \
  -F 'deployment_branch_policy[custom_branch_policies]=true'
gh api --method POST "repos/$repo/environments/archive/deployment-branch-policies" \
  -f name=main -f type=branch
gh api --method POST "repos/$repo/environments/archive/deployment-branch-policies" \
  -f 'name=mfruitos-*/*' -f type=tag
```

Store the subkey as an encrypted secret of the environment, then delete the
file:

<!-- test: create 9 -->
```sh
gh secret set MFRUITOS_ARCHIVE_SIGNING_KEY --env archive --repo "$repo" < "$online/ci-signing-subkey.asc"
gh secret list --env archive --repo "$repo"
rm "$online/ci-signing-subkey.asc"
```

`gh` encrypts the secret on your computer before sending it. GitHub gives it
only to workflow jobs that declare `environment: archive` and run on `main` or
on a matching tag. A workflow must never print it.

### 10. Publish the public key

Go to your clone of this repository and run the block below. If it is on
another computer, take `mfruitos-archive.asc` there on a USB stick; it is not
secret.

<!-- test: create 10 -->
```sh
cp "$online/mfruitos-archive.asc" packages/mfruitos-keyring/keys/mfruitos-archive.asc
gpg --show-keys --with-subkey-fingerprint packages/mfruitos-keyring/keys/mfruitos-archive.asc
```

Fill in the [Current key](#current-key) table at the top of this page with the
two fingerprints and the subkey's expiry date. Add a new version at the top of
`packages/mfruitos-keyring/debian/changelog`. Commit the three files and open a
pull request. Once it is merged, release the new `mfruitos-keyring` as
[packages/README.md](../../packages/README.md) describes. CI signs that release
with the subkey it has at that moment, and checks first that the public keys in
the repository accept the signature.

Save `$online/mfruitos-archive-revocation.asc` as a secure note in your
password manager. If both sticks fail or the passphrase is lost, that copy is
the only way left to revoke the key. Then delete the folder:

<!-- test: create 10 -->
```sh
rm -rf "$online"
```

Finally, add a calendar reminder for six months before the subkey expires. See
[Extend the signing subkey](#extend-the-signing-subkey).

## The test key

Until the real key exists, CI signs with a throwaway test key. It has the same
parts, an ed25519 primary key that only certifies and an ed25519 subkey that
only signs, so CI runs the same code with both keys. But the test key has no
passphrase, no backup and no revocation certificate. Its user ID is
`mFruit OS TEST archive key - not for users`. Only test devices may trust it.

To create the test key, or to replace it, run this from your clone of the
repository while online. The `archive` environment must exist (see step 9).

<!-- test: test-key -->
```sh
export GNUPGHOME="$(mktemp -d /dev/shm/mfruitos-test-key.XXXXXX)"
gpg --batch --passphrase '' --quick-generate-key "mFruit OS TEST archive key - not for users" ed25519 cert 1y
fpr=$(gpg --with-colons --list-secret-keys | awk -F: '$1 == "fpr" { print $10; exit }')
gpg --batch --passphrase '' --quick-add-key "$fpr" ed25519 sign 1y
sub=$(gpg --with-colons --list-keys "$fpr" | awk -F: '$1 == "sub" { s = 1 } s && $1 == "fpr" { print $10; s = 0 }' | tail -n 1)
gpg --armor --export "$fpr" > packages/mfruitos-keyring/keys/mfruitos-archive-test.asc
gpg --armor --export-secret-subkeys "$sub!" |
  gh secret set MFRUITOS_ARCHIVE_SIGNING_KEY --env archive --repo Mengkungkao/mFruit
gpgconf --kill gpg-agent
rm -rf "$GNUPGHOME"
unset GNUPGHOME
```

Then fill in the [Current key](#current-key) table, add a new version to
`packages/mfruitos-keyring/debian/changelog`, and commit both with the new
`packages/mfruitos-keyring/keys/mfruitos-archive-test.asc`. Release that
version of `mfruitos-keyring` as [packages/README.md](../../packages/README.md)
describes. Devices that trusted the old test key need
[the commands above](#a-device-that-missed-step-a).

The real key replaces the test key in the order of
[Change from the test key to the real key](#change-from-the-test-key-to-the-real-key).
Do not make a new test key after that: this block would switch CI back to a
key that no device should trust.

## Later

### Restore the backup

Some of the tasks below need the primary key. Disconnect the computer from the
network, run the block from [step 1](#1-open-a-keyring-in-memory), and plug in
one of the sticks. Put its folder after `stick=`, put the date of the newest
backup file in the file name, and run:

<!-- test: restore -->
```sh
stick=/media/$USER/YOUR-STICK
file="$stick/mfruitos-archive-key-YYYY-MM-DD.tar.gpg"
gpg --decrypt "$file" | tar -C "$backup" -xf -
gpg --import "$backup/mfruitos-archive-secret.asc"
fpr=$(gpg --with-colons --list-secret-keys | awk -F: '$1 == "fpr" { print $10; exit }')
sub=$(gpg --with-colons --list-keys "$fpr" | awk -F: '$1 == "sub" { s = 1 } s && $1 == "fpr" { print $10; s = 0 }' | tail -n 1)
mkdir -p "$GNUPGHOME/openpgp-revocs.d"
cp "$backup/mfruitos-archive-revocation.asc" "$GNUPGHOME/openpgp-revocs.d/$fpr.rev"
gpg --list-secret-keys --with-subkey-fingerprint
```

`$sub` is the newest subkey. The `mkdir` and `cp` lines put the revocation
certificate where step 4 expects it.

### Extend the signing subkey

APT refuses an archive signed by an expired subkey. Systems learn the new expiry
date only when they install the new `mfruitos-keyring`. So extend the subkey at
least six months before it expires.

[Restore the backup](#restore-the-backup), then run:

<!-- test: extend -->
```sh
gpg --quick-set-expire "$fpr" 2y "$sub"
```

Then do steps 4 to 10 of [Create the key](#create-the-key) again. In step 9 the
environment already exists. CI needs the new copy, because GnuPG refuses to sign
with a subkey that it thinks has expired. Then release a new version of
`mfruitos-keyring` with the new public key.

The primary key also expires. When less than two years are left, also run
`gpg --quick-set-expire "$fpr" 10y` before step 4.

### Replace the signing subkey

A system can only check signatures from subkeys that its `mfruitos-keyring`
already contains. So a new subkey has to reach systems before CI signs with
it.

[Restore the backup](#restore-the-backup) and add the new subkey:

<!-- test: replace -->
```sh
gpg --quick-add-key "$fpr" ed25519 sign 2y
sub=$(gpg --with-colons --list-keys "$fpr" | awk -F: '$1 == "sub" { s = 1 } s && $1 == "fpr" { print $10; s = 0 }' | tail -n 1)
```

- **Planned replacement.** Do steps 4, 5, 7, 8 and 10, but not steps 6 and 9.
  Release `mfruitos-keyring` with the new public key. CI still signs with the
  old subkey, so systems accept the new keyring. Some weeks later, restore the
  newest backup again, which sets `$sub` to the new subkey, and do steps 6, 8
  and 9.
- **The CI copy has leaked.** Before you add the new subkey, revoke the old
  one: run `gpg --edit-key "$fpr"`. At the `gpg>` prompt, type `key 1` to
  select the subkey (it is then marked `ssb*`). Type `revkey`, answer `y`,
  choose `1` ("Key has been compromised"), press Enter for no description,
  answer `y`, then type `save`. Then add the new subkey and do all of steps 4
  to 10 at once, [sign the archive
  again](#sign-an-archive-that-the-old-key-signed), and release
  `mfruitos-keyring` straight away. Systems that
  install it before CI switches to the new subkey keep updating. The others
  reject the archive from then on, and their owners must install the new
  `mfruitos-keyring` by hand.

### If the primary key or its passphrase is lost

The subkey in CI keeps signing until it expires, but nobody can extend it.
Before it expires:

1. Copy `packages/mfruitos-keyring/keys/mfruitos-archive.asc`, the old public
   key, to `packages/mfruitos-keyring/keys/mfruitos-archive-old.asc`.
2. Create a new key with this page, but skip step 9, so that CI keeps signing
   with the old subkey. Step 10 puts the new public key in
   `packages/mfruitos-keyring/keys/mfruitos-archive.asc`.
3. Release `mfruitos-keyring` with both public keys. Systems accept it, because
   the old subkey signed it.
4. Some weeks later, restore the new key's backup and do steps 6, 8 and 9.
   CI now signs with the new subkey.

### If the primary key is stolen

The thief may also hold the subkey, so act at once:

1. Revoke the old key, so that anyone who copied its public key somewhere else
   learns that it is revoked. Save the revocation certificate from your
   password manager or a backup as a file, put its path after `revocation=`
   and run this in your clone of the repository:

   <!-- test: revoke -->
   ```sh
   revocation=YOUR-REVOCATION-FILE
   export GNUPGHOME="$(mktemp -d /dev/shm/mfruitos-revoke.XXXXXX)"
   gpg --import packages/mfruitos-keyring/keys/mfruitos-archive.asc
   sed 's/^:-----BEGIN/-----BEGIN/' "$revocation" | gpg --import
   mkdir -p packages/mfruitos-keyring/revoked
   gpg --armor --export > packages/mfruitos-keyring/revoked/mfruitos-archive-revoked.asc
   gpg --show-keys packages/mfruitos-keyring/revoked/mfruitos-archive-revoked.asc
   gpgconf --kill gpg-agent
   rm -rf "$GNUPGHOME"
   unset GNUPGHOME
   ```

   The `sed` command removes the colon that GnuPG puts before the `-----BEGIN`
   line to stop accidental use. The list must show `[revoked]`.
2. Create a new key with this page, steps 1 to 10. In step 9, CI switches to
   the new subkey.
3. With only the new public key on `main`, [sign the archive
   again](#sign-an-archive-that-the-old-key-signed). Then release
   `mfruitos-keyring`. A system that
   installs it stops trusting the old key. Commit
   `packages/mfruitos-keyring/revoked/mfruitos-archive-revoked.asc` too, which
   stays out of the keyring.

Systems that miss that keyring update reject the archive from then on. Their
owners must install the new `mfruitos-keyring` by hand, after checking its
fingerprint against this page.

### Sign an archive that the old key signed

Each run that publishes first checks that a key we trust signed the archive on
`gh-pages`. After you revoke a key or take it out, that is no longer so: whoever
has the old key could have signed anything. So you say which state is good:

1. Find the ID of a `gh-pages` commit from before the key got out. The log of
   each workflow run that published has it ("gh-pages is now at …"). If
   `gh-pages` is at another commit now, put the good one back first:
   [When it refuses the published
   archive](../../build/archive/README.md#when-it-refuses-the-published-archive).
   If you know of no good commit, delete the branch and release every package
   again.
2. In the repository's Actions tab, run **Sign the archive again** on `main`
   with that full ID, and approve it. It signs that state with the new key, and
   stops if `gh-pages` is at any other commit.
