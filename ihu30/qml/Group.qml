// Lysview - settings that belong together, under a label.
import QtQuick 2.0
import "Theme.js" as T

Column {
    property alias title: label.text
    width: parent.width; spacing: 8
    Text { id: label; x: 28; color: T.text; font.pixelSize: 24; font.weight: Font.DemiBold }
}
