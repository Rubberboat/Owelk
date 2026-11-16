import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Owelk.Ui
import "Platform.js" as Platform
import "WorkspaceTree.js" as Tree
import "WebSearch.js" as WebSearch

Rectangle {
    id: root
    objectName: "homeView"
    color: Theme.sidebar
    property alias results: searchModel.results
    property alias searchController: searchModel
    ResearchSearch { id: searchModel; query: searchInput.text; active: root.visible; onRewrite: function(text) { searchInput.text = text; searchInput.cursorPosition = text.length; searchInput.forceActiveFocus() } }
    // Read while Home shows: the session it comes from is saved every time a page stops scrolling.
    readonly property var continuation: visible ? researchStore.continueReading : ({})
    signal openRequested()
    signal libraryRequested()
    // Unsorted chosen on Home: the Library opens filtered to it.
    signal libraryFilterRequested(var filter)
    // What Home lists, last opened first; read again when papers, notes or conversations change (and when shown).
    property var recentCollections: []
    property var recentNotes: []
    property var recentThreads: []
    function refreshLists() {
        if (!visible) return
        recentCollections = researchStore.recentItems("collection", 50)
        recentNotes = researchStore.recentItems("note", 50)
        recentThreads = researchStore.recentItems("ai", 50)
    }
    signal newNoteRequested()
    onVisibleChanged: refreshLists()
    // The result list follows rows once the view is built (while it is, the search is still filling in).
    property bool built: false
    Component.onCompleted: { built = true; refreshLists() }
    Timer { id: listsLater; interval: 150; onTriggered: root.refreshLists() }
    Connections {
        target: researchStore
        function onHomeChanged() { listsLater.restart() }
        function onNotesChanged() { listsLater.restart() }
        function onAiThreadsChanged() { listsLater.restart() }
        function onDocumentsChanged() { listsLater.restart() }
    }
    // An address or a web search chosen on Home (opens a web tab).
    signal webRequested(string url)
    // A For You paper's page, in a tab that gives way to the PDF downloaded there.
    signal forYouPageRequested(string url)
    // Open in Reader from For You: added as Add does, then opened (in a new tab when asked); with no free PDF, its page.
    function readForYou(paper, newTab) {
        const forYou = researchStore.forYou
        if (!paper.hasPdf) { forYou.expect(paper.id); root.forYouPageRequested(paper.url); return }
        forYou.open(paper.id, !!newTab)
    }
    signal documentChosen(url source, var position)
    signal resultChosen(var result)
    // A Settings page to open (For You's gear and hint).
    signal settingsRequested(string page)
    // One field for the Library and the web: the web row (searchModel.webRow) comes first when the text
    // reads as an address or names an engine ("arxiv: …"), last otherwise, so Enter opens the best match.
    readonly property var rows: {
        const web = searchModel.webRow, list = root.results
        return !web ? list : web.first ? [web].concat(list) : list.concat([web])
    }
    function selectionIndex() {
        const web = searchModel.webRow, at = searchModel.selectionIndex()
        if (!web) return at
        if (web.first) return 0
        return at >= 0 ? at : root.rows.length - 1
    }
    function choose(result) {
        if (result.kind === "web") {
            root.webRequested(result.url)
            searchInput.clear()
            return
        }
        if (!searchModel.choose(result)) root.resultChosen(result)
    }
    function search() { searchModel.refresh(); searchResults.currentIndex = root.selectionIndex() }
    // Return pressed before the saved items are known waits for them, so it never jumps to the web
    // row only because the Library had not answered yet.
    property bool acceptWhenReady: false
    function acceptSelection() {
        const rows = root.rows
        if (rows.length) root.choose(rows[Math.max(0, Math.min(searchResults.currentIndex, rows.length - 1))])
    }
    onRowsChanged: {
        if (!built) return
        searchResults.currentIndex = root.selectionIndex()
        if (searchResults.currentIndex >= 0) searchResults.positionViewAtIndex(searchResults.currentIndex, ListView.Contain)
        if (acceptWhenReady && !searchModel.namesPending) {
            acceptWhenReady = false
            // After this change has gone round: choosing can replace this Home tab (and this view).
            const text = searchInput.text
            Qt.callLater(function() { if (searchInput.text === text) root.acceptSelection() })
        }
    }
    function focusSearch() { searchInput.forceActiveFocus(); searchInput.selectAll() }
    // Esc on an empty field: the cursor leaves it.
    signal focusLeft()
    // A list in a slot of fixed height (rows rows): the rounded box grows with its rows up to the slot and
    // shows no more (the rest is in the Library), so the page keeps its layout however long each list is.
    readonly property real rowStep: Theme.rowHeight + 4
    component ListBox: Item {
        id: slot
        property var model: []
        property alias delegate: boxList.delegate
        property string empty: ""
        property int rows: 7
        Layout.fillWidth: true
        Layout.preferredHeight: rows * root.rowStep + rows - 1 + 8
        Rectangle {
            width: parent.width
            height: boxList.count ? Math.min(slot.height, boxList.contentHeight + 8) : root.rowStep + 8
            radius: Theme.radiusLarge
            color: Theme.content
            border.color: Theme.separator
            ListView {
                id: boxList
                anchors.fill: parent; anchors.margins: 4
                interactive: false
                spacing: 1
                model: slot.model.slice(0, slot.rows)
            }
            Label { anchors.centerIn: parent; visible: boxList.count === 0; text: slot.empty; color: Theme.textTertiary }
        }
    }
    // A box heading, with an optional + on the right. A heading that goes somewhere (opened) shows a
    // chevron and the hover colour.
    component BoxHeading: RowLayout {
        id: boxHeading
        property alias text: heading.text
        property alias adding: add.visible
        property alias addDescription: add.description
        // A quiet count after the heading, and a gear for the box's settings.
        property alias detail: detailLabel.text
        property alias configurable: gear.visible
        property alias configureDescription: gear.description
        property bool goes: false
        signal added()
        signal opened()
        signal configureRequested()
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Label {
                    id: heading
                    font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold
                    color: boxHeading.goes && headingHover.hovered ? Theme.accent : Theme.text
                }
                Icon { visible: boxHeading.goes; anchors.verticalCenter: parent.verticalCenter; name: "right"; size: Theme.fontBody; color: headingHover.hovered ? Theme.accent : Theme.textTertiary }
                HoverHandler { id: headingHover; enabled: boxHeading.goes; cursorShape: Qt.PointingHandCursor }
                TapHandler { enabled: boxHeading.goes; onTapped: boxHeading.opened() }
            }
        }
        Label { id: detailLabel; visible: text.length > 0; font.pixelSize: Theme.fontSmall; color: Theme.textTertiary }
        IconButton { id: add; visible: false; icon.name: "add"; onClicked: boxHeading.added() }
        IconButton { id: gear; objectName: boxHeading.objectName + "Settings"; visible: false; icon.name: "settings"; onClicked: boxHeading.configureRequested() }
    }
    // The background picture behind Home (its boxes stay as they are).
    PictureLayer { objectName: "homeBackdrop"; anchors.fill: parent }
    Flickable {
        id: homeFlick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: body.height + 64
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            id: body
            x: (parent.width - width) / 2
            y: 32
            width: Math.min(780, parent.width - 48)
            spacing: 20
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                Label { text: "Search your research"; font.pixelSize: Theme.fontTitle; font.weight: Font.Medium; color: Theme.text }
                SearchFilters { Layout.fillWidth: true; controller: searchModel }
                // One field: the Library's results, and a row for the web (an address, or words for the
                // engine at the right end; Ctrl/⌘+Return goes to the web whatever is chosen).
                TextField {
                    id: searchInput
                    objectName: "homeSearch"
                    // A click elsewhere takes the cursor out (Main.qml); its results and engine chip keep it.
                    property bool releaseFocusOnOutsidePress: true
                    property var keepFocusWithin: [searchResults, engineChip]
                    Layout.fillWidth: true
                    implicitHeight: 40
                    rightPadding: engineChip.width + 12
                    placeholderText: "Search your library or the web  \u00b7  tag: collection:"
                    selectByMouse: true
                    onTextChanged: root.acceptWhenReady = false
                    onAccepted: {
                        if (searchModel.delay.running) root.search()
                        if (searchModel.namesPending) root.acceptWhenReady = true
                        else root.acceptSelection()
                    }
                    Keys.onPressed: function(event) {
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && (event.modifiers & Qt.ControlModifier) && searchModel.webRow) {
                            root.choose(searchModel.webRow)
                            event.accepted = true
                        }
                    }
                    Keys.onDownPressed: searchResults.currentIndex = Math.min(root.rows.length - 1, searchResults.currentIndex + 1)
                    Keys.onUpPressed: searchResults.currentIndex = Math.max(0, searchResults.currentIndex - 1)
                    // Esc clears the field; on an empty one it takes the cursor out.
                    Keys.onEscapePressed: if (text.length) clear(); else root.focusLeft()
                    // Where web searches go (the same choice as Settings › Web).
                    Chip {
                        id: engineChip
                        objectName: "homeSearchEngine"
                        anchors.right: parent.right; anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        focusPolicy: Qt.NoFocus
                        trailingIcon: "down"
                        icon.name: "globe"
                        text: Tree.searchEngine(searchModel.webTemplate).label
                        ToolTip.text: "Search the web with"
                        onClicked: engineMenu.popup(engineChip, 0, engineChip.height + 2)
                        Menu {
                            id: engineMenu
                            objectName: "homeSearchEngineMenu"
                            Instantiator {
                                model: (searchModel.enginesRevision, WebSearch.shown(researchStore))
                                delegate: MenuItem {
                                    required property var modelData
                                    objectName: "homeEngine-" + modelData.label
                                    text: modelData.name
                                    checkable: true; checked: searchModel.webTemplate === modelData.template
                                    onTriggered: researchStore.setSetting("searchEngine", modelData.template)
                                }
                                onObjectAdded: function(index, item) { engineMenu.insertItem(index, item) }
                                onObjectRemoved: function(index, item) { engineMenu.removeItem(item) }
                            }
                        }
                    }
                }
                // Only while PDFs are being indexed or some cannot be read (details in Settings › Search).
                IndexStatus { Layout.fillWidth: true; quiet: true }
                Label { Layout.fillWidth: true; visible: searchModel.error.length > 0; text: "PDF text search failed: " + searchModel.error; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: Theme.fontCaption; color: Theme.textTertiary }
                ListView {
                    id: searchResults
                    objectName: "homeResults"
                    visible: searchInput.text.trim().length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? Math.min(360, Math.max(44, contentHeight)) : 0
                    clip: true
                    model: root.rows
                    ScrollBar.vertical: ScrollBar {}
                    delegate: SearchResultDelegate {
                        required property int index
                        queryText: searchInput.text
                        width: searchResults.width
                        highlighted: searchResults.currentIndex === index
                        onClicked: root.choose(modelData)
                    }
                    Label { anchors.centerIn: parent; visible: searchResults.count === 0; text: searchModel.waiting ? "Searching PDF text…" : searchModel.error.length ? "Text search failed. Try again." : "No matching saved items"; color: Theme.textTertiary }
                }
            }
            // The paper last read, as a card: click anywhere on it to go back to the page.
            ItemDelegate {
                id: continueCard
                objectName: "continueReading"
                Layout.fillWidth: true
                // The same room above and below the card (the headings below sit in a taller row), and the
                // same padding inside on every side.
                Layout.topMargin: (32 - Theme.fontHeadline * 1.3) / 2
                padding: 18
                readonly property var details: root.continuation.source ? (researchStore.documentsRevision, researchStore.documentDetails(root.continuation.source)) : ({})
                onClicked: {
                    if (root.continuation.source) root.documentChosen(root.continuation.source, root.continuation.position)
                    else root.openRequested()
                }
                background: Rectangle {
                    radius: Theme.radiusLarge
                    color: continueCard.hovered ? Theme.hover : Theme.content
                    border.color: Theme.separator
                }
                contentItem: RowLayout {
                    spacing: 16
                    ColumnLayout {
                        id: continueColumn
                        Layout.fillWidth: true
                        spacing: 4
                        Label { text: "Continue Reading"; font.pixelSize: Theme.fontCaption; font.weight: Font.DemiBold; color: Theme.textTertiary }
                        Label {
                            Layout.fillWidth: true
                            text: root.continuation.name || "Start with a paper"
                            elide: Text.ElideRight; maximumLineCount: 2; wrapMode: Text.Wrap; textFormat: Text.PlainText
                            font.pixelSize: Theme.fontTitle; font.weight: Font.Medium; color: Theme.text
                        }
                        Label {
                            Layout.fillWidth: true
                            text: root.continuation.source
                                ? [continueCard.details.authors, continueCard.details.year, "Page " + (((root.continuation.position || {}).page || 0) + 1)].filter(function(t) { return t && String(t).length }).join("  ·  ")
                                : "Open a PDF. Your reading position is saved automatically."
                            elide: Text.ElideRight; textFormat: Text.PlainText
                            color: Theme.textTertiary; font.pixelSize: Theme.fontSmall
                        }
                        Label {
                            objectName: "continueContext"
                            readonly property var context: root.continuation.context || ({})
                            Layout.fillWidth: true
                            visible: !!(context.reminder || context.question || context.highlight)
                            text: [context.reminder ? "Next: " + context.reminder : "",
                                   context.highlight ? "Last mark: " + context.highlight : "",
                                   context.question ? "Last question: " + context.question : ""].filter(function(t) { return !!t }).join("\n")
                            textFormat: Text.PlainText; wrapMode: Text.Wrap
                            maximumLineCount: 4; elide: Text.ElideRight
                            color: Theme.textSecondary; font.pixelSize: Theme.fontSmall
                        }
                    }
                    Button {
                        highlighted: true
                        text: root.continuation.source ? "Continue" : "Open PDF…"
                        onClicked: continueCard.clicked()
                    }
                }
            }
            // For You: the newest papers found for the topics and collections followed (all of them in
            // Library › For You). Nothing followed yet: one line that leads to the settings; nothing new: hidden.
            ColumnLayout {
                id: forYouBox
                objectName: "homeForYou"
                readonly property var forYou: researchStore.forYou
                readonly property var shown: forYou.items.slice(0, 5)
                visible: forYou.configured ? shown.length > 0 : true
                Layout.fillWidth: true
                spacing: 6
                BoxHeading {
                    objectName: "homeForYouHeading"
                    text: "For You"; goes: true
                    detail: forYouBox.forYou.items.length ? forYouBox.forYou.items.length + " new" : ""
                    configurable: true; configureDescription: "For You settings"
                    onOpened: root.libraryFilterRequested({view: "foryou"})
                    onConfigureRequested: root.settingsRequested("foryou")
                }
                ItemDelegate {
                    objectName: "homeForYouHint"
                    visible: !forYouBox.forYou.configured
                    Layout.fillWidth: true
                    padding: 14
                    onClicked: root.settingsRequested("foryou")
                    background: Rectangle {
                        radius: Theme.radiusLarge
                        color: parent.hovered ? Theme.hover : Theme.content
                        border.color: Theme.separator
                    }
                    contentItem: RowLayout {
                        spacing: 10
                        Icon { name: "forYou"; size: Theme.fontBody + 2; color: Theme.textTertiary }
                        Label {
                            Layout.fillWidth: true
                            text: "Follow a topic, a person or a collection to see new papers here"
                            elide: Text.ElideRight; color: Theme.textSecondary
                        }
                        Icon { name: "right"; size: Theme.fontBody; color: Theme.textTertiary }
                    }
                }
                Rectangle {
                    visible: forYouBox.shown.length > 0
                    Layout.fillWidth: true
                    implicitHeight: forYouRows.implicitHeight + 8
                    radius: Theme.radiusLarge
                    color: Theme.content
                    border.color: Theme.separator
                    Column {
                        id: forYouRows
                        x: 4; y: 4; width: parent.width - 8
                        spacing: 1
                        Repeater {
                            model: forYouBox.shown
                            delegate: ItemDelegate {
                                id: suggestion
                                required property var modelData
                                required property int index
                                readonly property bool adding: forYouBox.forYou.adding.indexOf(modelData.id) >= 0
                                objectName: "homeForYou-" + index
                                width: forYouRows.width
                                height: Theme.rowHeightTall + 10
                                separator: index < forYouBox.shown.length - 1
                                rightPadding: actions.width + 12
                                // Opens in Library › For You, the whole abstract shown (a web page takes a while).
                                onClicked: root.libraryFilterRequested({view: "foryou", open: modelData.id})
                                onDoubleClicked: root.readForYou(modelData, false)
                                TapHandler {
                                    acceptedButtons: Qt.RightButton
                                    onTapped: function(point) { homeForYouMenu.paper = suggestion.modelData; homeForYouMenu.popup(suggestion, point.position.x, point.position.y) }
                                }
                                readonly property string details: [modelData.authors, modelData.date, modelData.sourceName].filter(function(t) { return t && t.length }).join("  ·  ")
                                ToolTip.visible: hovered; ToolTip.delay: 700
                                ToolTip.text: details + ((modelData.abstract || "").length ? "\n\n" + modelData.abstract.slice(0, 600) : "")
                                contentItem: ColumnLayout {
                                    spacing: 3
                                    Label { Layout.fillWidth: true; text: suggestion.modelData.title; elide: Text.ElideRight; textFormat: Text.PlainText; font.weight: Font.Medium; color: Theme.text }
                                    // Why to read it (the AI's sentence), else who and when.
                                    Label {
                                        objectName: "homeForYouWhy-" + suggestion.index
                                        Layout.fillWidth: true
                                        text: suggestion.modelData.why || suggestion.details
                                        elide: Text.ElideRight; textFormat: Text.PlainText; font.pixelSize: Theme.fontCaption
                                        color: suggestion.modelData.why ? Theme.textSecondary : Theme.textTertiary
                                    }
                                }
                                // Open in Reader in sight; Add and Dismiss on hover (Adding… while the PDF comes).
                                Row {
                                    id: actions
                                    readonly property bool hovering: suggestion.hovered || suggestion.adding || homeRead.hovered
                                    anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                                    spacing: 2
                                    Label { visible: suggestion.adding; anchors.verticalCenter: parent.verticalCenter; text: "Adding…"; font.pixelSize: Theme.fontSmall; color: Theme.textTertiary }
                                    IconButton {
                                        id: homeRead
                                        objectName: "homeForYouRead-" + suggestion.index
                                        visible: !suggestion.adding && suggestion.modelData.hasPdf
                                        icon.name: "open"; description: "Open in Reader (adds it to the Library)"
                                        onClicked: root.readForYou(suggestion.modelData, false)
                                    }
                                    IconButton {
                                        opacity: actions.hovering ? 1 : 0
                                        objectName: "homeForYouAdd-" + suggestion.index
                                        visible: !suggestion.adding
                                        icon.name: suggestion.modelData.hasPdf ? "download" : "external"
                                        description: suggestion.modelData.hasPdf ? "Add to the Library" : "No free PDF: open its page"
                                        onClicked: suggestion.modelData.hasPdf ? forYouBox.forYou.add([suggestion.modelData.id]) : (forYouBox.forYou.expect(suggestion.modelData.id), root.forYouPageRequested(suggestion.modelData.url))
                                    }
                                    IconButton {
                                        opacity: actions.hovering ? 1 : 0
                                        objectName: "homeForYouDismiss-" + suggestion.index
                                        visible: !suggestion.adding
                                        icon.name: "close"; description: "Dismiss"
                                        onClicked: forYouBox.forYou.dismiss([suggestion.modelData.id])
                                    }
                                }
                            }
                        }
                    }
                }
            }
            // Collections and recent papers, then notes and AI conversations; all last opened first.
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 28
                rowSpacing: 18
                ColumnLayout {
                    objectName: "homeCollections"
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
                    spacing: 6
                    BoxHeading { objectName: "homeCollectionsHeading"; text: "Collections"; goes: true; onOpened: root.libraryFilterRequested({}) }
                    ListBox {
                        model: root.recentCollections
                        empty: "No collections yet"
                        delegate: ItemDelegate {
                            required property var modelData
                            required property int index
                            objectName: "homeCollection-" + index
                            width: ListView.view.width
                            height: root.rowStep
                            separator: index < ListView.view.count - 1
                            rightPadding: 40
                            text: modelData.name
                            onClicked: root.libraryFilterRequested({collection: modelData.id})
                            Label {
                                anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                text: parent.modelData.count; font.pixelSize: Theme.fontCaption; color: Theme.textTertiary
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
                    spacing: 6
                    // The heading goes to the Library; + opens a PDF from disk.
                    BoxHeading {
                        objectName: "homeRecentHeading"
                        text: "Recent Papers"; goes: true; onOpened: root.libraryRequested()
                        adding: true; addDescription: "Open PDF…"; onAdded: root.openRequested()
                    }
                    ListBox {
                        model: researchStore.recentDocuments
                        empty: "No recent papers"
                        delegate: RecentPaperDelegate {
                            required property int index
                            width: ListView.view.width
                            height: root.rowStep
                            separator: index < ListView.view.count - 1
                            onDocumentChosen: function(source, position) { root.documentChosen(source, position) }
                            onMenuRequested: function(row) { recentMenu.show(row) }
                        }
                    }
                }
                ColumnLayout {
                    objectName: "homeNotes"
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
                    spacing: 6
                    BoxHeading { objectName: "homeNotesHeading"; text: "Notes"; goes: true; onOpened: root.libraryFilterRequested({view: "notes"}); adding: true; addDescription: "New note"; onAdded: root.newNoteRequested() }
                    ListBox {
                        rows: 5
                        model: root.recentNotes
                        empty: "No notes yet"
                        delegate: ItemDelegate {
                            required property var modelData
                            required property int index
                            objectName: "homeNote-" + index
                            width: ListView.view.width
                            height: root.rowStep
                            separator: index < ListView.view.count - 1
                            text: modelData.title
                            onClicked: root.resultChosen({kind: "note", id: modelData.id})
                        }
                    }
                }
                ColumnLayout {
                    objectName: "homeThreads"
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
                    spacing: 6
                    BoxHeading { text: "AI Conversations" }
                    ListBox {
                        rows: 5
                        model: root.recentThreads
                        empty: "No conversations yet"
                        // The question, and the paper it was about.
                        delegate: ItemDelegate {
                            id: threadRow
                            required property var modelData
                            required property int index
                            objectName: "homeThread-" + index
                            width: ListView.view.width
                            height: root.rowStep
                            separator: index < ListView.view.count - 1
                            text: modelData.title
                            onClicked: root.resultChosen({kind: "ai", id: modelData.id})
                            contentItem: RowLayout {
                                spacing: 8
                                Label { Layout.fillWidth: true; text: threadRow.modelData.title; elide: Text.ElideRight; textFormat: Text.PlainText; color: Theme.text }
                                Label {
                                    visible: text.length > 0
                                    Layout.maximumWidth: threadRow.width * .4
                                    text: threadRow.modelData.paper || ""
                                    elide: Text.ElideRight; textFormat: Text.PlainText; font.pixelSize: Theme.fontCaption; color: Theme.textTertiary
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // The empty strip along the top reads as part of the title bar above it: a double-click there makes the
    // window large and back, as on the title bar (while Home is at its top, so nothing else is under it).
    Item {
        objectName: "homeTopStrip"
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 26
        TapHandler {
            objectName: "homeTopZoom"
            enabled: homeFlick.contentY < 4
            acceptedButtons: Qt.LeftButton
            onDoubleTapped: if (root.Window.window) Theme.titleBarDoubleClicked(root.Window.window)
        }
    }
    PaperMenu {
        id: recentMenu
        objectName: "recentPaperMenu"
        recent: true
        onOpenRequested: function(source, position) { root.documentChosen(source, position) }
    }
    Menu {
        id: homeForYouMenu
        objectName: "homeForYouMenu"
        property var paper: ({})
        MenuItem { text: homeForYouMenu.paper.hasPdf ? "Open in Reader" : "Open Its Page"; onTriggered: root.readForYou(homeForYouMenu.paper, false) }
        MenuItem { visible: !!homeForYouMenu.paper.hasPdf; height: visible ? implicitHeight : 0; text: "Open in New Tab"; onTriggered: root.readForYou(homeForYouMenu.paper, true) }
        MenuItem { text: "Show in For You"; onTriggered: root.libraryFilterRequested({view: "foryou", open: homeForYouMenu.paper.id}) }
        MenuSeparator {}
        MenuItem { visible: !!homeForYouMenu.paper.hasPdf; height: visible ? implicitHeight : 0; text: "Add to Library"; onTriggered: researchStore.forYou.add([homeForYouMenu.paper.id]) }
        MenuItem { text: "Dismiss"; onTriggered: researchStore.forYou.dismiss([homeForYouMenu.paper.id]) }
    }
}
