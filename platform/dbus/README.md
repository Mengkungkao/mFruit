# platform/dbus

The D-Bus interfaces of mFruit OS's services. Each file describes one
interface in D-Bus's introspection format, with comments that say what each
method, property and signal does and which errors it gives. The file is the
interface: the service is built from it and serves exactly what it says,
and its tests check that the service on the bus matches the file.

| File | Service | Bus | Object |
|---|---|---|---|
| [`org.mfruitos.Core1.Apps.xml`](org.mfruitos.Core1.Apps.xml) | [`mfruitos-core`](../core/README.md) | session | `/org/mfruitos/Core1` |
| [`org.mfruitos.Core1.Settings.xml`](org.mfruitos.Core1.Settings.xml) | [`mfruitos-core`](../core/README.md) | session | `/org/mfruitos/Core1` |
| [`org.mfruitos.System1.Settings.xml`](org.mfruitos.System1.Settings.xml) | [`mfruitos-system`](../system/README.md) | system | `/org/mfruitos/System1` |
| [`org.mfruitos.System1.Power.xml`](org.mfruitos.System1.Power.xml) | [`mfruitos-system`](../system/README.md) | system | `/org/mfruitos/System1` |
| [`org.mfruitos.System1.Storage.xml`](org.mfruitos.System1.Storage.xml) | [`mfruitos-system`](../system/README.md) | system | `/org/mfruitos/System1` |
| [`org.mfruitos.System1.Passcode.xml`](org.mfruitos.System1.Passcode.xml) | [`mfruitos-system`](../system/README.md) | system | `/org/mfruitos/System1` |
| [`org.mfruitos.System1.People.xml`](org.mfruitos.System1.People.xml) | [`mfruitos-system`](../system/README.md) | system | `/org/mfruitos/System1` |
| [`org.mfruitos.Light1.Warnings.xml`](org.mfruitos.Light1.Warnings.xml) | [`mfruitos-light`](../system/README.md#the-light-of-the-whisplay-hat) | system | `/org/mfruitos/Light1` |
| [`org.mfruitos.Hardware1.Board.xml`](org.mfruitos.Hardware1.Board.xml) | [`mfruitos-hardware`](../hardware/README.md) | session | `/org/mfruitos/Hardware1` |
| [`org.mfruitos.Hardware1.Serial.xml`](org.mfruitos.Hardware1.Serial.xml) | [`mfruitos-hardware`](../hardware/README.md) | session | `/org/mfruitos/Hardware1` |

The packages install them in `/usr/share/dbus-1/interfaces/`, where other
programs and `gdbus-codegen` or `qdbusxml2cpp` can find them.

## Conventions

- Bus names end in a version, `org.mfruitos.Core1`: a change that breaks
  callers comes as `Core2`, beside the old one. Adding a method, a signal,
  or a key to an `a{sv}`, does not break callers, who ignore what they do
  not know.
- Interfaces are named `<bus name>.<Area>`: `org.mfruitos.Core1.Apps`.
- Methods, signals and properties are CamelCase; keys in an `a{sv}` are
  camelCase (`genericName`), as the QML that reads them names them.
- Errors are `<bus name>.Error.<Name>`, with a message a person can read.
  An error D-Bus already has a name for uses D-Bus's name: a wrong argument
  is `org.freedesktop.DBus.Error.InvalidArgs`, polkit saying no is
  `AccessDenied`, a password needed but not allowed to be asked for is
  `InteractiveAuthorizationRequired`. A password prompt the person put away
  is `org.mfruitos.System1.Error.Cancelled`, which an app answers with
  silence: they know.
- On the system bus, a method that changes something is behind a polkit
  action: the bus name in lower case, then what it does,
  `org.mfruitos.system1.set-timezone`. Every method of a system bus
  interface names the actions it may ask for in an annotation, separated by
  spaces, or `none` when it only reads and asks nobody:

  ```xml
  <method name="SetTime">
    <annotation name="org.mfruitos.Polkit.Action" value="org.mfruitos.system1.set-time"/>
  ```

  `tests/test_security_rules.py` checks that each method has one, that each
  action is in a polkit policy file and in the service's code, and the
  service's tests call each method while polkit says no (see
  [docs/security/rules.md](../../docs/security/rules.md)). A caller that
  can show a password prompt sets D-Bus's `ALLOW_INTERACTIVE_AUTHORIZATION`
  flag.
- A property that changes is announced with
  `org.freedesktop.DBus.Properties.PropertiesChanged`.
