import QtQuick
import QtTest
import Owelk.Ui
import "../qml" as App
import "../qml/WorkspaceTree.js" as Tree

// Chat tabs in the document area: a chat opens once as a tab, shows its conversation, follows its title, goes when
// the chat is gone, and comes back with the session.
Item {
    width: 1000; height: 700
    App.DocumentWorkspace { id: documents; anchors.fill: parent }
    TestCase {
        name: "AiTabsInWorkspace"
        when: windowShown
        property var made: []
        function cleanup() { researchStore.purgeAiThreads(made); made = []; documents.restore({}) }
        function newChat(title) {
            const id = researchStore.createAiThread({title: title, provider: "claude", model: "m"})
            researchStore.appendAiMessage(id, {role: "user", content: "Why?"})
            researchStore.appendAiMessage(id, {role: "assistant", content: "Because."})
            made.push(id)
            return id
        }
        function aiTabs() {
            const found = []
            Tree.leaves(documents.tree).forEach(function(g) { g.tabs.forEach(function(t) { if (t.kind === "ai") found.push(t) }) })
            return found
        }
        function test_aChatOpensOnceAsATabAndShowsItsConversation() {
            documents.restore({})
            const id = newChat("Tab chat")
            verify(documents.openAiThread(id, true))
            compare(aiTabs().length, 1)
            compare(aiTabs()[0].title, "Tab chat")
            const view = documents.groupView(documents.activeGroup)
            tryCompare(view, "isAi", true)
            tryVerify(function() { return !!view.aiTab && view.aiTab.controller.threadId === id })
            compare(view.aiTab.controller.messages.length, 2)
            verify(documents.aiTabShown(id))
            // Opened again: the same tab is brought forward, not a second one.
            verify(documents.openAiThread(id, true))
            compare(aiTabs().length, 1)
            // An unknown chat opens nothing.
            verify(!documents.openAiThread("no-such-chat", true))
        }
        function test_theTabFollowsTheTitleAndGoesWithTheChat() {
            documents.restore({})
            const id = newChat("First name")
            verify(documents.openAiThread(id, true))
            researchStore.renameAiThread(id, "Second name")
            tryCompare(aiTabs()[0], "title", "Second name")
            researchStore.purgeAiThreads([id])
            made = []
            tryCompare(aiTabs(), "length", 0)
        }
        function test_aChatTabComesBackWithTheSession() {
            documents.restore({})
            const id = newChat("Kept chat")
            verify(documents.openAiThread(id, true))
            // A saved layout with it is valid, so it is restored; one without a chat name is not.
            verify(Tree.validate(documents.tree, {}, 0))
            const bad = Tree.clone(documents.tree)
            Tree.leaves(bad)[0].tabs.find(function(t) { return t.kind === "ai" }).threadId = ""
            verify(!Tree.validate(bad, {}, 0))
            compare(aiTabs()[0].threadId, id)
        }
    }
}
