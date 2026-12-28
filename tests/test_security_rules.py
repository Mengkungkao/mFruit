"""The security rules of docs/AGENTS.md (docs/security/rules.md).

1. sandbox: every new service runs as a normal user or in systemd's sandbox.
   build/security/check-package.py checks the built packages (build/package.sh
   runs it); the tests here check the checker, on units made up for them.
2. polkit: every privileged D-Bus method has a polkit check and a test. Each
   method of a system bus interface names its polkit actions in an
   annotation; each action is in a polkit policy file and in the service's
   code; and a test of the service reads the annotations, to call every
   method while polkit says no (test_system.py does for mfruitos-system).
3. network: no service listens on the network unless the user turns it on.
   check-package.py checks the units; here, the product code is searched for
   what opens a listening network socket.

build/security/exceptions.txt lists what may break a rule, and why.
"""

import importlib.util
import re
import subprocess
import textwrap
import xml.etree.ElementTree as ElementTree
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
CHECKER_PATH = REPO / "build" / "security" / "check-package.py"
POLKIT_ANNOTATION = "org.mfruitos.Polkit.Action"

spec = importlib.util.spec_from_file_location("check_package", CHECKER_PATH)
checker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


def tracked(*patterns):
    """The files git has, outside the pi-gen submodule and the tests."""
    try:
        names = subprocess.run(["git", "ls-files", "-z", "--", *patterns], cwd=REPO, check=True,
                               capture_output=True, text=True).stdout.split("\0")
    except (OSError, subprocess.CalledProcessError) as error:
        pytest.skip(f"needs a git checkout: {error}")
    return [REPO / n for n in names if n and not n.startswith(("build/pi-gen/", "tests/")) and "/tests/" not in n]


@pytest.fixture(scope="module")
def exceptions():
    return checker.read_exceptions()


# 1 and 3: the package checker ------------------------------------------------------

SYSTEM = "usr/lib/systemd/system/"
SANDBOX = """
    NoNewPrivileges=yes
    ProtectSystem=strict
    ProtectHome=yes
    PrivateTmp=yes
    """


def service(body):
    return textwrap.dedent("[Unit]\nDescription=test\n\n[Service]\nExecStart=/usr/bin/true\n") + textwrap.dedent(body)


def problems(files, postinst=""):
    return [(name, rule) for name, rule, _ in checker.check_files(files, postinst)]


def test_a_root_service_needs_the_sandbox_and_the_network_kept_out():
    assert problems({SYSTEM + "a.service": service("")}) == [("a.service", "sandbox"), ("a.service", "network")]
    found = checker.check_files({SYSTEM + "a.service": service("ProtectHome=read-only\n")})
    assert "NoNewPrivileges=yes, ProtectSystem=strict, PrivateTmp=yes" in found[0][2]


@pytest.mark.parametrize("body", [
    SANDBOX + "PrivateNetwork=yes\n",
    SANDBOX.replace("strict", "full") + "SocketBindDeny=any\n",
    "User=mfruitos-thing\nSocketBindDeny=any\n",
    "DynamicUser=yes\nRestrictAddressFamilies=AF_UNIX\n",
    "User=nobody\nRestrictAddressFamilies=~AF_INET AF_INET6\n",
    "User=nobody\nRestrictAddressFamilies=~AF_INET\nRestrictAddressFamilies=AF_INET6\n",
    "User=nobody\nIPAddressDeny=any\nIPAddressAllow=localhost\n",
    "User=nobody\nRestrictAddressFamilies=none\n",
])
def test_a_service_that_keeps_the_rules(body):
    assert problems({SYSTEM + "a.service": service(body)}) == []


