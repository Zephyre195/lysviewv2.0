// Lysview - an app in the bar at the bottom of the home screen.
import QtQuick 2.0
import "Theme.js" as T

Item {
    id: app
    property string name: ""
    property string picture: ""
    signal tapped()
    opacity: enabled ? 1 : 0.4
    Rectangle { anchors.fill: parent; anchors.margins: 6; radius: 24; color: T.line; visible: press.pressed }
    Image { anchors.horizontalCenter: parent.horizontalCenter; y: 24; width: 44; height: 44; source: app.picture }
    Text { width: parent.width; y: 80; horizontalAlignment: Text.AlignHCenter; text: app.name; color: T.text; font.pixelSize: 22 }
    MouseArea { id: press; anchors.fill: parent; onClicked: app.tapped() }
}
