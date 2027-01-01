# catalogue

The apps that `mfruit-app` can install by name. One file for each app, called
after its ID: `org.example.Clock.json`.

```json
{
  "url": "https://github.com/someone/clock/releases/download/v1.0/clock-1.0.mfruitapp",
  "sha256": "what sha256sum clock-1.0.mfruitapp prints"
}
```

**Making an app?** [The guide](../docs/apps/README.md) goes from nothing to here, and
`mfruit-app publish` fills this file in.

**To add an app or a new version,** open a pull request that adds or changes its
file. Its `.mfruitapp` file ([the format](../platform/apps/README.md)) stays at an
`https://` address of your own, such as a GitHub release, and has to stay there
unchanged. A change to the app needs a new version number.

CI fetches the app and checks it; it does not run it. Once the pull request is
merged and the catalogue is published, `mfruit-app available` lists the app.

**To take an app out,** remove its file. Who has it installed keeps it.

Apps are not in a sandbox. Before a pull request is merged, someone should look at
what the app does, and whether its permissions and network ports say so.
