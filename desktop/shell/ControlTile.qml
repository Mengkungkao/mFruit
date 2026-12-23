// A Control Centre switch for a value kept elsewhere (NetworkManager,
// BlueZ, GSettings, the notification server): it shows that value, and a
// tap asks for the other one. Until the source says it has changed, the
// tile shows what was asked for; if the source has not changed in three
// seconds (it refused), the tile goes back to what the source says.
//
//     ControlTile { glyph: "wifi"; on: Network.wifiEnabled; onRequested: wanted => Network.setWifiEnabled(wanted) }
import QtQuick
import MFruit

ControlCentreTile {
    id: tile

    // The value as its source says.
    property bool on: false
    // Waiting for the source to follow a tap, and what the tap asked for.
    property bool waiting: false
    property bool wanted: false

    signal requested(bool wanted)

    onToggled: {
        wanted = checked;
        waiting = true;
        settle.restart();
        requested(checked);
    }
    onOnChanged: {
        if (waiting && on === wanted) {
            waiting = false;
            settle.stop();
        }
    }

    // ControlCentreTile flips checked itself on a tap: this puts it back to
    // what it should show whenever that changes.
    Binding {
        target: tile
        property: "checked"
        value: tile.waiting ? tile.wanted : tile.on
    }

    Timer {
        id: settle

        interval: 3000
        onTriggered: tile.waiting = false
    }
}
