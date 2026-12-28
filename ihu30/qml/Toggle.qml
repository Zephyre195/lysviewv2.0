// Lysview - a row of the settings: what it is, what it does, and a switch.
import QtQuick 2.0
import "Theme.js" as T

Rectangle {
    id: row
    property string name: ""
    property string detail: ""
    property bool on: false
    signal tapped()
    height: 104; radius: 32
    color: press.pressed ? T.line : T.card
    Column {
        x: 28; width: parent.width - 28 - 136; spacing: 2
        anchors.verticalCenter: parent.verticalCenter
        Text { text: row.name; color: T.text; font.pixelSize: 28 }
        Text { width: parent.width; text: row.detail; color: T.text2; font.pixelSize: 22; wrapMode: Text.WordWrap }
    }
    Rectangle {
        id: track
        width: 84; height: 48; radius: 24
        anchors.right: parent.right; anchors.rightMargin: 28; anchors.verticalCenter: parent.verticalCenter
        color: row.on ? T.good : T.line
        Rectangle { width: 40; height: 40; radius: 20; y: 4; x: row.on ? 40 : 4; color: row.on ? T.onLight : T.text2; Behavior on x { NumberAnimation { duration: 120 } } }
    }
    MouseArea { id: press; anchors.fill: parent; onClicked: row.tapped() }
}
