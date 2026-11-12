import QtQuick
import QtQuick.Controls
import QtTest
import Owelk.Ui
import "../qml" as App

// An AI chat in a tab (AiTab): it opens on the chat asked for and is bound to it; the panel offers to open a chat
// in a tab, from its header and from a chat's menu.
Item {
    id: scene
    width: 700; height: 700
    Component { id: tabComponent; App.AiTab { } }
    Component { id: panelComponent; App.AiPanel { width: 420; height: 620 } }
    Component { id: controllerComponent; App.AiController { } }
    Component { id: spyComponent; SignalSpy { } }
    App.AiPanelMemory { id: memory }
    TestCase {
        name: "AiTab"
        when: windowShown
        property var made: []
        function cleanup() { researchStore.purgeAiThreads(made); made = [] }
        function visualChild(item, name) {
            if (!item) return null
            if (item.objectName === name) return item
            const children = item.children || []
            for (let i = 0; i < children.length; ++i) { const found = visualChild(children[i], name); if (found) return found }
            return null
        }
        function newChat(title) {
            const id = researchStore.createAiThread({title: title, provider: "claude", model: "m"})
            verify(id.length > 0)
            researchStore.appendAiMessage(id, {role: "user", content: "Why is the sky blue?"})
            researchStore.appendAiMessage(id, {role: "assistant", content: "Rayleigh scattering."})
            made.push(id)
            return id
        }
        function test_aChatTabShowsItsConversationWithoutThreadsOrNewChat() {
            const id = newChat("Sky chat")
            const tab = createTemporaryObject(tabComponent, scene, {threadId: id, width: 500, height: 600})
            verify(tab !== null)
            tryCompare(tab.controller, "threadId", id)
            compare(tab.controller.messages.length, 2)
            const panel = findChild(tab, "aiTabPanel")
            compare(panel.inTab, true)
            compare(panel.showingThreads, false)
            // Bound to its conversation: no Threads, back, New chat or another tab.
            for (const name of ["aiThreadsColumnButton", "aiThreadsButton", "aiNewThread", "aiOpenInTab"])
                verify(!visualChild(panel, name).visible, name)
            // The tab follows another chat when told to (the strip's chat tabs share this view).
            const other = newChat("Other chat")
            tab.threadId = other
            tryCompare(tab.controller, "threadId", other)
        }
        function test_aWideChatTabKeepsAReadableColumnInTheMiddle() {
            const id = newChat("Wide chat")
            const tab = createTemporaryObject(tabComponent, scene, {threadId: id, width: 1400, height: 600})
            tryCompare(tab.controller, "threadId", id)
            const view = visualChild(findChild(tab, "aiTabPanel"), "aiConversation")
            Theme.answerColumn = true
            // About 48 characters of answer wide, centred; answers in their own size.
            compare(view.column, Theme.answerSize * 48)
            fuzzyCompare(view.inset, (view.width - view.column) / 2, 1)
            const answer = visualChild(view, "aiMessage-1")
            tryVerify(function() { return answer.width > 0 })
            compare(answer.width, view.column)
            compare(answer.font.pixelSize, Theme.answerSize)
            fuzzyCompare(answer.mapToItem(view, 0, 0).x, view.inset, 1)
            // Turned off, the conversation fills the tab; a narrow panel is never narrowed further.
            Theme.answerColumn = false
            compare(view.column, view.width)
            Theme.answerColumn = true
            tab.width = 400
            tryVerify(function() { return view.column === view.width })
        }
        function test_thePanelIsRememberedForEachTab() {
            // First tab: nothing kept yet, the panel stays as it is.
            compare(memory.move("a", false, ""), null)
            // Opened on a chat in a, then on to b (new: as it is), where it is closed.
            compare(memory.move("b", true, "chat-1"), null)
            // Back in a: open again with its chat; b was left closed.
            let kept = memory.move("a", false, "")
            compare(kept.shown, true); compare(kept.thread, "chat-1")
            kept = memory.move("b", true, "chat-1")
            compare(kept.shown, false)
            // The same tab told again changes nothing; no tab in front (Home) keeps what was.
            compare(memory.move("b", true, "x"), null)
            compare(memory.move("", false, ""), null)
            compare(memory.move("a", false, "").shown, true)
            // A chat moved into a tab closes the panel for the tab it left.
            memory.keep("a", false, "")
            memory.move("c", false, "")
            compare(memory.move("a", true, "").shown, false)
            // Tabs that are gone are forgotten.
            memory.prune(["a"])
            compare(Object.keys(memory.byTab), ["a"])
        }
        function test_answersAreSetInTheChosenTypeface() {
            const id = newChat("Typeface chat")
            const tab = createTemporaryObject(tabComponent, scene, {threadId: id, width: 600, height: 600})
            tryCompare(tab.controller, "threadId", id)
            const answer = visualChild(findChild(tab, "aiTabPanel"), "aiMessage-1")
            const system = answer.font.family
            compare(Theme.answerFont, "")
            // Only faces this computer has are offered; one that is not there is not taken.
            Theme.answerFont = "No Such Face"
            compare(Theme.answerFont, "")
            if (Theme.answerFonts.indexOf("Times New Roman") < 0) skip("Times New Roman is not installed here")
            Theme.answerFont = "Times New Roman"
            compare(researchStore.setting("ai.answerFont"), "Times New Roman")
            compare(answer.font.family, "Times New Roman")
            Theme.answerFont = ""
            compare(answer.font.family, system)
            // Every typeface here is offered, in order, without the system's private ones.
            verify(Theme.answerFonts.length > 5)
            verify(!Theme.answerFonts.some(function(f) { return f.charAt(0) === "." }))
            // Justified lines, and a size well beyond the interface's.
            compare(answer.horizontalAlignment, TextEdit.AlignLeft)
            Theme.answerJustify = true
            compare(answer.horizontalAlignment, TextEdit.AlignJustify)
            Theme.answerJustify = false
            const size = Theme.answerSize
            Theme.answerSize = Theme.textSize + 12
            compare(answer.font.pixelSize, Theme.textSize + 12)
            Theme.answerSize = Theme.textSize + 40
            compare(Theme.answerSize, Theme.textSize + 12)
            Theme.answerSize = size
        }
        function test_thePanelOffersToOpenAChatInATab() {
            const id = newChat("Panel chat")
            const controller = createTemporaryObject(controllerComponent, null)
            verify(controller.openThread(id))
            const panel = createTemporaryObject(panelComponent, scene, {controller: controller})
            const spy = createTemporaryObject(spyComponent, null)
            spy.target = panel; spy.signalName = "openInTabRequested"
            const button = visualChild(panel, "aiOpenInTab")
            tryCompare(button, "visible", true)
            button.clicked()
            compare(spy.count, 1)
            compare(spy.signalArguments[0][0], id)
            // The chat's menu has it too, for one chat.
            panel.openChatMenu([id], controller.thread, panel, 0, 0)
            const menu = findChild(panel, "aiThreadMenu")
            tryCompare(menu, "opened", true)
            const item = findChild(menu, "aiChatTab")
            verify(item.visible)
            item.triggered()
            compare(spy.count, 2)
            menu.close()
        }
    }
}
