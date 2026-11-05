import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import Owelk.Ui

// The Pets window (any pet's menu › Pets…, or Settings › Appearance): which pets are out (the cat and picture
// pets, up to three at once), new picture pets, and each one's pictures: a profile and faces for each moment.
Window {
    id: root
    objectName: "petsWindow"
    title: "Pets"
    width: 560; height: 680
    minimumWidth: 420; minimumHeight: 360
    color: Theme.window
    palette.window: Theme.window
    palette.windowText: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.onAccent
    palette.button: Theme.control
    palette.buttonText: Theme.text
    palette.text: Theme.text
    palette.base: Theme.field
    readonly property var pets: DesktopPet.pets
    readonly property int onCount: pets.filter(function(p) { return p.on }).length
    // The pet whose pictures are shown below the list.
    property string chosen: "cat"
    readonly property var pet: pets.find(function(p) { return p.id === root.chosen }) || pets[0] || ({})
    readonly property bool picturePet: pet.kind === "picture"
    readonly property var moments: [
        {mood: "usual", name: "Usual", detail: "Waiting, the rest of the time (an animated GIF keeps moving)"},
        {mood: "think", name: "Thinking", detail: "An answer is being written"},
        {mood: "talk", name: "Talking", detail: "Saying something in its bubble"},
        {mood: "happy", name: "Happy", detail: "An answer is ready, new papers in For You"},
        {mood: "worried", name: "Worried", detail: "Something failed"},
        {mood: "rest", name: "Break", detail: "Time for a break from reading"},
        {mood: "sleepy", name: "Sleepy", detail: "Nothing for a while"},
        {mood: "held", name: "Held", detail: "Being dragged"},
        {mood: "poke", name: "Poked", detail: "Clicked"}]
    // A new pet: made, chosen, and asked for its first pictures.
    function addPet(name) {
        const id = DesktopPet.addPet(name)
        if (!id.length) return
        chosen = id
        newName.clear()
    }
    function chooseFaces(mood) { faceDialog.mood = mood; faceDialog.open() }
    component Thumb: Rectangle {
        id: thumb
        property url source
        property bool animated: false
        property bool removable: true
        // Cut out of a photo: it can go back to the photo.
        property bool lifted: false
        signal removeRequested()
        signal originalRequested()
        width: 44; height: 44; radius: Theme.radiusSmall
        color: "transparent"
        border.width: 1
        border.color: thumbHover.hovered ? Theme.border : Theme.separator
        Image {
            anchors.fill: parent; anchors.margins: 3
            visible: !thumb.animated
            source: thumb.animated ? "" : thumb.source
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(88, 88)
            asynchronous: true
        }
        AnimatedImage {
            anchors.fill: parent; anchors.margins: 3
            visible: thumb.animated
            source: thumb.animated ? thumb.source : ""
            playing: thumbHover.hovered
            fillMode: Image.PreserveAspectFit
        }
        HoverHandler { id: thumbHover }
        // × on hover (and the right button) takes it away.
        IconButton {
            visible: thumbHover.hovered && thumb.removable
            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: -6
            implicitWidth: 18; implicitHeight: 18; glyphSize: Theme.fontCaption
            icon.name: "close"; description: "Remove"
            onClicked: thumb.removeRequested()
        }
        IconButton {
            visible: thumbHover.hovered && thumb.lifted
            anchors.left: parent.left; anchors.top: parent.top; anchors.margins: -6
            implicitWidth: 18; implicitHeight: 18; glyphSize: Theme.fontCaption
            icon.name: "restore"; description: "Use the photo as it was (with its background)"
            onClicked: thumb.originalRequested()
        }
        TapHandler { acceptedButtons: Qt.RightButton; enabled: thumb.removable; onTapped: thumb.removeRequested() }
    }
    Flickable {
        anchors.fill: parent
        contentHeight: body.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            id: body
            x: 20; y: 20; width: parent.width - 40
            spacing: 20
            SettingsGroup {
                objectName: "petsList"
                title: "Pets"
                note: "Up to three are out at once. The first one out says things in a bubble; the others show them on their faces. A click moves only a pet; a double click opens Owelk."
                SettingsRow {
                    label: "Show pets"
                    detail: "They float above other apps while Owelk is open"
                    Switch { objectName: "petsShow"; checked: DesktopPet.enabled; onToggled: DesktopPet.enabled = checked }
                }
                SettingsRow {
                    label: "Size"
                    ComboBox {
                        objectName: "petsSize"
                        Layout.preferredWidth: 140
                        readonly property var values: ["small", "medium", "large"]
                        model: ["Small", "Medium", "Large"]
                        currentIndex: Math.max(0, values.indexOf(DesktopPet.size))
                        onActivated: function(index) { DesktopPet.size = values[index] }
                    }
                }
                Repeater {
                    model: root.pets
                    delegate: ItemDelegate {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property var usual: modelData.faces && modelData.faces.usual ? modelData.faces.usual.frames[0] : null
                        readonly property url picture: modelData.profile.toString().length ? modelData.profile : usual ? usual.url : ""
                        objectName: "petsRow-" + modelData.id
                        width: parent ? parent.width : 0
                        height: 60
                        highlighted: root.chosen === modelData.id
                        onClicked: root.chosen = modelData.id
                        contentItem: RowLayout {
                            spacing: 10
                            Item {
                                Layout.preferredWidth: 44; Layout.preferredHeight: 44
                                PetCat {
                                    visible: row.modelData.kind === "cat"
                                    pose: "sit"
                                    alive: false
                                    scale: 44 / 220
                                    transformOrigin: Item.TopLeft
                                    y: (44 - 180 * 44 / 220) / 2
                                    renderScale: 44 / 220 * 2
                                }
                                Image {
                                    visible: row.modelData.kind !== "cat"
                                    anchors.fill: parent
                                    source: row.picture
                                    fillMode: Image.PreserveAspectFit
                                    sourceSize: Qt.size(88, 88)
                                    asynchronous: true
                                }
                                Rectangle {
                                    visible: row.modelData.kind !== "cat" && row.picture.toString().length === 0
                                    anchors.fill: parent; radius: Theme.radiusSmall
                                    color: "transparent"; border.color: Theme.separator
                                    Icon { anchors.centerIn: parent; name: "image"; color: Theme.textTertiary }
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.minimumWidth: 0
                                spacing: 1
                                Label {
                                    Layout.fillWidth: true
                                    text: row.modelData.name + (row.modelData.kind === "cat" ? " (Allmeng-E)" : "")
                                    elide: Text.ElideRight; textFormat: Text.PlainText
                                    color: row.highlighted ? Theme.selectedText : Theme.text
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: row.modelData.kind === "cat" ? "The tuxedo cat"
                                        : !row.modelData.pictured ? "No pictures yet: add some below"
                                        : Object.keys(row.modelData.faces).length + (Object.keys(row.modelData.faces).length === 1 ? " moment with faces" : " moments with faces")
                                    elide: Text.ElideRight; textFormat: Text.PlainText
                                    font.pixelSize: Theme.fontCaption; color: Theme.textTertiary
                                }
                            }
                            Switch {
                                objectName: "petsOn-" + row.modelData.id
                                checked: row.modelData.on
                                // Three are on: another one waits until one goes off.
                                enabled: row.modelData.on || root.onCount < DesktopPet.maxPetsOn
                                onToggled: { if (!DesktopPet.setPetOn(row.modelData.id, checked)) checked = row.modelData.on }
                                ToolTip.visible: hovered && !enabled; ToolTip.delay: 300
                                ToolTip.text: "Three pets are out: turn one off first"
                            }
                        }
                    }
                }
                SettingsRow {
                    label: "New picture pet"
                    detail: "Then give it pictures: a profile, and faces for the moments below"
                    TextField {
                        id: newName
                        objectName: "petsNewName"
                        Layout.preferredWidth: 160
                        placeholderText: "Name"
                        onAccepted: root.addPet(text)
                    }
                    Button { objectName: "petsAdd"; text: "Add"; onClicked: root.addPet(newName.text) }
                }
            }
            // The cat: its own settings are with the others in Settings › Appearance.
            SettingsGroup {
                visible: root.pet.kind === "cat"
                title: "Allmeng-E (알맹이)"
                note: "The cat's tower and the break reminder are in Settings › Appearance › Desktop pet."
            }
            PetPictureSearch {
                visible: root.picturePet
                pet: root.pet
                moments: root.moments
            }
            SettingsGroup {
                objectName: "petsPictures"
                visible: root.picturePet
                title: root.pet.name || ""
                note: (DesktopPet.liftsPhotos ? "A photo is cut out to the person or thing in it (↺ on a picture brings the photo back); "
                       : "Pictures with a transparent background (PNG) stand best; ")
                      + "empty edges are trimmed, and an animated GIF keeps moving. Up to six for each moment, a different one each time or one after another. A moment without faces shows Talking's for news, else Usual, else the profile picture. The first profile picture is the background too, while there is none."
                SettingsRow {
                    label: "Name"
                    wide: true
                    TextField {
                        id: nameField
                        objectName: "petsName"
                        Layout.fillWidth: true
                        text: root.pet.name || ""
                        onEditingFinished: if (text.trim().length && text !== root.pet.name) DesktopPet.renamePet(root.pet.id, text)
                    }
                }
                SettingsRow {
                    label: "Profile picture"
                    detail: "Stands for it here; it can also be the background behind Home and the pages"
                    Thumb {
                        objectName: "petsProfileThumb"
                        visible: !!root.pet.profile && root.pet.profile.toString().length > 0
                        source: root.pet.profile || ""
                        removable: false
                        lifted: !!root.pet.profileLifted
                        onOriginalRequested: DesktopPet.useOriginalProfile(root.pet.id)
                    }
                    Button { objectName: "petsProfile"; text: "Choose…"; onClicked: profileDialog.open() }
                    Button {
                        objectName: "petsBackdrop"
                        text: "Use as Background"
                        enabled: !!root.pet.profile && root.pet.profile.toString().length > 0
                        onClicked: if (DesktopPet.setBackdropFile(root.pet.profile)) researchStore.notify("The background behind Home and the pages is " + root.pet.name + "'s picture now (Settings › Appearance › Background picture).")
                    }
                }
                Repeater {
                    model: root.moments
                    delegate: SettingsRow {
                        id: moment
                        required property var modelData
                        readonly property var set: root.pet.faces ? root.pet.faces[modelData.mood] || null : null
                        readonly property int count: set ? set.frames.length : 0
                        objectName: "petsMoment-" + modelData.mood
                        label: modelData.name
                        detail: modelData.detail
                        Repeater {
                            model: moment.set ? moment.set.frames : []
                            delegate: Thumb {
                                required property var modelData
                                required property int index
                                objectName: "petsFace-" + moment.modelData.mood + "-" + index
                                source: modelData.url
                                animated: modelData.animated
                                lifted: !!modelData.lifted
                                onRemoveRequested: DesktopPet.removePetFace(root.pet.id, moment.modelData.mood, index)
                                onOriginalRequested: DesktopPet.useOriginalFace(root.pet.id, moment.modelData.mood, index)
                            }
                        }
                        IconButton {
                            objectName: "petsFaceAdd-" + moment.modelData.mood
                            visible: moment.count < 6
                            icon.name: "add"; description: "Add pictures"
                            onClicked: root.chooseFaces(moment.modelData.mood)
                        }
                        ComboBox {
                            objectName: "petsFaceMode-" + moment.modelData.mood
                            visible: moment.count > 1
                            Layout.preferredWidth: 110
                            model: ["Random", "In turn"]
                            currentIndex: moment.set && moment.set.mode === "cycle" ? 1 : 0
                            onActivated: function(index) { DesktopPet.setPetFaceMode(root.pet.id, moment.modelData.mood, index ? "cycle" : "random") }
                        }
                    }
                }
                SettingsRow {
                    label: "Remove this pet"
                    detail: "Its pictures go too"
                    Button { objectName: "petsRemove"; text: "Remove…"; onClicked: removeDialog.open() }
                }
            }
        }
    }
    Native.FileDialog {
        id: faceDialog
        property string mood: ""
        title: "Choose pictures"
        fileMode: Native.FileDialog.OpenFiles
        nameFilters: ["Pictures (" + DesktopPet.pictureFilter + ")"]
        onAccepted: {
            const added = DesktopPet.addPetFaces(root.pet.id, mood, selectedFiles)
            if (added < selectedFiles.length)
                researchStore.notify(added ? "Up to six pictures for each moment: some were left out." : "These could not be read as pictures.")
        }
    }
    Native.FileDialog {
        id: profileDialog
        title: "Choose a profile picture"
        fileMode: Native.FileDialog.OpenFile
        nameFilters: ["Pictures (" + DesktopPet.pictureFilter + ")"]
        onAccepted: if (!DesktopPet.setPetProfile(root.pet.id, selectedFile)) researchStore.notify("This could not be read as a picture.")
    }
    Dialog {
        id: removeDialog
        objectName: "petsRemoveDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "Remove " + (root.pet.name || "") + "?"
        standardButtons: Dialog.Cancel | Dialog.Ok
        Label { text: "Its pictures are deleted from Owelk (the files you chose stay where they are)."; wrapMode: Text.Wrap; width: 320 }
        onAccepted: { const id = root.pet.id; root.chosen = "cat"; DesktopPet.removePet(id) }
    }
}
