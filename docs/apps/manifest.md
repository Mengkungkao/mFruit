# manifest.json, field by field

At the top of each app. All fields have to be there but `description`, and no others.
The rules for programs are in the [schema](../../platform/api/manifest.schema.json).

| Field | What |
|---|---|
| `id` | The app's name for the system, such as `org.example.Clock`: three or more parts of letters, digits and `_`, each beginning with a letter. It never changes. |
| `name` | What people see. At most 40 characters. |
| `description` | One line about it. At most 160 characters. |
| `version` | Two or three numbers: `1.0` or `1.0.2`. Each new file needs a higher one. |
| `category` | Where it is in mFruit Store: one of those below. |
| `entrypoint` | The file to start, such as `main.py`. It has to be one that may be run (`chmod +x main.py`) and, if it is a script, say with what in its first line: `#!/usr/bin/python3`. |
| `icon` | Its picture: a square SVG or PNG file, of 64 KB at most to be seen in mFruit Store. |
| `permissions` | What the app uses: any of those below, or `[]`. |
| `minimum_os_version` | The oldest mFruit OS it runs on: `VERSION_ID` in `/etc/os-release`, now `0.1`. |
| `supported_editions` | `desktop`, `touch` or both: the mFruit OS for a monitor, and that for a small touch screen. |
| `supported_boards` | The boards it was tried on, by the names of the folders in [hardware/profiles](../../hardware/profiles): `raspberry-pi-4`. |
| `network_ports` | Every port on which it accepts connections, or `[]`. |

**Categories:** `games`, `graphics`, `internet`, `media`, `office`, `coding`, `science`,
`education`, `utilities`, `system`.

**Permissions:**

| Permission | The app uses |
|---|---|
| `network` | the internet or the network at home |
| `bluetooth` | Bluetooth |
| `camera` | the camera |
| `microphone` | the microphone |
| `gpio` | the Raspberry Pi's pins. A HAT uses some of them: an app that drives one of those can damage the HAT |
| `usb-serial` | boards and devices on USB |
| `files` | the person's own files |

They are shown before the app is installed. **Nothing stops an app from using more:** it
is not in a sandbox.

**Ports:** an app that a phone or another computer can connect to says where, and has
`network` in its permissions:

```json
"permissions": ["network"],
"network_ports": [{"port": 8080, "protocol": "tcp"}]
```

Ports below 1024 are not for apps. A port that only the app itself connects to should
be opened on `127.0.0.1`, where nobody else can reach it; name it all the same.

## What the app is told

| Variable | What |
|---|---|
| `MFRUIT_APP_ID`, `MFRUIT_APP_VERSION` | from the manifest |
| `MFRUIT_APP_DIR` | the folder with the app's files. Write nothing there |
| `MFRUIT_APP_DATA` | the folder for its data, which stays when it is updated |
