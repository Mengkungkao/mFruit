// The window of GPIO & Sensors. mfruit-gpio (src/main.cpp) loads it, with its
// Bench and with the page to open from its command line.
import QtQuick
import MFruit

Window {
    id: window

    required property Bench bench
    property string startPage: ""

    // It was started again, with a page.
    function openPage(page: string): void {
        if (page === "pins" || page === "sensors")
            view.page = page;
    }

    width: 860
    height: 740
    minimumWidth: 360
    minimumHeight: 420
    title: "GPIO & Sensors"
    color: Theme.color.groupedBackground
    // I2C may have been turned on in Settings meanwhile.
    onActiveChanged: {
        if (active)
            bench.refresh();
    }
    Component.onCompleted: openPage(startPage)

    GpioView {
        id: view
        objectName: "gpioView"

        anchors.fill: parent
        focus: true
        bench: window.bench
        windowShown: window.visible && window.visibility !== Window.Minimized
    }
}
