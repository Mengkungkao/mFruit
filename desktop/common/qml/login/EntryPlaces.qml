// Where what opens the login screen and the lock screen is, so that it is at
// the same place on both: the line that the middle of the passcode's dots
// (PasscodePane) and of the password field (PasswordField) is on, and the
// title over them, which is the person's name or what to enter.
//
// With the number buttons it is all in the middle of the screen. Without them,
// at a monitor with a keyboard, it is near the bottom, under a large clock.
// Everything is from the top of the screen.
import QtQuick
import MFruit

QtObject {
    id: places

    required property real height
    // What there is to place. A small screen leaves the title out.
    required property real paneHeight
    required property real dotsHeight
    required property real fieldHeight
    required property real titleHeight
    required property real messageHeight
    required property real keyboardHeight
    required property bool padShown
    required property bool hasPasscode
    // From the passcode, 0, to the password, 1.
    required property real place
    // How far the on-screen keyboard is up, 0 to 1.
    required property real keyboardUp

    readonly property real titleRoom: padShown && height >= 400 ? titleHeight + Theme.space.md : 0
    // The way back to the passcode stays above the keyboard when it fits.
    readonly property real roomAboveKeyboard: height - keyboardHeight
    readonly property bool roomForLink: roomAboveKeyboard >= 220

    readonly property real passcodeLine: padShown
        ? (height - titleRoom - paneHeight) / 2 + titleRoom + dotsHeight / 2
        : lowLine
    readonly property real passwordLine: {
        const resting = padShown ? height * 0.4 : lowLine;
        const raised = Math.max(fieldHeight / 2 + Theme.space.xs,
                                Math.min(resting, roomAboveKeyboard - fieldHeight / 2 - messageHeight - Theme.space.xl
                                         - (hasPasscode && roomForLink ? Theme.space.touchTarget : 0)));
        return resting + (raised - resting) * keyboardUp;
    }
    // Near the bottom, with the message and the line to press under it.
    readonly property real lowLine: height - Math.max(Theme.space.xs, height * 0.05) - Theme.space.touchTarget
                                    - Theme.space.lg - Theme.space.md - fieldHeight / 2
    readonly property real line: passcodeLine + (passwordLine - passcodeLine) * place
    readonly property real titleY: Math.round(line - Theme.space.md - titleHeight
                                              - (dotsHeight + (fieldHeight - dotsHeight) * place) / 2)
}
