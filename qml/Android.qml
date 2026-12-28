// Lysview - Android Auto's page: how the phone stands, and the settings. Its picture comes over this page (view/screen.c).
import QtQuick 2.0

Item {
    id: aa
    property int state_: 0                        // of its program: 0 off, 1 on, 2 it ends, -1 it has ended by itself
    property int stage: 0                         // 0 no phone, 1 to 5 the phone is asked, 6 it runs, 7 and 8 it is over
    property int bad: 0                           // 1: no decoder, 2: left alone, as the last start ended with it
    property int fps: 30
    property int size: 100
    property string head: ""
    property string detail: ""
    property string phone: ""
    property bool asked: false                    // its picture is waited for
    signal command(int what, int value)           // see main.qml
    signal showAsked()
    property bool on: state_ === 1

    property string line: state_ === 0 ? "Off" : state_ === 2 ? "Turning off" : state_ === -1 ? "It has ended. Turn it on again."
                        : bad === 1 ? "Connected, but there is no picture" : bad === 2 ? "The picture is off, as the last start failed"
                        : stage === 6 ? (asked ? "Asking the phone for its picture" : "Connected") : head === "" ? "Starting" : head
    property string note: !on ? "For Android phones, by cable. Turn it on, then connect the phone. It is remembered for the next start of the car."
                        : bad ? "The rest of Lysview works all the same. Tap Try the picture again to have it tried once more."
                        : stage === 6 ? "Leave the picture with the car's home button." : detail

    Panel {
        id: panel
        y: 110
        Stop {
            objectName: "aaStop"
            name: aa.stage === 6 && aa.phone !== "" ? aa.phone : "Android Auto"; detail: aa.line
            reached: aa.stage === 6 && !aa.bad; warn: aa.on && aa.bad > 0 || aa.state_ === -1
            action: aa.state_ === 2 ? "" : aa.on ? "Turn off" : "Turn on"; onTapped: aa.command(30, aa.on ? 0 : 1)
        }
        Stop {
            objectName: "aaSize"
            visible: aa.on; height: visible ? 92 : 0
            name: "Text and buttons"; detail: aa.size + " %. From the next connection on."
            action: "Change"; onTapped: aa.command(34, aa.size >= 140 ? 80 : Math.floor(aa.size / 10) * 10 + 10)
        }
        Stop {
            objectName: "aaFps"
            visible: aa.on; height: visible ? 92 : 0
            name: "Pictures per second"; detail: aa.fps + ". From the next connection on."; last: true
            action: "Change"; onTapped: aa.command(33, aa.fps === 60 ? 30 : 60)
        }
    }
    Text {
        objectName: "aaNote"
        x: 40; y: panel.y + panel.height + 24; width: parent.width - 80
        text: aa.note; textFormat: Text.PlainText; color: theme.text2; font.pixelSize: 24; wrapMode: Text.WordWrap
    }
    Key {
        objectName: "aaKey"
        x: 24; width: parent.width - 48; anchors.bottom: parent.bottom; anchors.bottomMargin: 24
        visible: aa.on && !aa.asked; strong: aa.stage === 6
        label: aa.bad ? "Try the picture again" : aa.stage === 6 ? "Show Android Auto" : "Try again"
        onTapped: if (aa.bad) aa.command(36, 1); else if (aa.stage === 6) aa.showAsked(); else aa.command(32, 1)
    }
}