@pytest.mark.parametrize("body, rule", [
    ("User=root\nPrivateNetwork=yes\n", "sandbox"),
    ("User=0\nPrivateNetwork=yes\n", "sandbox"),
    (SANDBOX.replace("PrivateTmp=yes", "PrivateTmp=no") + "PrivateNetwork=yes\n", "sandbox"),
    (SANDBOX.replace("strict", "yes") + "PrivateNetwork=yes\n", "sandbox"),
    (SANDBOX + "PrivateNetwork=yes\nNoNewPrivileges=no\n", "sandbox"),
    ("User=nobody\n", "network"),
    ("User=nobody\nSocketBindDeny=any\nSocketBindAllow=8080\n", "network"),
    ("User=nobody\nRestrictAddressFamilies=AF_UNIX AF_INET\n", "network"),
    ("User=nobody\nRestrictAddressFamilies=~AF_INET\n", "network"),
    ("User=nobody\nRestrictAddressFamilies=AF_UNIX\nRestrictAddressFamilies=\n", "network"),
    ("User=nobody\nIPAddressDeny=any\nIPAddressAllow=192.168.0.0/16\n", "network"),
    ("User=nobody\nPrivateNetwork=yes\nPrivateNetwork=no\n", "network"),
])
def test_a_service_that_breaks_a_rule(body, rule):
    assert problems({SYSTEM + "a.service": service(body)}) == [("a.service", rule)]


def test_units_of_the_user_manager_run_as_the_person():
    assert problems({"usr/lib/systemd/user/a.service": service("")}) == []


def test_a_drop_in_that_runs_a_command_of_its_own():
    dropin = SYSTEM + "greetd.service.d/mfruitos.conf"
    assert problems({dropin: "[Service]\nExecStart=\nExecStart=/usr/libexec/x\n"}) == [
        ("greetd.service.d/mfruitos.conf", "sandbox")]
    assert problems({dropin: "[Unit]\nAfter=x.service\n[Service]\nExecStart=\n"}) == []


ENABLE = "if deb-systemd-helper --quiet was-enabled 'a.socket'; then\n\tdeb-systemd-helper enable 'a.socket' >/dev/null || true\nfi\n"
UPDATE = "deb-systemd-helper update-state 'a.socket' >/dev/null || true\n"


@pytest.mark.parametrize("listen, postinst, broken", [
    ("ListenStream=8080", ENABLE, True),
    ("ListenDatagram=0.0.0.0:5353", ENABLE, True),
    ("ListenStream=[::]:22", ENABLE, True),
    ("ListenStream=8080", UPDATE, False),  # dh_installsystemd --no-enable
    ("ListenStream=8080", "", False),
    ("ListenStream=/run/a.socket", ENABLE, False),
    ("ListenStream=@a", ENABLE, False),
])
def test_a_socket_on_the_network_is_not_enabled_at_install(listen, postinst, broken):
    files = {SYSTEM + "a.socket": f"[Socket]\n{listen}\n\n[Install]\nWantedBy=sockets.target\n"}
    assert problems(files, postinst) == ([("a.socket", "network")] if broken else [])


@pytest.mark.parametrize("text, broken", [
    ("Name=org.example.A\nExec=/usr/libexec/a\nUser=root\nSystemdService=a.service\n", False),
    ("Name=org.example.A\nExec=/usr/libexec/a\nUser=root\nSystemdService=other.service\n", True),
    ("Name=org.example.A\nExec=/usr/libexec/a\nUser=root\n", True),
    ("Name=org.example.A\nExec=/usr/libexec/a\n", True),
    ("Name=org.example.A\nExec=/usr/libexec/a\nUser=messagebus\n", False),
])
def test_a_dbus_system_service_runs_in_its_unit_or_not_as_root(text, broken):
    files = {SYSTEM + "a.service": service("User=nobody\nPrivateNetwork=yes\n"),
             "usr/share/dbus-1/system-services/org.example.A.service": "[D-BUS Service]\n" + text}
    assert problems(files) == ([("org.example.A.service", "sandbox")] if broken else [])


def make_deb(folder, files, postinst=""):
    root = folder / "root"
    for path, text in files.items():
        target = root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text)
    (root / "DEBIAN").mkdir(parents=True)
    (root / "DEBIAN" / "control").write_text("Package: mfruitos-test\nVersion: 1\nArchitecture: all\n"
                                             "Maintainer: Test <test@example.org>\nDescription: test\n")
    if postinst:
        (root / "DEBIAN" / "postinst").write_text("#!/bin/sh\n" + postinst)
        (root / "DEBIAN" / "postinst").chmod(0o755)
    deb = folder / "mfruitos-test_1_all.deb"
    subprocess.run(["dpkg-deb", "--root-owner-group", "--build", str(root), str(deb)], check=True,
                   capture_output=True)
    return deb


