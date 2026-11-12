import QtQuick
import QtQuick.Controls
import QtTest
import Owelk.Ui
import "../qml" as App

// An AI chat in a window of its own: it opens on the chat asked for, shows its messages, and offers the chat's
// Threads and menu as the panel does (without a button for another window).
Item {
    id: scene
    width: 700; height: 700
    Component { id: windowComponent; App.AiThreadWindow { } }
    Component { id: panelComponent; App.AiPanel { width: 420; height: 620 } }
    Component { id: controllerComponent; App.AiController { } }
    Component { id: spyComponent; SignalSpy { } }
    TestCase {
        name: "AiThreadWindow"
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
        function test_aChatOpensInItsOwnWindowAndKeepsItsTitle() {
            const id = newChat("Sky chat")
            const w = createTemporaryObject(windowComponent, null, {threadId: id})
            verify(w !== null)
            tryCompare(w.controller, "threadId", id)
            compare(w.controller.messages.length, 2)
            verify(w.title.indexOf("Sky chat") === 0)
            const panel = findChild(w.contentItem, "aiWindowPanel")
            verify(panel !== null)
            compare(panel.inWindow, true)
            // A window does not offer another window; the Threads are one click back.
            verify(!visualChild(panel, "aiOpenInWindow").visible)
            const back = visualChild(panel, "aiThreadsButton")
            verify(back.visible)
            back.clicked()
            tryCompare(panel, "showingThreads", true)
            // Closing says so (Main forgets the window).
            const closed = createTemporaryObject(spyComponent, null)
            closed.target = w; closed.signalName = "closed"
            w.close()
            compare(closed.count, 1)
        }
        function test_thePanelOffersToOpenAChatInAWindow() {
            const id = newChat("Panel chat")
            const controller = createTemporaryObject(controllerComponent, null)
            verify(controller.openThread(id))
            const panel = createTemporaryObject(panelComponent, scene, {controller: controller})
            const spy = createTemporaryObject(spyComponent, null)
            spy.target = panel; spy.signalName = "openInWindowRequested"
            const button = visualChild(panel, "aiOpenInWindow")
            tryCompare(button, "visible", true)
            button.clicked()
            compare(spy.count, 1)
            compare(spy.signalArguments[0][0], id)
            // The chat's menu has it too, for one chat.
            panel.openChatMenu([id], controller.thread, panel, 0, 0)
            const menu = findChild(panel, "aiThreadMenu")
            tryCompare(menu, "opened", true)
            const item = findChild(menu, "aiChatWindow")
            verify(item.visible)
            item.triggered()
            compare(spy.count, 2)
            menu.close()
        }
    }
}
