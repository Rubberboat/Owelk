import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Owelk.Ui

// An AI chat in a window of its own: the AI panel's conversation with a controller of its own, opened on one
// chat. Its Threads and chats are one click away (the back button), so the chat can be moved, renamed, merged or
// trashed there as in the panel; what is typed but not sent, and what is attached, stay in each view. Answers
// are saved with the chat, so the panel shows them when it opens the chat again.
ApplicationWindow {
    id: root
    objectName: "aiThreadWindow"
    property string threadId: ""
    // The tabs (DocumentWorkspace), for the papers a question can attach and the links an answer opens.
    property var workspace: null
    readonly property alias controller: chat
    signal linkRequested(string link)
    signal settingsRequested()
    signal trashRequested()
    signal closed()
    visible: true
    width: 620; height: 780
    minimumWidth: 340; minimumHeight: 360
    title: (chat.thread.title && chat.thread.title.length ? chat.thread.title : "AI chat") + " — Owelk"
    color: Theme.window
    font.pixelSize: Theme.fontBody
    palette.window: Theme.sidebar
    palette.windowText: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.onAccent
    palette.button: Theme.control
    palette.buttonText: Theme.text
    palette.text: Theme.text
    palette.base: Theme.content
    palette.link: Theme.accent
    palette.placeholderText: Theme.textTertiary
    onClosing: closed()
    AiController {
        id: chat
        workspace: root.workspace
        reader: null
    }
    Component.onCompleted: if (threadId.length) chat.openThread(threadId)
    onThreadIdChanged: if (threadId.length && chat.threadId !== threadId) chat.openThread(threadId)
    Shortcut { sequences: [StandardKey.Close]; onActivated: root.close() }
    AiPanel {
        objectName: "aiWindowPanel"
        anchors.fill: parent
        controller: chat
        documents: root.workspace
        inWindow: true
        onLinkActivated: function(link) { root.linkRequested(link) }
        onSettingsRequested: root.settingsRequested()
        onTrashRequested: root.trashRequested()
    }
}
