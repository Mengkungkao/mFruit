// The wallpaper: the gradient into the accent, a picture over all of it,
// what shows while another loads and when one cannot be read; and the names
// that are written on it. tst_qml.cpp makes the pictures.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: root

    width: 160
    height: 200

    Wallpaper {
        id: wallpaper

        width: 160
        height: 100
        picture: ""
        ownPicture: false
        pictureSize: Qt.size(160, 100)
    }

    HomeLabel {
        id: label

        y: 120
        width: 160
        text: "Alder"
    }

    TestCase {
        name: "Wallpaper"
        when: windowShown

        SignalSpy {
            id: redrawn

            target: wallpaper
            signalName: "redrawn"
        }

        function init() {
            Theme.colorScheme = Qt.ColorScheme.Light;
            Theme.accent = "orange";
            wallpaper.ownPicture = false;
            wallpaper.veil = 0;
            wallpaper.picture = "";
            tryCompare(wallpaper, "settled", true);
            verify(!wallpaper.showsPicture);
            redrawn.clear();
        }

        // The test's own pictures (tst_qml.cpp).
        function picture(name) {
            return Qt.resolvedUrl(pictures + "/" + name);
        }

        function near(a, b) {
            return Math.abs(a.r - b.r) < 0.02 && Math.abs(a.g - b.g) < 0.02 && Math.abs(a.b - b.b) < 0.02;
        }

        function test_gradientIntoTheAccent() {
            const orange = grabImage(wallpaper);
            verify(near(orange.pixel(80, 1), Theme.color.secondaryBackground), orange.pixel(80, 1));
            Theme.accent = "blue";
            verify(redrawn.count > 0);
            const blue = grabImage(wallpaper);
            verify(near(blue.pixel(80, 1), orange.pixel(80, 1)));
            verify(blue.pixel(80, 98).b > blue.pixel(80, 98).r, blue.pixel(80, 98));
            verify(orange.pixel(80, 98).b < orange.pixel(80, 98).r, orange.pixel(80, 98));
        }

        function test_followsLightAndDark() {
            Theme.colorScheme = Qt.ColorScheme.Dark;
            verify(redrawn.count > 0);
            verify(near(grabImage(wallpaper).pixel(80, 1), Theme.color.secondaryBackground));
        }

        function test_pictureCoversAll() {
            wallpaper.picture = picture("red.png");
            tryCompare(wallpaper, "showsPicture", true);
            verify(redrawn.count > 0);
            const image = grabImage(wallpaper);
            for (const [x, y] of [[0, 0], [159, 0], [0, 99], [159, 99], [80, 50]])
                verify(near(image.pixel(x, y), Qt.color("#ff0000")), x + "," + y + " " + image.pixel(x, y));
        }

        // A photo is decoded no larger than the screen needs.
        function test_decodedAtTheSizeItIsShown() {
            wallpaper.picture = picture("large.png"); // 1600 x 800
            tryCompare(wallpaper, "showsPicture", true);
            compare(wallpaper.decodedSize, Qt.size(200, 100));
        }

        function test_theOldPictureStaysUntilTheNewOneIsThere() {
            wallpaper.picture = picture("red.png");
            tryCompare(wallpaper, "showsPicture", true);
            wallpaper.picture = picture("later.png"); // not in Qt's cache yet
            verify(!wallpaper.settled);
            verify(wallpaper.showsPicture);
            verify(near(grabImage(wallpaper).pixel(80, 50), Qt.color("#ff0000")));
            tryCompare(wallpaper, "settled", true);
            verify(near(grabImage(wallpaper).pixel(80, 50), Qt.color("#0000ff")));
        }

        function test_aPictureThatCannotBeReadLeavesTheGradient_data() {
            return [{ tag: "gone", file: "gone.png" }, { tag: "no picture", file: "text.png" }];
        }

        function test_aPictureThatCannotBeReadLeavesTheGradient(data) {
            wallpaper.picture = picture("red.png");
            tryCompare(wallpaper, "showsPicture", true);
            ignoreWarning(new RegExp(data.file));
            wallpaper.picture = picture(data.file);
            tryCompare(wallpaper, "showsPicture", false);
            verify(wallpaper.settled);
            verify(near(grabImage(wallpaper).pixel(80, 1), Theme.color.secondaryBackground));
        }

        // Under the panels' text a photo is brought nearer to the scheme's
        // background; the drawings and the gradient are near it already.
        function test_veilOverThePersonsOwnPictureOnly() {
            wallpaper.veil = 0.5;
            wallpaper.picture = picture("red.png");
            tryCompare(wallpaper, "showsPicture", true);
            verify(near(grabImage(wallpaper).pixel(80, 50), Qt.color("#ff0000")));
            wallpaper.ownPicture = true;
            verify(near(grabImage(wallpaper).pixel(80, 50), Qt.color("#ff8080")));
            Theme.colorScheme = Qt.ColorScheme.Dark;
            verify(near(grabImage(wallpaper).pixel(80, 50), Qt.color("#800000")));
        }

        function test_backing() {
            compare(wallpaper.backing, HomeLabel.Gradient);
            wallpaper.picture = picture("red.png");
            tryCompare(wallpaper, "backing", HomeLabel.Drawing);
            wallpaper.ownPicture = true;
            compare(wallpaper.backing, HomeLabel.Photo);
        }

        function test_names_data() {
            return [
                { tag: "gradient, light", backing: HomeLabel.Gradient, dark: false, white: false, shadow: false },
                { tag: "gradient, dark", backing: HomeLabel.Gradient, dark: true, white: true, shadow: false },
                { tag: "drawing, light", backing: HomeLabel.Drawing, dark: false, white: false, shadow: true },
                { tag: "drawing, dark", backing: HomeLabel.Drawing, dark: true, white: true, shadow: true },
                { tag: "photo, light", backing: HomeLabel.Photo, dark: false, white: true, shadow: true },
                { tag: "photo, dark", backing: HomeLabel.Photo, dark: true, white: true, shadow: true }
            ];
        }

        function test_names(data) {
            Theme.colorScheme = data.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light;
            label.backing = data.backing;
            compare(label.color, data.white ? Qt.color("#ffffff") : Theme.color.label);
            compare(label.shadowed, data.shadow);
            // The shadow is dark round light text and light round dark text.
            verify((label.shadowColor.r > 0.5) !== (label.color.r > 0.5));
        }
    }
}
