// The header, and beside it the pin that is chosen; in a narrow window, under
// it.
import QtQuick
import MFruit

FocusScope {
    id: page

    required property Bench bench
    readonly property bool wide: width >= 700

    Flickable {
        id: flick
        objectName: "pinsFlick"

        // The pin's title at the top of a narrow window.
        function showDetail() {
            if (page.wide)
                return;
            // It is as high as this pin's page, not as the one before.
            detail.forceLayout();
            contentY = Math.max(0, Math.min(detail.y - Theme.space.sm, contentHeight - height));
        }

        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(header.y + header.height, detail.y + detail.height) + Theme.space.lg
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Behavior on contentY {
            enabled: !flick.moving && !flick.dragging && !Theme.reduceMotion

            Spring {
                preset: Theme.motion.smooth
            }
        }

        HeaderView {
            id: header
            objectName: "header"

            x: page.wide ? Theme.space.lg : (parent.width - width) / 2
            width: Math.min(page.wide ? 330 : 400, page.width - 2 * Theme.space.margin)
            focus: true
            bench: page.bench
            onPicked: Qt.callLater(flick.showDetail)
        }

        Label {
            objectName: "choosePin"

            x: detail.x
            y: page.wide ? 200 : detail.y
            width: detail.width
            visible: page.bench.selected === 0
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: Theme.color.secondaryLabel
            text: "Choose a pin to use it."
        }

        PinDetail {
            id: detail
            objectName: "pinDetail"

            x: page.wide ? header.x + header.width + Theme.space.xl : Theme.space.margin
            y: page.wide ? 0 : header.height + Theme.space.xl
            width: page.width - x - (page.wide ? Theme.space.lg : Theme.space.margin)
            visible: page.bench.selected > 0
            bench: page.bench
        }
    }
}
