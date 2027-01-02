// The picture chooser on the Appearance page, in windows of the sizes there
// are: everything in it is in the window, and a picture is one tap away.
// The folders are mockLook's (tst_qml.cpp).
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 480
    height: 608

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "PictureChooser"
        when: windowShown

        property SettingsView view: null
        property var page: null
        property var chooser: null

        function find(name, parent) {
            const found = findChild(parent ?? chooser, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function inWindow(item, name) {
            const at = item.mapToItem(root, 0, 0);
            verify(at.x >= 0 && at.y >= 0 && at.x + item.width <= root.width + 0.5
                   && at.y + item.height <= root.height + 0.5,
                   name + " is at " + at.x + "," + at.y + ", " + item.width + " by " + item.height);
        }

        function open(width, height) {
            root.width = width;
            root.height = height;
            view = createTemporaryObject(settings, root, { startPath: "appearance" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            page = view.topPage;
            page.openChooser();
            chooser = page.chooser;
            tryCompare(chooser.panel, "y", chooser.height - chooser.panel.height);
            tryVerify(() => find("pictures").count > 0);
            wait(50);
        }

        function init() {
            Theme.reduceMotion = true;
            mockLook.reset();
            mockLook.makeAlbum();
            root.Window.window.requestActivate();
        }

        function cleanup() {
            Theme.reduceMotion = false;
            Theme.textScale = 1;
        }

        function test_it_fits_data() {
            return [
                { tag: "upright", width: 480, height: 608, columns: 3 },
                { tag: "lying", width: 640, height: 448, columns: 4 },
                // With the on-screen keyboard.
                { tag: "low", width: 480, height: 380, columns: 3 },
                { tag: "narrow", width: 360, height: 500, columns: 2 },
                { tag: "wide", width: 1200, height: 800, columns: 4 }
            ];
        }

        function test_it_fits(data) {
            open(data.width, data.height);
            const grid = find("pictures");
            compare(grid.columns, data.columns);
            inWindow(grid, "the grid");
            inWindow(chooser.panel, "the sheet");
            inWindow(find("place-Pictures"), "the first place");
            // The first picture is all there.
            inWindow(grid.currentItem, "the first picture");
            // The last one can be scrolled to.
            grid.positionViewAtEnd();
            inWindow(grid.itemAtIndex(grid.count - 1), "the last picture");
        }

        function test_large_text() {
            Theme.textScale = 1.5;
            open(480, 608);
            inWindow(find("pictures").currentItem, "the first picture");
            const label = find("place-Pictures");
            inWindow(label, "the first place");
        }

        function test_a_folder_and_back() {
            open(480, 608);
            compare(chooser.folder.name, "Pictures");
            verify(find("place-Pictures").current);
            mouseClick(find("entry-Holiday"));
            tryCompare(find("folderName"), "text", "Holiday");
            verify(find("folderAbove").visible);
            inWindow(find("folderAbove"), "the way back");
            verify(find("place-Pictures").current);
            tryVerify(() => find("pictures").count === 2);
            mouseClick(find("folderAbove"));
            tryCompare(chooser.folder, "name", "Pictures");
            verify(!find("folderAbove").visible);
            // Another place.
            mouseClick(find("place-Home"));
            tryCompare(chooser.folder, "name", "Home");
            verify(find("noPictures").visible);
            verify(find("place-Home").current);
            mouseClick(find("place-Pictures"));
            tryVerify(() => find("pictures").count > 2);
        }

        function test_a_tap_chooses() {
            open(640, 448);
            mouseClick(find("entry-Holiday"));
            tryVerify(() => findChild(chooser, "entry-beach.png") !== null);
            mouseClick(find("entry-beach.png"));
            compare(chooser.selectedFile, mockLook.picture("Holiday/beach.png"));
            tryVerify(() => !chooser.visible);
            tryVerify(() => mockLook.copies().length === 1);
            // The next time it is where it was left.
            tryCompare(view.appearance, "busy", false);
            page.openChooser();
            tryVerify(() => chooser.visible);
            compare(chooser.folder.name, "Holiday");
        }

        function test_with_the_keyboard() {
            open(480, 608);
            const grid = find("pictures");
            verify(grid.activeFocus);
            // At the first picture, after the folder.
            compare(grid.currentIndex, 1);
            keyClick(Qt.Key_Left);
            compare(grid.currentIndex, 0);
            verify(grid.byKeyboard);
            keyClick(Qt.Key_Return);
            tryCompare(chooser.folder, "name", "Holiday");
            compare(grid.currentIndex, 0);
            keyClick(Qt.Key_Backspace);
            tryCompare(chooser.folder, "name", "Pictures");
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Return);
            tryVerify(() => !chooser.visible);
            verify(chooser.selectedFile.toString() !== "");
        }

        function test_leaving() {
            open(480, 608);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !chooser.visible);
            compare(mockLook.copies().length, 0);
            verify(findChild(view, "choosePicture").activeFocus);
            page.openChooser();
            tryVerify(() => chooser.visible);
            // And it goes with the page.
            view.destroy();
            wait(50);
        }
    }
}
