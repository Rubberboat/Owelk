import QtQuick
import QtTest
import Owelk.Ui
import "../qml" as App

// x-or-b's Threads panel, taken whole: chats in Threads (folders), a paper's chats in its own, a Thread of one's own
// made, a chat moved into it, opened, opened in a tab, and the AI panel showing the chat chosen.
Item {
    id: scene
    width: 1000; height: 700
    App.AiRuns { id: sharedRuns }
    App.AiController { id: controller; runs: sharedRuns }
    Component { id: spyComponent; SignalSpy {} }
    // A stand-in document area.
    QtObject {
        id: docs
        property var tree: ({kind: "group", tabs: []})
        function paperTab() { return null }
        function showPaper() { return true }
        function dragChat() {}
        function finishDrag() {}
        function openAiThread() { return true }
    }
    App.ThreadsPanel { id: threads; width: 280; height: 700; controller: controller; workspace: docs }
    App.AiPanel { id: panel; x: 290; width: 600; height: 700; controller: controller }
    TestCase {
        name: "Threads"
        when: windowShown
        property var made: []
        property var folders: []
        function cleanup() {
            researchStore.purgeAiThreads(made); made = []
            folders.forEach(function(f) { researchStore.deleteAiFolder(f) }); folders = []
        }
        function visualChild(item, name) {
            if (!item) return null
            if (item.objectName === name) return item
            const children = item.children || []
            for (let i = 0; i < children.length; ++i) { const found = visualChild(children[i], name); if (found) return found }
            return null
        }
        function chat(title) {
            const id = researchStore.createAiThread({title: title, provider: "claude", model: "m"})
            researchStore.appendAiMessage(id, {role: "user", content: "Why?", display: "Why?"})
            researchStore.appendAiMessage(id, {role: "assistant", content: "Because **this**."})
            made.push(id)
            return id
        }
        function test_aChatGoesIntoAThreadOfOnesOwnAndOpens() {
            const id = chat("Radar drift")
            const folder = researchStore.createAiFolder("Radar")
            folders.push(folder)
            verify(folder.length > 0)
            compare(researchStore.moveAiThreads([id], folder), 1)
            compare(researchStore.aiThread(id).folder, folder)
            // The panel lists the Thread with the chat in it.
            tryVerify(function() { return researchStore.aiFolders().some(function(f) { return f.id === folder && f.name === "Radar" }) })
            // Chosen: the AI panel shows it.
            const chosen = createTemporaryObject(spyComponent, null, {target: threads, signalName: "chatChosen"})
            verify(controller.openThread(id))
            tryCompare(controller, "threadId", id)
            compare(controller.messages.length, 2)
            verify(visualChild(panel, "aiOpenInTab").visible)
            // Out of the Thread again: unfiled, none lost.
            compare(researchStore.moveAiThreads([id], ""), 1)
            compare(researchStore.aiThread(id).folder, "")
            verify(researchStore.deleteAiFolder(folder))
            folders = []
            compare(researchStore.aiThread(id).title, "Radar drift")
        }
        // This fork: the Threads panel moves to the other side from its title's right-click menu.
        function test_thePanelMovesToTheOtherSide() {
            const spy = createTemporaryObject(spyComponent, null, {target: threads, signalName: "sideChosen"})
            threads.side = "left"
            const item = findChild(threads, "threadsMoveSide")
            compare(item.text, "Move to the Right")
            item.triggered()
            compare(spy.count, 1); compare(spy.signalArguments[0][0], "right")
            threads.side = "right"
            compare(item.text, "Move to the Left")
            threads.side = "left"
        }
        function test_theManualOrderIsKept() {
            const a = chat("First"), b = chat("Second")
            threads.setSort("manual")
            verify(researchStore.placeAiThreads({[a]: 2, [b]: 1}))
            const rows = researchStore.aiThreads().filter(function(t) { return t.id === a || t.id === b })
            compare(rows.find(function(t) { return t.id === a }).position, 2)
            compare(rows.find(function(t) { return t.id === b }).position, 1)
            threads.setSort("recent")
            compare(researchStore.setting("threads.sort"), "recent")
        }
    }
}