def run_checker(*debs):
    return subprocess.run([str(CHECKER_PATH), *map(str, debs)], capture_output=True, text=True)


@pytest.mark.skipif(subprocess.run(["which", "dpkg-deb"], capture_output=True).returncode != 0,
                    reason="needs dpkg-deb")
def test_the_checker_reads_packages(tmp_path):
    bad = make_deb(tmp_path / "bad", {SYSTEM + "mfruitos-new.service": service(""),
                                      SYSTEM + "a.socket": "[Socket]\nListenStream=80\n[Install]\nWantedBy=x\n"},
                   ENABLE)
    result = run_checker(bad)
    assert result.returncode == 1
    assert "mfruitos-new.service: breaks rule sandbox: runs as root without NoNewPrivileges=yes" in result.stdout
    assert "mfruitos-new.service: breaks rule network" in result.stdout
    assert "a.socket: breaks rule network: listens on the network (ListenStream=80)" in result.stdout
    assert "3 problem(s)" in result.stdout

    good = make_deb(tmp_path / "good", {SYSTEM + "mfruitos-new.service": service(SANDBOX + "PrivateNetwork=yes\n"),
                                        "usr/lib/systemd/user/b.service": service("")})
    assert run_checker(good).returncode == 0

    # Those from before the rules are excepted.
    old = make_deb(tmp_path / "old", {SYSTEM + "mfruitos-firstboot.service": service("")})
    result = run_checker(old)
    assert result.returncode == 0, result.stdout
    assert "mfruitos-firstboot.service: excepted from rule sandbox" in result.stdout


def test_every_exception_names_something_in_the_repository(exceptions):
    files = [str(path.relative_to(REPO)) for path in tracked()]
    for name, rule in exceptions:
        assert any(f == name or f.endswith("/" + name) for f in files), (name, rule)


def test_exceptions_file_refuses_a_rule_it_does_not_know(tmp_path):
    path = tmp_path / "exceptions.txt"
    path.write_text("a.service root because\n")
    with pytest.raises(SystemExit):
        checker.read_exceptions(path)


def test_the_package_build_runs_the_checker():
    assert '"$top/build/security/check-package.py" "$out"/*.deb' in (REPO / "build" / "package.sh").read_text()


# 2: polkit ----------------------------------------------------------------------------

def system_bus_services():
    """{bus name: the folder of the service} for each name that a D-Bus
    policy file lets a service own on the system bus."""
    found = {}
    for path in tracked("*.conf"):
        text = path.read_text(errors="replace")
        if "<busconfig" not in text:
            continue
        for element in ElementTree.fromstring(text).iter("allow"):
            if element.get("own"):
                found[element.get("own")] = path.parent
    return found


def system_bus_methods():
    """(interface file, interface, method, the annotation's value or None)."""
    names = system_bus_services()
    found = []
    for path in tracked("*.xml"):
        text = path.read_text(errors="replace")
        if "<interface" not in text or "<node" not in text:
            continue
        for interface in ElementTree.fromstring(text).iter("interface"):
            name = interface.get("name", "")
            if not any(name.startswith(bus + ".") for bus in names):
                continue
            for method in interface.iter("method"):
                values = [a.get("value") for a in method.findall("annotation") if a.get("name") == POLKIT_ANNOTATION]
                found.append((path, name, method.get("name"), values[0] if len(values) == 1 else None))
    return found


def polkit_actions():
    actions = set()
    for path in tracked("*.policy"):
        actions |= {a.get("id") for a in ElementTree.parse(path).getroot().iter("action")}
    return actions


