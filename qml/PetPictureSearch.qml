import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Owelk.Ui

// Find pictures for a picture pet by name or topic instead of saving, cropping and adding them by hand:
// photos from Wikimedia Commons, or GIFs and memes from Giphy (with the reader's own key). Pick some (or take
// the first ten) and they are added as the profile picture or faces; the Pets window crops and cuts them out
// as it does any picture.
SettingsGroup {
    id: root
    objectName: "petsFind"
    // The picture pet (as DesktopPet.pet gives it) and the moments the Pets window lists.
    property var pet: ({})
    property var moments: []
    property var selected: []
    // Where the pictures go once they are here: "spread", "profile" or a moment's name.
    property string target: ""
    readonly property bool gifs: sourceBox.currentIndex === 1
    readonly property int most: 10
    title: "Find pictures"
    note: "Photos come from Wikimedia Commons (open licences: hover a picture for its author and licence); GIFs and memes from Giphy, with your own free key (developers.giphy.com). Only the pictures you add are kept, on this computer."
    function find() { pictureSearch.search(queryField.text.length ? queryField.text : (pet.name || ""), gifs ? "gifs" : "photos") }
    function toggle(i) {
        const at = selected.indexOf(i)
        selected = at < 0 ? selected.concat([i]) : selected.filter(function(v) { return v !== i })
    }
    // Adds what came to the pet: spread over its moments (a profile first, the usual face twice), or to one place.
    function place(files, where) {
        let added = 0
        const mine = DesktopPet.pet(pet.id)
        if (where === "profile") {
            if (files.length && DesktopPet.setPetProfile(pet.id, files[0])) added = 1
        } else if (where !== "spread") {
            added = DesktopPet.addPetFaces(pet.id, where, files)
        } else {
            const order = ["usual", "usual", "talk", "happy", "think", "worried", "rest", "sleepy", "held", "poke"]
            let rest = files.slice()
            if (!(mine.profile && mine.profile.toString().length) && rest.length) {
                if (DesktopPet.setPetProfile(pet.id, rest[0])) ++added
            }
            for (let i = 0; i < order.length && rest.length; ++i) added += DesktopPet.addPetFaces(pet.id, order[i], [rest.shift()])
            // What is left goes to the usual moment, up to its six.
            if (rest.length) added += DesktopPet.addPetFaces(pet.id, "usual", rest)
        }
        researchStore.notify(added ? "Added " + added + (added === 1 ? " picture" : " pictures") + " to " + pet.name + "." : "No picture could be added.")
        selected = []
    }
    function addSelected() {
        const picks = selected.length ? selected.slice().sort(function(a, b) { return a - b })
                                      : pictureSearch.results.slice(0, most).map(function(r, i) { return i })
        if (!picks.length) return
        target = whereBox.currentIndex === 0 ? "spread" : whereBox.currentIndex === 1 ? "profile" : moments[whereBox.currentIndex - 2].mood
        pictureSearch.fetch(picks)
    }
    Connections {
        target: pictureSearch
        function onFetched(files) {
            if (!root.target.length) return
            const where = root.target
            root.target = ""
            if (files.length) root.place(files, where)
        }
    }
    SettingsRow {
        label: "Search"
        wide: true
        TextField {
            id: queryField
            objectName: "petsFindQuery"
            Layout.fillWidth: true
            placeholderText: root.pet.name || "A name or topic"
            onAccepted: root.find()
        }
        ComboBox {
            id: sourceBox
            objectName: "petsFindSource"
            Layout.preferredWidth: 150
            model: ["Photos", "GIFs and memes"]
        }
        Button { objectName: "petsFindGo"; text: "Search"; enabled: !pictureSearch.searching; onClicked: root.find() }
    }
    SettingsRow {
        visible: root.gifs
        label: "Giphy key"
        wide: true
        TextField {
            objectName: "petsFindKey"
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: "Paste your Giphy API key"
            text: pictureSearch.giphyKey
            onEditingFinished: pictureSearch.giphyKey = text
        }
    }
    Item {
        id: shelf
        objectName: "petsFindResults"
        visible: pictureSearch.results.length > 0 || pictureSearch.searching || pictureSearch.problem.length > 0
        width: parent ? parent.width : 0
        implicitHeight: pictureSearch.results.length > 0 ? grid.implicitHeight + 20 : 36
        Label {
            visible: pictureSearch.results.length === 0
            anchors.verticalCenter: parent.verticalCenter
            x: 12; width: parent.width - 24
            text: pictureSearch.searching ? "Searching…" : pictureSearch.problem
            color: pictureSearch.problem.length ? Theme.danger : Theme.textTertiary
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontCaption
        }
        Flow {
            id: grid
            visible: pictureSearch.results.length > 0
            x: 12; y: 10; width: parent.width - 24
            spacing: 6
            Repeater {
                model: pictureSearch.results
                delegate: Rectangle {
                    id: tile
                    required property var modelData
                    required property int index
                    readonly property bool picked: root.selected.indexOf(index) >= 0
                    objectName: "petsFindTile-" + index
                    width: 76; height: 76; radius: Theme.radiusSmall
                    color: Theme.field
                    border.width: picked ? 2 : 1
                    border.color: picked ? Theme.accent : tileHover.hovered ? Theme.border : Theme.separator
                    Image {
                        anchors.fill: parent; anchors.margins: 3
                        source: tile.modelData.thumb
                        fillMode: Image.PreserveAspectCrop
                        sourceSize: Qt.size(152, 152)
                        asynchronous: true
                    }
                    Rectangle {
                        visible: tile.modelData.animated
                        anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 4
                        width: gifLabel.implicitWidth + 6; height: gifLabel.implicitHeight + 2; radius: 3
                        color: Theme.raised
                        Label { id: gifLabel; anchors.centerIn: parent; text: "GIF"; font.pixelSize: Theme.fontCaption; color: Theme.textSecondary }
                    }
                    HoverHandler { id: tileHover }
                    TapHandler { onTapped: root.toggle(tile.index) }
                    ToolTip.visible: tileHover.hovered; ToolTip.delay: 500
                    ToolTip.text: tile.modelData.title + (tile.modelData.credit.length ? "\n" + tile.modelData.credit : "")
                                  + (tile.modelData.license.length ? "\n" + tile.modelData.license : "")
                }
            }
        }
    }
    SettingsRow {
        visible: pictureSearch.results.length > 0
        label: root.selected.length ? root.selected.length + " chosen" : "Add"
        detail: root.selected.length ? "" : "Choose pictures above, or add the first " + root.most
        ComboBox {
            id: whereBox
            objectName: "petsFindWhere"
            Layout.preferredWidth: 170
            model: ["Spread over the moments", "Profile picture"].concat(root.moments.map(function(m) { return m.name + " face" }))
        }
        Button {
            objectName: "petsFindAdd"
            text: pictureSearch.fetching ? "Adding…" : "Add"
            highlighted: true
            enabled: !pictureSearch.fetching && pictureSearch.results.length > 0
            onClicked: root.addSelected()
        }
    }
}
