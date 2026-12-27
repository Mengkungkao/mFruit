// The left edge of a page of a stack, on a touch screen: a swipe from it
// moves the page out with the finger, and lets go of it or brings it back.
//
//     StackPage { id: page; BackSwipe { target: page; onBack: navigator.back() } }
import QtQuick
import MFruit

Item {
    id: edge

    required property StackPage target

    signal back()

    width: Theme.space.lg
    height: parent.height
    z: 2

    DragHandler {
        target: null
        yAxis.enabled: false
        acceptedDevices: PointerDevice.TouchScreen
        grabPermissions: PointerHandler.CanTakeOverFromAnything
        onActiveChanged: {
            edge.target.dragging = active;
            if (active)
                return;
            if (edge.target.slide > edge.target.width / 3 || centroid.velocity.x > 500)
                edge.back();
            else
                edge.target.slide = 0;
        }
        // In the window's coordinates: the strip moves with the page.
        onCentroidChanged: {
            if (active)
                edge.target.slide = Math.max(0, centroid.scenePosition.x - centroid.scenePressPosition.x);
        }
    }
}
