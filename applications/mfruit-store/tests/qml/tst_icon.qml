// An app's icon while its picture is on the way, as when mFruit Store opens:
// it is read on another thread, and comes a moment after the row.
import QtQuick
import QtTest
import MFruit

Item {
    id: root

    width: 400
    height: 300

    Component {
        id: appIcon

        AppIcon {
            // Whether there was a letter, and how often one came or went.
            property bool letterAtFirst: false
            property int changes: 0

            onShowsLetterChanged: changes++
            Component.onCompleted: {
                letterAtFirst = showsLetter;
                changes = 0;
            }
        }
    }

    TestCase {
        name: "Icon"
        when: windowShown

        function init() {
            testStore.setCatalogue(true, true);
        }

        function make(source) {
            return createTemporaryObject(appIcon, root, { source: source, name: "VLC", size: 56 });
        }

        // A letter that turns into a picture would flicker, in every row.
        function test_no_letter_while_the_picture_is_on_the_way() {
            const icon = make(testStore.icon());
            verify(!icon.showsPicture);
            verify(!icon.letterAtFirst);
            tryVerify(() => icon.showsPicture);
            verify(!icon.showsLetter);
            compare(icon.changes, 0);
        }

        function test_a_letter_when_the_picture_cannot_be_read() {
            const icon = make("image://mfruitfile//nonexistent/vlc.png");
            verify(!icon.letterAtFirst);
            tryVerify(() => icon.showsLetter);
            verify(!icon.showsPicture);
            compare(findChild(icon, "letter").text, "V");
        }

        function test_a_letter_at_once_without_a_picture() {
            const icon = make("");
            verify(icon.letterAtFirst);
            verify(findChild(icon, "letter").visible);
        }
    }
}
