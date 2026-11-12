import QtQuick

// An AI conversation in a tab (from upstream's AiTab): the AI panel's view with a controller of its own, bound to
// the tab's conversation. Opening a chat in a tab closes the panel's, so a chat is not shown twice; what is typed
// but not sent, and what is attached, stay in this view. Answers are saved with the chat, so the panel shows them
// when it opens the chat again.
Item {
    id: root
    property var workspace: null
    property string groupId: ""
    property string threadId: ""
    readonly property alias controller: chat
    signal activated()
    AiController {
        id: chat
        workspace: root.workspace
        reader: null
    }
    // Another chat tab of the strip in front reuses this view.
    function show() { if (threadId.length && chat.threadId !== threadId) chat.openThread(threadId) }
    onThreadIdChanged: show()
    Component.onCompleted: show()
    AiPanel {
        objectName: "aiTabPanel"
        anchors.fill: parent
        controller: chat
        inTab: true
        documents: root.workspace
        onLinkActivated: function(link) { if (root.workspace) root.workspace.openLink(link) }
        onSettingsRequested: if (root.workspace) root.workspace.settingsRequested("ai")
    }
    TapHandler { onPressedChanged: if (pressed) root.activated() }
}
