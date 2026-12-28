// Lysview - the settings: how the iPhone is to draw its picture. view/settings.c keeps it.
import QtQuick 2.0
import "Theme.js" as T

Item {
    id: page
    property int chosen: 0                        // as in view/unit.h. 0: as usual, 1: 60 a second, 2: finer. One value, so never both
    property bool choice: false                   // an IHU 3.0
    property string last: ""                      // how the last CarPlay went
    signal asked(int how)
    signal leaveAsked()

    Round { objectName: "settingsBack"; x: 12; y: 20; name: "Back"; picture: "back.png"; onTapped: page.leaveAsked() }
    Text { x: 104; y: 34; text: "Settings"; color: T.text; font.pixelSize: 38 }
    Column {
        x: 12; y: 112; width: parent.width - 24; spacing: 8
        Repeater {
            model: [
                ["60 pictures a second", "Smoother than the usual 30, if the decoder keeps up."],
                ["Finer picture", page.choice ? "940 x 1080 points instead of 748 x 856, at 30 a second." : "1122 x 1284 points instead of 748 x 856, at 30 a second."]
            ]
            Toggle {
                objectName: "picture" + (index + 1)
                width: parent.width; name: modelData[0]; detail: modelData[1]
                on: page.chosen === index + 1
                onTapped: page.asked(on ? 0 : index + 1)
            }
        }
        Text { x: 28; width: parent.width - 56; text: "Only one of them can be on. After a change, connect the iPhone again."; color: T.text2; font.pixelSize: 22; wrapMode: Text.WordWrap }
    }
    Text { objectName: "last"; x: 40; y: 792; width: parent.width - 80; text: page.last; color: T.text2; font.pixelSize: 22; wrapMode: Text.WordWrap }
}