def string_literals(folder):
    """The string literals of a service's C and C++ code, with simple string
    macros put in and literals side by side joined, as the compiler does."""
    code = "\n".join(path.read_text(errors="replace") for path in sorted(folder.rglob("*"))
                     if path.suffix in (".c", ".h", ".cpp", ".hpp", ".cc") and "tests" not in path.parts)
    macros = dict(re.findall(r'^#define\s+(\w+)\s+("(?:[^"\\]|\\.)*")\s*$', code, re.M))
    for _ in range(3):
        for name, value in macros.items():
            code = re.sub(rf"\b{name}\b(?=\s*[\"),;])", value, code)
    while re.search(r'"\s+"', code):
        code = re.sub(r'"\s+"', "", code)
    return set(re.findall(r'"((?:[^"\\]|\\.)*)"', code))


def test_the_system_bus_services_are_found():
    services = system_bus_services()
    assert services["org.mfruitos.System1"] == REPO / "platform" / "system"
    assert {(i, m) for _, i, m, _ in system_bus_methods()} >= {
        ("org.mfruitos.System1.Settings", "Set"), ("org.mfruitos.System1.Power", "Reboot")}


def test_every_system_bus_method_names_its_polkit_actions():
    missing = [f"{path.name}: {interface}.{method}" for path, interface, method, value in system_bus_methods()
               if value is None]
    assert missing == [], f"each needs one <annotation name=\"{POLKIT_ANNOTATION}\" value=\"...\"/>"


def test_every_named_action_is_in_a_policy_file_and_in_the_code():
    actions = polkit_actions()
    services = system_bus_services()
    for path, interface, method, value in system_bus_methods():
        if value in (None, "none"):
            continue
        bus = next(b for b in services if interface.startswith(b + "."))
        literals = string_literals(services[bus])
        for action in value.split():
            assert action in actions, f"{interface}.{method}: no polkit policy file defines {action}"
            assert action in literals, f"{interface}.{method}: {services[bus]} never asks polkit for {action}"


def test_every_system_bus_service_has_a_test_that_calls_each_method():
    tests = [path for path in REPO.glob("tests/test_*.py") if path.name != Path(__file__).name]
    for bus, folder in system_bus_services().items():
        tests_here = tests + sorted((folder / "tests").glob("*")) if (folder / "tests").is_dir() else tests
        assert any(bus in path.read_text(errors="replace") and POLKIT_ANNOTATION in path.read_text(errors="replace")
                   for path in tests_here if path.is_file()), \
            f"no test of {bus} reads the {POLKIT_ANNOTATION} annotations to call each method while polkit says no"


def test_polkit_checks_catch_a_method_without_an_action(tmp_path):
    """The check itself: an annotation naming an action the code never asks for."""
    (tmp_path / "a.c").write_text('#define ACTION "org.example.a."\nask (ACTION "change");\nask ("org.example.b");\n')
    literals = string_literals(tmp_path)
    assert "org.example.a.change" in literals and "org.example.b" in literals
    assert "org.example.a.other" not in literals


# 3: nothing listens on the network -----------------------------------------------------

LISTENERS = {
    "c": [r"\bAF_INET6?\b", r"\bsockaddr_in6?\b", r"\bg_socket_listener_add_(?:any_)?inet_port\b",
          r"\bg_socket_listener_add_address\b", r"\bsoup_server_listen", r"\bQTcpServer\b", r"\bQSslServer\b",
          r"\bQUdpSocket\b", r"\bQWebSocketServer\b", r"\bQHttpServer\b"],
    "qml": [r"\bWebSocketServer\b"],
    "python": [r"\bsocketserver\b", r"\bhttp\.server\b", r"\.bind\(\s*\(", r"\bstart_server\(",
               r"\bcreate_datagram_endpoint\(", r"\bAF_INET6?\b"],
    "shell": [r"\bnc\b[^\n]*\s-[a-z]*l", r"\bsocat\b[^\n]*LISTEN", r"\bhttp\.server\b"],
}
PRODUCT = ("platform/", "desktop/", "applications/", "hardware/", "packages/", "build/pi-gen-stage/")


def language(path, text):
    if path.suffix in (".c", ".h", ".cpp", ".hpp", ".cc"):
        return "c"
    if path.suffix in (".qml", ".js"):
        return "qml"
    first = text.split("\n", 1)[0]
    if path.suffix == ".py" or (first.startswith("#!") and "python" in first):
        return "python"
    if path.suffix in (".sh", ".bash") or (first.startswith("#!") and re.search(r"\b(sh|bash|dash)\b", first)):
        return "shell"
    return None


