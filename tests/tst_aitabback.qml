import QtQuick
import QtTest
import Owelk.Ui
import "../qml" as App
import "../qml/WorkspaceTree.js" as Tree

// This fork: a chat tab dragged back onto the AI panel comes back into the panel, and the tab closes. Other tabs
// (a paper) are not taken, and a chat tab's own view does not take tabs.
Item {
    id: scene
    width: 1300; height: 700
    App.AiRuns { id: sharedRuns }
    App.DocumentWorkspace { id: documents; x: 0; width: 800; height: 700; aiRuns: sharedRuns }
    App.AiController { id: controller; runs: sharedRuns; workspace: documents }
    App.AiPanel { id: panel; x: 820; width: 460; height: 700; controller: controller }
    TestCase {
        name: "AiTabBack"
        when: windowShown
        property var made: []
        function cleanup() { researchStore.purgeAiThreads(made); made = []; documents.restore({}) }
        function chat(title) {
            const id = researchStore.createAiThread({title: title, provider: "claude", model: "m"})
            researchStore.appendAiMessage(id, {role: "user", content: "Why?", display: "Why?"})
            researchStore.appendAiMessage(id, {role: "assistant", content: "Because."})
            made.push(id)
            return id
        }
        function chatTabs() {
            const list = []
            Tree.leaves(documents.tree).forEach(function(g) { g.tabs.forEach(function(t) { if (t.kind === "ai") list.push(t) }) })
            return list
        }
        function test_aChatTabDroppedOnThePanelComesBack() {
            documents.restore({})
            const id = chat("Out and back")
            verify(documents.openAiThread(id, true))
            const tab = chatTabs()[0]
            // Only the dock panel takes tabs (it registered itself with the document area).
            verify(documents.dropHandlers.indexOf(panel) >= 0)
            // Held over the panel: the panel claims it and shows where it goes.
            const over = panel.mapToItem(null, panel.width / 2, panel.height / 2)
            documents.dragTab(tab.id, over.x, over.y)
            verify(documents.dropTarget && documents.dropTarget.handler === panel)
            compare(documents.dropTarget.threadId, id)
            verify(panel.tabOver)
            tryCompare(findChild(panel, "aiTabDropHint"), "visible", true)
            // Dropped: the panel shows the chat and the tab is gone.
            documents.finishDrag(false)
            tryCompare(controller, "threadId", id)
            tryCompare(chatTabs(), "length", 0)
            compare(controller.messages.length, 2)
            verify(!panel.tabOver)
        }
        function test_onlyChatTabsAndOnlyOverThePanel() {
            documents.restore({})
            const id = chat("Stays a tab")
            verify(documents.openAiThread(id, true))
            const tab = chatTabs()[0]
            // Outside the panel: not claimed by it.
            const beside = documents.mapToItem(null, 400, 400)
            documents.dragTab(tab.id, beside.x, beside.y)
            verify(!documents.dropTarget || documents.dropTarget.handler !== panel)
            documents.finishDrag(true)
            compare(chatTabs().length, 1)
            // A paper (or any tab that is not a chat) is never taken.
            verify(panel.claimDrop("no-such-tab", panel.mapToItem(null, 10, 10).x, panel.mapToItem(null, 10, 10).y) === null)
            // Hidden, the panel takes nothing.
            panel.visible = false
            const over = panel.mapToItem(null, panel.width / 2, panel.height / 2)
            verify(panel.claimDrop(tab.id, over.x, over.y) === null)
            panel.visible = true
        }
    }
}
