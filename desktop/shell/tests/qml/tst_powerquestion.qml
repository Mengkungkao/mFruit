// What Log Out, Restart and Shut Down ask first. Nothing is done here: the
// test only hears what was agreed to.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 480
    height: 640

    PowerQuestion {
        id: question
    }
    SignalSpy {
        id: agreed

        target: question
        signalName: "agreed"
    }

    TestCase {
        name: "PowerQuestion"
        when: windowShown

        function init() {
            agreed.clear();
        }
        function test_each_says_what_it_does_data(): var {
            return [{ tag: "logOut", title: "Log out now?", button: "Log Out" },
                    { tag: "restart", title: "Restart now?", button: "Restart" },
                    { tag: "shutDown", title: "Shut down now?", button: "Shut Down" }];
        }
        function test_each_says_what_it_does(row: var) {
            question.ask(row.tag);
            compare(question.title, row.title);
            compare(question.buttons[1].text, row.button);
            compare(question.buttons[1].role, "destructive");
            // Enter alone agrees to nothing.
            keyClick(Qt.Key_Return);
            compare(agreed.count, 0);
            question.choose(1);
            compare(agreed.count, 1);
            compare(agreed.signalArguments[0][0], row.tag);
            tryCompare(question, "visible", false);
        }
        function test_cancel() {
            question.ask("shutDown");
            keyClick(Qt.Key_Escape);
            tryCompare(question, "visible", false);
            question.ask("shutDown");
            question.choose(0);
            tryCompare(question, "visible", false);
            compare(agreed.count, 0);
        }
    }
}
