# Security rules for new code

[AGENTS.md](../AGENTS.md) has three security rules for new code. This page
says what each one means, how to keep it, what CI checks, and what CI cannot
see, so a reviewer has to.

| Rule | Name in the checks and in `exceptions.txt` |
|---|---|
| 1. Every new service runs as a normal user or in systemd's sandbox | `sandbox` |
| 2. Every privileged D-Bus method has a polkit check and a test | `polkit` |
| 3. No service listens on the network unless the user turns it on | `network` |

Run the checks before you push:

```sh
python3 -m pytest tests/test_security_rules.py tests/test_system.py
build/security/check-package.py build/out/*/*.deb   # after make packages
```

## 1. A service runs as a normal user, or in systemd's sandbox

A service that runs as root can do anything on the computer. If someone finds
a way into it, through a bad file, a bad message or a bug, they can do
anything too. A service that runs as its own user, or as root inside
systemd's sandbox, limits what such a person gets.

What counts as a service:

- a `.service` unit for the system manager (`/usr/lib/systemd/system/`);
- a drop-in that runs a command of ours in another package's service
  (`greetd.service.d/*.conf` with `ExecStart=`);
- a D-Bus system service file (`/usr/share/dbus-1/system-services/`).

Units for the systemd user manager (`/usr/lib/systemd/user/`) run as the
person logged in, so they keep this rule as they are.

The best choice is a user of its own, made by systemd when the service starts:

```ini
[Service]
ExecStart=/usr/libexec/mfruitos-example
DynamicUser=yes
StateDirectory=mfruitos-example
SocketBindDeny=any
```

A service that needs root gets the sandbox. CI requires these four settings.
Then open only what the service must change:

```ini
[Service]
ExecStart=/usr/libexec/mfruitos-example
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes
ReadWritePaths=/etc/example.conf /var/lib/mfruitos-example
SocketBindDeny=any
```

`ProtectSystem=full` is accepted where `strict` cannot work. Add more where
the service allows it: `ProtectKernelTunables=yes`, `ProtectKernelModules=yes`,
`ProtectControlGroups=yes`, `RestrictSUIDSGID=yes`, `CapabilityBoundingSet=`
with only the capabilities it needs. `systemd-analyze security <unit>` on a
Pi scores what is left open.

A D-Bus system service names its unit with `SystemdService=`, so that systemd
starts it, in the sandbox. Without one, D-Bus starts it itself, as the
`User=` of its file, with no sandbox, and that user must not be root.

**CI checks it:** `build/security/check-package.py` reads every package
`build/package.sh` builds, after lintian, in CI and in a release. A system
unit that runs as root without the four settings, a drop-in with a command
of its own, or a D-Bus system service file that has D-Bus start it as root
fails the build.

## 2. A privileged D-Bus method has a polkit check and a test

A method is privileged when its service is on the system bus and the method
changes something. Anyone logged in can call it, including a program the
person did not mean to run, so polkit decides who may.

1. Define the action in the service's polkit policy file
   (`platform/system/org.mfruitos.system1.policy`), named after the bus:
   `org.mfruitos.system1.set-timezone`.
2. In the interface file (`platform/dbus/`), name the actions the method may
   ask for, separated by spaces. A method that only reads says `none`:

   ```xml
   <method name="SetTime">
     <annotation name="org.mfruitos.Polkit.Action" value="org.mfruitos.system1.set-time"/>
     <arg name="time" type="x" direction="in"/>
   </method>
   ```

3. In the code, check the arguments, then ask polkit about the caller (its
   bus name) before changing anything. mfruitos-system does this with
   `system_authorize_async` (`platform/system/src/authority.c`).
4. Test it. `tests/test_system.py` reads the annotations and calls every
   method while polkit says no to everything: a method that names actions
   must be refused, having asked polkit for one of them, and the stand-ins
   for raspi-config, logind, timedated and systemd must see no change. A
   method that says `none` must not ask polkit. A new method needs its
   arguments in `ARGUMENTS`, and a new setting its value in `SET_VALUES`, or
   the test fails.

Methods on the session bus run as the person, with the person's rights, so
they need no polkit.

**CI checks it:** `tests/test_security_rules.py` finds every name a D-Bus
policy file lets a service own on the system bus, and every method of that
service's interfaces. Each method needs the annotation, each action must be
in a polkit policy file and in the service's code, and some test of the
service must read the annotations. `tests/test_system.py` then checks what
mfruitos-system does.

## 3. Nothing listens on the network unless the user turns it on

A Raspberry Pi sits on home and school networks. A program that listens
there can be reached by everyone else on the network, and by anyone who gets
into one of their devices. So mFruit OS listens on nothing until the person
turns something on, as Raspberry Pi OS does with SSH and VNC.

What counts: a TCP or UDP socket bound to an address other than the loopback
(`127.0.0.1`, `::1`). Unix sockets and D-Bus are local, and connecting out,
as the update check does, is not listening.

- A system service gets `SocketBindDeny=any`, which still lets it connect
  out, or `PrivateNetwork=yes`, if it needs no network at all.
  `RestrictAddressFamilies=` without `AF_INET` and `AF_INET6`, or
  `IPAddressDeny=any`, also count.
- A server, or a `.socket` unit on a port, is not enabled when its package is
  installed (`dh_installsystemd --no-enable`). Settings turns it on when the
  person asks, and says so on the screen.

**CI checks it:**

- `build/security/check-package.py`: a system service without one of those
  settings, or a network `.socket` unit that the package enables at install,
  fails the build.
- `tests/test_security_rules.py` searches the product code (`platform/`,
  `desktop/`, `applications/`, `hardware/`, `packages/`,
  `build/pi-gen-stage/`) for what opens a network socket: `AF_INET` in C,
  `QTcpServer` and `QUdpSocket` in Qt, `http.server` in Python, `nc -l` in
  shell scripts, and more. It cannot tell sending from listening, so code
  that only sends needs a line in `build/security/exceptions.txt`, with the
  owner's OK; the test then fails if that file ever calls `bind`, `listen` or
  `accept`.
- `tests/image/first-boot.sh` boots the image in a container twice and lists
  what listens after each boot: only Raspberry Pi OS's own `avahi-daemon` (it
  answers for `<hostname>.local`) and a DHCP client may. This runs in the
  **Image** workflow, so it also sees what a package we depend on starts.
  `tests/device/image-boot.sh` lists what listens on the Pi as well, since a
  container boots a little differently from the card.

## What CI cannot see

A reviewer checks these in the pull request:

- whether the sandbox fits what the service does, and whether `ReadWritePaths=`
  opens more than it must;
- whether a method annotated `none` really changes nothing: the test sees
  that it asks nobody, not what it does;
- a program in the person's session that listens through a library the
  search does not know. The image test sees only what starts at boot, not
  what starts when someone logs in;
- what a new dependency does once someone logs in.

## Exceptions

`build/security/exceptions.txt` lists what may break a rule, one line each:
the unit, drop-in, D-Bus file or code path, the rule, and why. A new line
needs the owner's OK in the pull request that adds it.
`tests/test_security_rules.py` fails on a line that names nothing in the
repository.

The services from before these rules (2026-12-27) are on the list:
`mfruitos-firstboot`, `-power-check`, `-cloud-init-done`, `-boot-to-desktop`,
`-update-check` and `mfruitos-system` run as root without the sandbox, and
the greeter's drop-ins run commands inside greetd and plymouth-quit. None of
them listens on the network. Sandboxing them is a task of its own: each line
goes when its service keeps the rules.
