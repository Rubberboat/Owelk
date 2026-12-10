import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Owelk.Ui

// The one right-click menu for a paper, wherever it is listed (Home, Files, Library, search).
// One instance per view: rows call show(row). Dialogs are created only when used.
// Order: open | details and organization | state | copy and show | file | remove (red, last).
Item {
    id: root
    property var paper: ({})
    // Recent-paper lists also offer "Remove from Recent Papers".
    property bool recent: false
    // When the list is one collection, the menu can take the paper out of it.
    property string collectionId: ""
    signal openRequested(url source, var position)
    readonly property alias menu: menu
    readonly property var removeDialog: remove.item
    function show(row) { paper = row; menu.popup() }
    Menu {
        id: menu
        objectName: "paperMenu"
        // Found when the menu opens: whether the paper is a file on this computer (not a web page), and the
        // document a converted PDF came from ("" for any other paper).
        property bool local: false
        property string origin: ""
        onAboutToShow: {
            const known = root.paper && root.paper.url !== undefined
            const now = known ? researchStore.resolvedSource(root.paper.url) : ""
            local = known && now.toString().startsWith("file:")
            origin = local && typeof officeConverter !== "undefined" ? officeConverter.originalOf(researchStore.localPath(now)) : ""
        }
        MenuItem { objectName: "paperOpenOption"; text: "Open"; onTriggered: root.openRequested(root.paper.url, root.paper.position) }
        MenuSeparator {}
        MenuItem { objectName: "paperDetailsOption"; text: "Paper Details…"; onTriggered: { details.active = true; details.item.begin(root.paper.url) } }
        MenuItem { objectName: "libraryTagsOption"; text: "Tags…"; onTriggered: { tags.active = true; tags.item.begin(root.paper.url) } }
        Menu {
            id: collections
            title: "Collections"
            property var rows: []
            onAboutToShow: rows = researchStore.collections()
            Instantiator {
                model: collections.rows
                delegate: MenuItem {
                    required property var modelData
                    checkable: true
                    checked: menu.opened && researchStore.documentOrganization(root.paper.url).collections.indexOf(modelData.id) >= 0
                    text: "    ".repeat(modelData.depth) + modelData.name
                    onTriggered: researchStore.setDocumentCollection(root.paper.url, modelData.id, checked)
                }
                onObjectAdded: function(index, object) { collections.insertItem(index, object) }
                onObjectRemoved: function(index, object) { collections.removeItem(object) }
            }
            MenuItem { text: "New Collection…"; onTriggered: { collectionName.active = true; collectionName.item.open() } }
        }
        MenuItem {
            objectName: "removeFromCollectionOption"
            visible: root.collectionId.length > 0; height: visible ? implicitHeight : 0
            text: "Remove from This Collection"
            onTriggered: researchStore.setDocumentCollection(root.paper.url, root.collectionId, false)
        }
        MenuSeparator {}
        MenuItem {
            objectName: "paperReadStateOption"
            text: root.paper.readingState === "read" ? "Mark as Unread" : "Mark as Read"
            onTriggered: researchStore.setReadingState(root.paper.url, root.paper.readingState === "read" ? "unread" : "read")
        }
        MenuItem { text: root.paper.favorite ? "Remove from Favorites" : "Add to Favorites"; onTriggered: researchStore.setFavorite(root.paper.url, !root.paper.favorite) }
        MenuSeparator {}
        MenuItem { objectName: "copyBibtex"; text: "Copy BibTeX"; onTriggered: { researchStore.copyText(researchStore.bibtex([root.paper.url.toString()])); researchStore.notify("BibTeX copied.") } }
        // A reference-list entry for reports and slides (BibTeX is for LaTeX). Asks doi.org for the journal or
        // conference; the message says when that was not possible (x-or-b's 5c82a6b).
        Menu {
            objectName: "copyCitationMenu"
            title: "Copy Citation"
            MenuItem { objectName: "copyCitationIeee"; text: "IEEE"; onTriggered: researchStore.copyCitations([root.paper.url.toString()], "ieee") }
            MenuItem { objectName: "copyCitationApa"; text: "APA"; onTriggered: researchStore.copyCitations([root.paper.url.toString()], "apa") }
        }
        MenuItem { text: "Copy File Path"; onTriggered: researchStore.copyText(researchStore.localPath(root.paper.url)) }
        // Finder (the file manager elsewhere) with the file selected; its folder when the file is gone.
        MenuItem {
            objectName: "showInFolderOption"
            enabled: menu.local
            text: Qt.platform.os === "osx" ? "Show in Finder" : "Show in Folder"
            onTriggered: researchStore.showInFolder(root.paper.url)
        }
        // A Word or Hangul document read through the PDF Owelk made of it: the document itself.
        MenuItem {
            objectName: "showOriginalOption"
            visible: menu.origin.length > 0; height: visible ? implicitHeight : 0
            text: "Show Original Document"
            onTriggered: researchStore.showInFolder(researchStore.fileUrl(menu.origin))
        }
        MenuSeparator {}
        MenuItem {
            visible: root.paper.excluded !== undefined; height: visible ? implicitHeight : 0
            text: root.paper.excluded ? "Include in Text Search" : "Exclude from Text Search"
            onTriggered: researchStore.setExcludedFromIndex(root.paper.url, !root.paper.excluded)
        }
        MenuItem { text: "Locate Original PDF…"; onTriggered: researchStore.requestRelink(root.paper.url) }
        // Owelk's own copy named after its paper now (also while open in a tab, or with naming off: the title).
        MenuItem {
            objectName: "renameToTitleOption"
            visible: menu.opened && researchStore.keptByOwelk(root.paper.url); height: visible ? implicitHeight : 0
            text: "Rename File After Paper"
            onTriggered: researchStore.renamePapersToTitles([root.paper.url])
        }
        MenuSeparator {}
        MenuItem {
            objectName: "removeRecentOption"
            visible: root.recent; height: visible ? implicitHeight : 0
            text: "Remove from Recent Papers…"
            palette.windowText: Theme.danger
            onTriggered: { remove.active = true; remove.item.open() }
        }
        // To Owelk's Trash (Library › Trash): restorable until it is emptied.
        MenuItem {
            objectName: "deletePaperOption"
            text: "Delete Paper"
            palette.windowText: Theme.danger
            onTriggered: { const source = root.paper.url; Qt.callLater(function() { researchStore.deletePapers([source]) }) }
        }
        // The paper to Owelk's Trash and its PDF from its folder to the system Trash, after a question that says
        // which file and where.
        MenuItem {
            objectName: "deletePaperAndFileOption"
            visible: menu.local; height: visible ? implicitHeight : 0
            text: "Delete Paper and Its File\u2026"
            palette.windowText: Theme.danger
            onTriggered: { removeFile.active = true; removeFile.item.begin([root.paper.url]) }
        }
    }
    readonly property var deleteFilesDialog: removeFile.item
    Loader { id: removeFile; active: false; sourceComponent: DeleteFilesDialog {} }
    Loader { id: details; active: false; sourceComponent: PaperDetailsDialog {} }
    Loader {
        id: tags
        active: false
        sourceComponent: Dialog {
            id: tagDialog
            objectName: "libraryTagDialog"
            property url source: ""
            parent: Overlay.overlay
            anchors.centerIn: parent
            width: 380
            modal: true
            title: "Tags"
            standardButtons: Dialog.Save | Dialog.Cancel
            function begin(url) { source = url; tagField.text = researchStore.documentOrganization(url).tags.join(", "); open(); tagField.forceActiveFocus() }
            ColumnLayout {
                width: parent.width
                TextField { id: tagField; objectName: "libraryTagField"; Layout.fillWidth: true; placeholderText: "Comma-separated, e.g. SLAM, to read"; onAccepted: tagDialog.accept() }
                Label {
                    readonly property var names: researchStore.tags().map(function(t) { return t.name })
                    visible: names.length > 0
                    Layout.fillWidth: true
                    text: "Existing: " + names.join(", ")
                    wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall; color: Theme.textTertiary
                }
            }
            onAccepted: researchStore.setDocumentTags(source, tagField.text.split(",").map(function(t) { return t.trim() }).filter(function(t) { return t.length }))
        }
    }
    Loader {
        id: collectionName
        active: false
        sourceComponent: Dialog {
            id: newCollection
            parent: Overlay.overlay
            anchors.centerIn: parent
            width: 360
            modal: true
            title: "New collection"
            standardButtons: Dialog.Save | Dialog.Cancel
            onOpened: { nameField.clear(); nameField.forceActiveFocus() }
            TextField { id: nameField; width: parent.width; placeholderText: "Collection name"; onAccepted: newCollection.accept() }
            onAccepted: {
                const id = researchStore.createCollection(nameField.text)
                if (id) researchStore.setDocumentCollection(root.paper.url, id, true)
            }
        }
    }
    Loader {
        id: remove
        active: false
        sourceComponent: Dialog {
            objectName: "removeRecentDialog"
            parent: Overlay.overlay
            anchors.centerIn: parent
            title: "Remove from Recent Papers?"
            width: 390
            modal: true
            standardButtons: Dialog.Ok | Dialog.Cancel
            Label { text: "The original PDF, open tabs and annotations will be kept."; wrapMode: Text.Wrap; width: 330 }
            onAccepted: { const source = root.paper.url; Qt.callLater(function() { researchStore.removeRecentDocument(source) }) }
        }
    }
}
