#!/usr/bin/env python3
"""Checks built packages against the security rules in docs/AGENTS.md, by
what their systemd units and D-Bus files say (docs/security/rules.md):

    build/security/check-package.py <package.deb> ...

build/package.sh runs it on every package it builds, after lintian.

Rule "sandbox": a service runs as a normal user or in systemd's sandbox.
Each system unit, a .service in /usr/lib/systemd/system, or a drop-in there
that gives a command to run, runs as a user other than root (User=,
DynamicUser=yes) or has NoNewPrivileges=yes, ProtectSystem=strict or full,
ProtectHome= and PrivateTmp=yes. A D-Bus system service file either names the
systemd unit that runs the service (SystemdService=), which is then checked,
or a user other than root.

Rule "network": no service listens on the network unless the user turns it
on. systemd keeps each system service off the network: PrivateNetwork=yes,
SocketBindDeny=any with no SocketBindAllow=, RestrictAddressFamilies= without
AF_INET and AF_INET6, or IPAddressDeny=any with nothing but localhost allowed.
A .socket unit that listens on a port is not enabled when the package is
installed.

Units for the systemd user manager run as the person logged in, and pass the
first rule as they are. build/security/exceptions.txt names what may break a
rule, and why. Exits 1 if anything else breaks one.
"""

import io
import re
import subprocess
import sys
import tarfile
from pathlib import Path

EXCEPTIONS = Path(__file__).with_name("exceptions.txt")
RULES = ("sandbox", "network", "polkit")

SYSTEM_UNITS = ("usr/lib/systemd/system/", "lib/systemd/system/", "etc/systemd/system/")
USER_UNITS = ("usr/lib/systemd/user/", "etc/systemd/user/")
DBUS_SYSTEM_SERVICES = ("usr/share/dbus-1/system-services/",)

TRUE = {"1", "yes", "true", "on"}
EXEC_KEYS = {"ExecStart", "ExecStartPre", "ExecStartPost", "ExecReload", "ExecStop", "ExecStopPost",
             "ExecCondition"}
LOCALHOST = {"localhost", "127.0.0.0/8", "127.0.0.1", "::1", "::1/128"}


def parse_unit(text):
    """A unit file as {section: {key: [values, in order]}}."""
    sections = {}
    section = None
    pending = ""
    for raw in text.splitlines():
        line = pending + raw.strip()
        pending = ""
        if line.endswith("\\"):
            pending = line[:-1] + " "
            continue
        if not line or line[0] in "#;":
            continue
        if line.startswith("[") and line.endswith("]"):
            section = sections.setdefault(line[1:-1], {})
        elif "=" in line and section is not None:
            key, value = line.split("=", 1)
            section.setdefault(key.strip(), []).append(value.strip())
    return sections


def assigned(values):
    """What a list setting holds: an empty assignment empties it."""
    held = []
    for value in values:
        held = [] if value == "" else held + value.split()
    return held


def last(section, key):
    values = section.get(key, [])
    return values[-1] if values else None


def runs_as_normal_user(service):
    user = last(service, "User")
    return (user not in (None, "", "root", "0")) or (last(service, "DynamicUser") or "").lower() in TRUE


def missing_sandbox(service):
    """The sandbox settings a service run as root lacks."""
    wanted = {
        "NoNewPrivileges=yes": (last(service, "NoNewPrivileges") or "").lower() in TRUE,
        "ProtectSystem=strict": (last(service, "ProtectSystem") or "").lower() in ("strict", "full"),
        "ProtectHome=yes": (last(service, "ProtectHome") or "").lower() in TRUE | {"read-only", "tmpfs"},
        "PrivateTmp=yes": (last(service, "PrivateTmp") or "").lower() in TRUE | {"disconnected"},
    }
    return [name for name, present in wanted.items() if not present]


def off_network(service):
    """Whether systemd keeps the service from listening on the network."""
    if (last(service, "PrivateNetwork") or "").lower() in TRUE:
        return True
    if "any" in assigned(service.get("SocketBindDeny", [])) and not assigned(service.get("SocketBindAllow", [])):
        return True
    families = assigned(service.get("RestrictAddressFamilies", []))
    if families:
        if families == ["none"]:
            return True
        if families[0].startswith("~"):
            denied = {families[0][1:], *families[1:]}
            if {"AF_INET", "AF_INET6"} <= denied:
                return True
        elif not {"AF_INET", "AF_INET6"} & set(families):
            return True
    if "any" in assigned(service.get("IPAddressDeny", [])):
        if set(assigned(service.get("IPAddressAllow", []))) <= LOCALHOST:
            return True
    return False


def network_listens(socket):
    """The addresses on the network a .socket unit listens on."""
    found = []
    for key in ("ListenStream", "ListenDatagram", "ListenSequentialPacket"):
        for value in assigned(socket.get(key, [])):
            if not value.startswith(("/", "@", "vsock:")):
                found.append(f"{key}={value}")
    return found


