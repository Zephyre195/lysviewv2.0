// Lysview - the home screen with the car and its apps, the settings, a browser, a game, and the place for the iPhone's picture.
//
// The window covers all 768 x 1024 pixels, see-through; view/shell.cpp sets the properties below. 748 x 856 of it are the app's in
// full view. view/screen.c draws the iPhone's picture over this page.
import QtQuick 2.0
import "Theme.js" as T

Item {
    id: plane
    width: 768; height: 1024

    property int safeX: 0
    property int safeY: 0
    property int safeWidth: 0
    property int safeHeight: 0
    property int freeY: 0                         // on the home screen a banner of the unit covers what is above
    property int layoutState: 0                   // 3: a place on the home screen, 4: full view
    property int car: 0                           // the car's CarPlay program. -2: another one than we know, -1: out of reach, 0: not found yet, 1: there, 2: with an iPhone
    property int size: 0                          // 0: the car's own, 1: full once the iPhone is unplugged, 2: full
    property int live: 0                          // 0: no, 1: the iPhone is asked, 2: its picture is there, below 0: why it ended
    property int pictureHeight: 0                 // of the iPhone's picture while it is on the screen
    property int under: 0                         // 1: that picture lies under this page, which has to be see-through there
    signal fullScreenAsked()
    signal command(int what, int value)           // 1: the full size, from the iPhone's next connection on; 2: show CarPlay, 0 ends it; 3: a finger comes down on it; 10 to 18: the browser (view/web.h); from 20 on: a setting
    property int chosen: 0                        // how the iPhone is to draw: see Settings.qml
    property int choice: 0                        // 1: an IHU 3.0, which has a decoder of its own for it
    property int rate: 0                          // of the last CarPlay: pictures in ten seconds, and ms that each took; 0: not known
    property int took: 0
    property int photo: 0                         // 1: data/car.png is the owner's own picture of the car; 0 and 1 again: there is a new one
    property int webState: 0                      // the browser's, see Browser.qml
    property int webProgress: 0
    property int webTyping: 0
    property string webUrl: ""
    property string webTitle: ""
    property bool large: size === 1 || size === 2 // what is wanted
    property bool full: layoutState === 4
    property bool showing: full && live === 2
    property date now: new Date()
    Timer { interval: 2000; repeat: true; triggeredOnStart: true; running: true; onTriggered: plane.now = new Date() }

    property string page: "home"                  // what full view shows: "home", "settings", "game", "web"
    onPageChanged: if (page !== "web") browser.close()
    onShowingChanged: if (showing) page = "home"
    function go(site) { page = "web"; browser.open(site) }
    onFullChanged: if (!full) { page = "home"; command(2, 0) }      // so the app always opens on its home screen

    property string why: live === -1 ? "The car's CarPlay picture was not found." : live === -2 ? "The car's CarPlay program did not answer."
                       : live === -3 ? "The iPhone sent no picture." : live === -4 ? "The car has no second video decoder." : ""
    property string carplay: {
        if (car === -2) return "This car has another CarPlay program."
        if (car === -1) return "The car's CarPlay program is out of reach."
        if (live === 1) return "Asking the iPhone. Tap to stop."
        if (live < 0) return why + " Tap to retry."
        if (car === 0) return "Looking for the car's CarPlay program."
        if (car === 1) return waiting ? "Connect the iPhone. CarPlay opens by itself." : "Connect the iPhone, then tap here."
        return size === 2 ? "Tap to open."
             : "Opens small. Reconnect the iPhone for full view."
    }
    property bool waiting: false                  // CarPlay was tapped before the iPhone was there
    onCarChanged: if (car !== 1) waiting = false

    Rectangle {
        id: box
        objectName: "box"
        visible: plane.safeWidth > 0
        x: plane.safeX; y: plane.freeY
        width: plane.safeWidth; height: plane.safeY + plane.safeHeight - plane.freeY
        clip: true
        color: plane.showing && plane.under ? "transparent" : T.surface

        Item {
            anchors.fill: parent
            visible: !plane.showing
            Text {
                objectName: "clock"
                x: 36; y: 18; visible: !plane.full
                text: Qt.formatTime(plane.now, "hh:mm"); color: T.text; font.pixelSize: 64
            }
            Text {
                objectName: "heading"
                x: 36; y: 28; visible: plane.full && plane.page === "game"
                text: "Lights off"; color: T.text; font.pixelSize: 38
            }
            Item {
                id: home
                objectName: "homePage"
                anchors.fill: parent
                visible: plane.full && plane.page === "home"
                Image { objectName: "carPicture"; width: parent.width; height: 490; y: 76; source: "car.png"; visible: !own.shown }
                Item {                                  // any picture: a wide one is seen whole, of a tall one the middle; it fades into the page above and below
                    id: own
                    property Item shown: null           // of the two Images the one that is seen, until the other has read a new picture
                    property real shownHeight: shown ? shown.height : 0
                    property int photo: plane.photo
                    y: 76; width: parent.width; height: 490; clip: true
                    visible: shown !== null
                    onPhotoChanged: {
                        if (!photo) return;
                        var next = pictures.itemAt(shown && shown === pictures.itemAt(0) ? 1 : 0);
                        next.source = ""; next.source = Qt.resolvedUrl("../../data/car.png");
                    }
                    Repeater {
                        id: pictures
                        model: 2
                        Image {
                            id: one
                            objectName: visible ? "ownPicture" : ""
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width; height: implicitWidth ? width * implicitHeight / implicitWidth : 0
                            cache: false; asynchronous: true; sourceSize.width: 748
                            visible: own.shown === one
                            onStatusChanged: {
                                if (status !== Image.Ready && status !== Image.Error) return;
                                var old = own.shown;
                                own.shown = status === Image.Ready ? one : null;
                                if (old) old.source = "";
                            }
                        }
                    }
                    Rectangle { y: Math.max(0, (490 - own.shownHeight) / 2) - 1; width: parent.width; height: 60; gradient: Gradient { GradientStop { position: 0; color: T.surface } GradientStop { position: 1; color: T.surface0 } } }
                    Rectangle { y: Math.min(490, (490 + own.shownHeight) / 2) - 59; width: parent.width; height: 60; gradient: Gradient { GradientStop { position: 0; color: T.surface0 } GradientStop { position: 1; color: T.surface } } }
                }
                Text { objectName: "homeClock"; x: 24; y: 24; text: Qt.formatTime(plane.now, "hh:mm"); color: T.text; font.pixelSize: 44 }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; y: 36; spacing: 12; visible: plane.car > 0
                    Rectangle { width: 12; height: 12; radius: 6; anchors.verticalCenter: parent.verticalCenter; color: plane.car === 2 ? T.good : T.text2 }
                    Text { objectName: "phone"; text: plane.car === 2 ? "iPhone connected" : "No iPhone"; color: T.text; font.pixelSize: 24 }
                }
                Rectangle {
                    x: parent.width - width - 14; y: 15; width: 72; height: 72; radius: 36; color: settingsPress.pressed ? T.line : "transparent"
                    objectName: "settingsButton"
                    Image { anchors.centerIn: parent; width: 44; height: 44; source: "settings.png" }
                    MouseArea { id: settingsPress; anchors.fill: parent; onClicked: plane.page = "settings" }
                }
                Rectangle {
                    id: carplayTile
                    objectName: "carplayTile"
                    property string detail: plane.carplay
                    signal tapped()
                    x: 12; y: 568; width: 420; height: 146; radius: 32
                    enabled: plane.car > 0
                    color: !enabled ? T.card : carplayPress.pressed ? T.lightDown : T.light
                    Column {
                        x: 28; width: parent.width - 28 - (parent.enabled ? 94 : 28); spacing: 2
                        anchors.verticalCenter: parent.verticalCenter
                        Text { text: "CarPlay"; color: carplayTile.enabled ? T.onLight : T.text; font.pixelSize: 40; font.weight: Font.DemiBold }
                        Text { width: parent.width; text: carplayTile.detail; color: carplayTile.enabled ? T.onLight2 : T.text2; font.pixelSize: 22; wrapMode: Text.WordWrap }
                    }
                    Rectangle {
                        visible: parent.enabled
                        width: 60; height: 60; radius: 30; color: T.onLight
                        anchors.right: parent.right; anchors.rightMargin: 22; anchors.verticalCenter: parent.verticalCenter
                        Image { anchors.centerIn: parent; width: 32; height: 32; source: plane.live === 1 ? "stop.png" : "forward.png" }
                    }
                    MouseArea { id: carplayPress; anchors.fill: parent; onClicked: parent.tapped() }
                    onTapped: {
                        if (plane.live === 1) { plane.command(2, 0); return }
                        if (!plane.large) plane.command(1, 1)
                        plane.waiting = plane.car === 1
                        plane.command(2, 1)
                    }
                }
                Rectangle {                             // how smooth the last CarPlay was; the settings change it
                    objectName: "rateTile"
                    signal tapped()
                    x: 444; y: 568; width: parent.width - x - 12; height: 146; radius: 32
                    color: ratePress.pressed ? T.line : T.card
                    Text { id: rateNumber; objectName: "rateNumber"; x: 24; anchors.verticalCenter: parent.verticalCenter; text: plane.rate > 0 ? Math.round(plane.rate / 10) : "–"; color: plane.rate > 0 ? T.text : T.text2; font.pixelSize: 76; font.weight: Font.Light }
                    Column {
                        x: rateNumber.x + rateNumber.width + 14; anchors.verticalCenter: parent.verticalCenter
                        Text { text: "pictures"; color: T.text; font.pixelSize: 22 }
                        Text { text: "a second"; color: T.text2; font.pixelSize: 22 }
                    }
                    Image { width: 28; height: 28; opacity: 0.5; source: "forward.png"; anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter }
                    MouseArea { id: ratePress; anchors.fill: parent; onClicked: parent.tapped() }
                    onTapped: plane.page = "settings"
                }
                Rectangle {
                    x: 12; y: 726; width: parent.width - 24; height: 118; radius: 32; color: T.card
                    Row {
                        id: bar
                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                        property real one: width / 5
                        Shortcut { objectName: "webTile"; width: bar.one; height: bar.height; name: "Browser"; picture: "web.png"; onTapped: plane.page = "web" }
                        Shortcut { objectName: "newsTile"; width: bar.one; height: bar.height; name: "News"; picture: "news.png"; onTapped: plane.go("https://www.bbc.co.uk/news") }
                        Shortcut { objectName: "wikiTile"; width: bar.one; height: bar.height; name: "Wikipedia"; picture: "wiki.png"; onTapped: plane.go("https://en.m.wikipedia.org/wiki/Main_Page") }
                        Shortcut { objectName: "videoTile"; width: bar.one; height: bar.height; name: "YouTube"; picture: "video.png"; enabled: false }
                        Shortcut { objectName: "gameTile"; width: bar.one; height: bar.height; name: "Lights off"; picture: "game.png"; onTapped: plane.page = "game" }
                    }
                }
            }
            Settings {
                objectName: "settingsPage"
                anchors.fill: parent
                visible: plane.full && plane.page === "settings"
                chosen: plane.chosen
                choice: plane.choice === 1
                last: plane.rate > 0 ? "The last CarPlay: " + (plane.rate / 10).toFixed(1) + " pictures a second (fewer when little moves)" + (plane.took > 0 ? ", " + plane.took + " ms to decode each" + (plane.choice ? " in software." : ".") : ", by the car's decoder.") : "After 15 seconds of CarPlay it says here how smooth it was."
                onAsked: plane.command(20, how)
                onLeaveAsked: plane.page = "home"
            }
            Text {
                objectName: "score"
                x: 36; y: 142; width: parent.width - 72; visible: plane.full && plane.page === "game"
                color: T.text2; font.pixelSize: 24
                text: game.won ? "All off after " + game.moves + " taps." : "A tap also turns the lights next to it. Taps: " + game.moves
            }
            Lights {
                id: game
                objectName: "game"
                x: 36; y: 192; width: parent.width - 72; height: 500
                visible: plane.full && plane.page === "game"
            }
            Browser {
                id: browser
                objectName: "browser"
                anchors.fill: parent
                visible: plane.full && plane.page === "web"
                state_: plane.webState; progress: plane.webProgress; typing: plane.webTyping === 1; url: plane.webUrl; title: plane.webTitle
                onCommand: plane.command(what, value)
                onLeaveAsked: plane.page = "home"
            }
            Text {
                x: 40; y: 122; width: parent.width - 80; visible: !plane.full
                color: T.text2; font.pixelSize: 28; wrapMode: Text.WordWrap
                text: plane.car === 2 ? "The iPhone is connected." : plane.car < 0 ? "This car's CarPlay cannot be used." : "Connect the iPhone for CarPlay."
            }
            Row {
                id: keys
                x: 36; spacing: 16
                anchors.bottom: parent.bottom; anchors.bottomMargin: 36
                Key { objectName: "back"; visible: plane.full && plane.page === "game"; width: (box.width - 72 - 16) / 2; label: "Home"; onTapped: plane.page = "home" }
                Key { objectName: "newGame"; visible: plane.full && plane.page === "game"; width: (box.width - 72 - 16) / 2; label: "New game"; strong: game.won; onTapped: game.begin() }
                Key { objectName: "open"; visible: !plane.full; width: box.width - 72; label: "Open full view"; strong: true; onTapped: plane.fullScreenAsked() }
            }
        }

        Text {
            objectName: "again"
            x: 40; width: parent.width - 80
            anchors.bottom: parent.bottom; anchors.bottomMargin: 36
            visible: plane.showing && plane.large && plane.pictureHeight > 0 && plane.pictureHeight < 600
            color: T.text2; font.pixelSize: 24; wrapMode: Text.WordWrap
            text: "Unplug the iPhone and connect it again for the full size."
        }
        MouseArea { objectName: "touch"; anchors.fill: parent; enabled: plane.showing; onPressed: plane.command(3, 1) }
    }
}