def listening_code(paths):
    found = []
    for path in paths:
        try:
            text = path.read_text()
        except (UnicodeDecodeError, IsADirectoryError, FileNotFoundError):
            continue
        kind = language(path, text)
        for number, line in enumerate(text.splitlines(), 1):
            if any(re.search(pattern, line) for pattern in LISTENERS.get(kind, [])):
                found.append((path, number, line.strip()))
    return found


def test_no_product_code_listens_on_the_network(exceptions):
    paths = [p for p in tracked(*PRODUCT) if p.suffix != ".md" and p.name != "changelog"]
    assert len(paths) > 100
    found = [f"{path.relative_to(REPO)}:{number}: {line}" for path, number, line in listening_code(paths)
             if (str(path.relative_to(REPO)), "network") not in exceptions]
    assert found == [], ("code that may listen on the network: keep it off until the person turns it on, and ask "
                         "the owner for a line in build/security/exceptions.txt")


# What a program calls to be reached from the network, in C: an excepted file
# may send, and stays away from these.
ACCEPTS = re.compile(r"\b(?:bind|bindresvport|listen|accept|accept4)\s*\(")


def accepting_code(text):
    code = re.sub(r"/\*.*?\*/", lambda comment: "\n" * comment.group().count("\n"), text, flags=re.S)
    return [f"{number}: {line.strip()}" for number, line in enumerate(code.splitlines(), 1)
            if ACCEPTS.search(line.split("//")[0])]


def test_code_excepted_from_the_network_rule_never_listens(exceptions):
    files = [name for name, rule in exceptions if rule == "network" and "/" in name and (REPO / name).suffix]
    assert "platform/system/src/wifi.c" in files
    for name in files:
        # The check knows C only: another language needs one of its own.
        assert language(REPO / name, "") == "c", name
        assert accepting_code((REPO / name).read_text()) == [], \
            f"{name} is excepted because it only sends: the owner did not approve code that listens"


def test_the_check_for_listening_finds_it():
    sends = "/* It never calls listen () or\n * bind (). */\nsendto (fd, &request, 8, 0, to, 16); // no accept ()\n"
    assert accepting_code(sends) == []
    for call in ("bind (fd, to, 16);", "listen(fd, 5);", "int c = accept (fd, NULL, NULL);",
                 "accept4 (fd, NULL, NULL, SOCK_CLOEXEC);", "if (bind(fd, to, 16) < 0)"):
        assert accepting_code(sends + call + "\n") == [f"4: {call}"], call


@pytest.mark.parametrize("name, text", [
    ("server.c", "int s = socket (AF_INET, SOCK_STREAM, 0);\n"),
    ("server.cpp", "QTcpServer server;\nserver.listen(QHostAddress::Any, 8080);\n"),
    ("server.c", "g_socket_listener_add_inet_port (listener, 8080, NULL, &error);\n"),
    ("server.py", "import http.server\n"),
    ("server.py", "sock.bind((\"\", 8080))\n"),
    ("serve", "#!/bin/sh\nnc -lk 8080\n"),
    ("serve", "#!/bin/bash\nsocat TCP-LISTEN:8080 -\n"),
    ("Server.qml", "WebSocketServer { listen: true }\n"),
])
def test_listening_code_is_found(tmp_path, name, text):
    path = tmp_path / name
    path.write_text(text)
    assert len(listening_code([path])) == 1


@pytest.mark.parametrize("name, text", [
    ("client.cpp", "void PackageKitTransaction::listen(const QString &path)\n"),
    ("local.c", "g_socket_listener_add_socket (listener, unix_socket, NULL, &error);\n"),
    ("local.py", "sock.bind(\"/run/a.socket\")\n"),
    ("script", "#!/bin/sh\necho listen\n"),
])
def test_other_code_is_not(tmp_path, name, text):
    path = tmp_path / name
    path.write_text(text)
    assert listening_code([path]) == []
