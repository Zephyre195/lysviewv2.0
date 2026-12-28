// Lysview - the settings: how the iPhone is to draw its picture. view/settings.c keeps it.
import QtQuick 2.0
import "Theme.js" as T

Item {
    id: page
    property int chosen: 0                        // as in view/unit.h. 0: as usual, 1: 60 a second, 2: finer. One value, so never both
    property bool choice: false                   // an IHU 3.0
    property string last: ""                      // how the last CarPlay went
    property int map: 0                           // as in view/unit.h: MAP_...
    signal asked(int how)
    signal mapAsked(bool on)
    signal leaveAsked()

    Round { objectName: "settingsBack"; x: 12; y: 20; name: "Back"; picture: "back.png"; onTapped: page.leaveAsked() }
    Text { x: 104; y: 34; text: "Settings"; color: T.text; font.pixelSize: 38 }
    Column {
        x: 12; y: 112; width: parent.width - 24; spacing: 28
        Group {
            title: "CarPlay picture"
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
        Group {
            title: "Driver display"; visible: page.choice
            Toggle {
                objectName: "driverMap"
                width: parent.width; name: "Map from the iPhone"; on: page.map > 0
                detail: page.map === 1 ? "On. If the iPhone is connected now, unplug it and connect it again. Leave Lysview open meanwhile."
                      : page.map === 2 ? "The iPhone knows of the driver display. Waiting for its map."
                      : page.map === 3 ? "The map is on its way."
                      : page.map === 4 ? "The map is on the driver display. Not to be seen? Choose the map view for the driver display in the car."
                      : page.map === 5 ? "The iPhone sent no map three times. Turn this off and on, then connect again."
                      : page.map === 6 ? "A part of the map is missing. Unplug the iPhone and connect it again."
                      : page.map === 7 ? "The driver display cannot be used now. The log says why."
                      : page.map === 8 ? "Paused: the last times it did not go well, or no map came. To try again, turn this off and on."
                      : page.map === -1 ? "This car has another CarPlay library. Nothing was changed."
                      : page.map < 0 ? "It could not be started. The log says why."
                      : "Shows the map of the iPhone behind the wheel. It stays on when the car restarts."
                onTapped: page.mapAsked(!on)
            }
        }
    }
    Column {                                      // no setting: small, and away from them
        x: 40; width: parent.width - 80; anchors.bottom: parent.bottom; anchors.bottomMargin: 20; spacing: 2
        Text { text: "Debug data"; color: T.text2; font.pixelSize: 18; font.weight: Font.DemiBold }
        Text { objectName: "last"; width: parent.width; text: page.last; color: T.text2; font.pixelSize: 18; wrapMode: Text.WordWrap }
    }
}