def enabled_at_install(unit, postinst):
    """Whether the package's postinst enables the unit, as dh_installsystemd
    does unless told --no-enable."""
    name = re.escape(unit)
    return re.search(rf"(deb-systemd-helper|systemctl)\b[^\n]*\benable\b[^\n]*['\"]?{name}\b", postinst) is not None


def read_deb(path):
    """{path in the package: text} for the files these rules look at, and the
    postinst."""
    tree = subprocess.run(["dpkg-deb", "--fsys-tarfile", str(path)], check=True, capture_output=True).stdout
    files = {}
    with tarfile.open(fileobj=io.BytesIO(tree)) as tar:
        for member in tar:
            name = member.name.removeprefix("./")
            if not member.isfile():
                continue
            if name.startswith(SYSTEM_UNITS + USER_UNITS + DBUS_SYSTEM_SERVICES):
                files[name] = tar.extractfile(member).read().decode("utf-8", "replace")
    control = subprocess.run(["dpkg-deb", "--ctrl-tarfile", str(path)], check=True, capture_output=True).stdout
    postinst = ""
    with tarfile.open(fileobj=io.BytesIO(control)) as tar:
        for member in tar:
            if member.name.removeprefix("./") == "postinst" and member.isfile():
                postinst = tar.extractfile(member).read().decode("utf-8", "replace")
    return files, postinst


def directly_in(path, folders):
    """Whether the file is in one of the folders, not in a folder below."""
    return any(path.startswith(f) and "/" not in path[len(f):] for f in folders)


def unit_key(path):
    """The name exceptions.txt uses: the unit file's name, or
    <unit>.d/<file> for a drop-in."""
    parts = path.split("/")
    return "/".join(parts[-2:]) if parts[-2].endswith(".d") else parts[-1]


def check_files(files, postinst=""):
    """The rules the files break, as (name, rule, why)."""
    problems = []
    system_units = {p.rsplit("/", 1)[-1] for p in files if directly_in(p, SYSTEM_UNITS)}
    for path, text in sorted(files.items()):
        key = unit_key(path)
        unit = parse_unit(text)
        if path.startswith(SYSTEM_UNITS):
            if directly_in(path, SYSTEM_UNITS) and path.endswith(".service"):
                service = unit.get("Service", {})
                if not runs_as_normal_user(service):
                    missing = missing_sandbox(service)
                    if missing:
                        problems.append((key, "sandbox", "runs as root without " + ", ".join(missing)))
                if not off_network(service):
                    problems.append((key, "network", "systemd does not keep it off the network "
                                     "(PrivateNetwork=yes or SocketBindDeny=any)"))
            elif ".service.d/" in path and path.endswith(".conf"):
                service = unit.get("Service", {})
                if any(v for k in EXEC_KEYS for v in service.get(k, [])):
                    problems.append((key, "sandbox", "runs a command of its own in another package's service"))
        if path.endswith(".socket") and path.startswith(SYSTEM_UNITS + USER_UNITS):
            listens = network_listens(unit.get("Socket", {}))
            if listens and enabled_at_install(key, postinst):
                problems.append((key, "network", "listens on the network (" + ", ".join(listens)
                                 + ") and is enabled when the package is installed"))
        if directly_in(path, DBUS_SYSTEM_SERVICES) and path.endswith(".service"):
            dbus = unit.get("D-BUS Service", {})
            systemd = last(dbus, "SystemdService")
            if systemd:
                if systemd not in system_units:
                    problems.append((key, "sandbox", f"has D-Bus start {systemd}, which is not in this package"))
            elif last(dbus, "User") in (None, "", "root", "0"):
                problems.append((key, "sandbox", "has D-Bus start it as root, outside systemd's sandbox"))
    return problems


def read_exceptions(path=EXCEPTIONS):
    """{(name, rule): why} from exceptions.txt."""
    found = {}
    for number, line in enumerate(path.read_text().splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        fields = line.split(None, 2)
        if len(fields) < 3 or fields[1] not in RULES:
            raise SystemExit(f"{path}:{number}: write <name> <{'|'.join(RULES)}> <why>")
        found[(fields[0], fields[1])] = fields[2]
    return found


def main(argv):
    if not argv:
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    exceptions = read_exceptions()
    count = 0
    for deb in argv:
        files, postinst = read_deb(deb)
        for key, rule, why in check_files(files, postinst):
            if (key, rule) in exceptions:
                print(f"{Path(deb).name}: {key}: excepted from rule {rule}: {exceptions[(key, rule)]}")
            else:
                print(f"{Path(deb).name}: {key}: breaks rule {rule}: {why}")
                count += 1
    if count:
        print(f"{count} problem(s). See docs/security/rules.md: fix them, or ask the owner for an "
              f"exception in build/security/exceptions.txt.")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
