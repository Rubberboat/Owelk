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
    App.AiRuns { id: sharedRuns }
    Component { id: controllerComponent; App.AiController { runs: sharedRuns } }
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
            // Bound to its conversation: no Threads, New chat or another tab.
            for (const name of ["aiThreadsButton", "aiNewThread", "aiOpenInTab"])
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
            tryCompare(view, "column", Theme.answerSize * 48)
            fuzzyCompare(view.inset, (view.width - view.column) / 2, 1)
            let answer = null
            tryVerify(function() { answer = visualChild(view, "aiMessage-1"); return !!answer && answer.width > 0 })
            compare(answer.width, view.column)
            compare(answer.font.pixelSize, Theme.answerSize)
            fuzzyCompare(answer.mapToItem(view, 0, 0).x, view.inset, 1)
            // Turned off, the conversation fills the tab; a narrow panel is never narrowed further.
            Theme.answerColumn = false
            tryVerify(function() { return view.column > Theme.answerSize * 48 })
            Theme.answerColumn = true
            tab.width = 400
            tryVerify(function() { return view.column <= 400 })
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
            let answer = null
            tryVerify(function() { answer = visualChild(findChild(tab, "aiTabPanel"), "aiMessage-1"); return !!answer })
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
        function test_theReadingGuideIsOneClickAway() {
            const controller = createTemporaryObject(controllerComponent, null)
            const panel = createTemporaryObject(panelComponent, scene, {controller: controller})
            // A new chat about a paper, nothing asked yet: x-or-b's Reading Guide button is there.
            controller.newThread(fixtureSource)
            const button = visualChild(panel, "aiReadingGuide")
            tryCompare(button, "visible", true)
            button.clicked()
            // It asks for the guide about that paper.
            compare(controller.spec.action, "guide")
            compare(controller.spec.label, "Reading Guide")
            verify(researchStore.sameSource(controller.spec.source, fixtureSource))
            compare(controller.actions.guide, "Reading Guide")
            // Without a paper there is no guide to make.
            controller.newThread("")
            verify(!controller.readingGuide(""))
        }
        // x-or-b's Reading Guide: an answer's <marks> are taken out of its text and shown as a card (adding them is AnnotationTest's).
        function test_aGuidesMarksShowAsACard() {
            verify(researchStore.rememberDocument(fixtureSource))
            const id = researchStore.createAiThread({title: "Guide", provider: "claude", model: "m", source: fixtureSource})
            made.push(id)
            researchStore.appendAiMessage(id, {role: "user", content: "Make a reading guide", display: "Reading Guide"})
            researchStore.appendAiMessage(id, {role: "assistant", content: "Read section 1 first.\n<marks>\n<mark page=\"1\" type=\"result\" "
                + "quote=\"Research finding 1.5: occlusion links observation to context.\">It links them.</mark>\n</marks>"})
            const controller = createTemporaryObject(controllerComponent, null)
            const panel = createTemporaryObject(panelComponent, scene, {controller: controller})
            verify(controller.openThread(id))
            const parts = controller.noteBlocks(controller.messages[1].content)
            compare(parts.marks.length, 1)
            compare(Number(parts.marks[0].page), 1)
            verify(parts.text.indexOf("<marks>") < 0)
            let card = null
            tryVerify(function() { card = visualChild(panel, "aiMarksCard-1"); return !!card && card.visible })
            // Readable: the quoted words in quotation marks, the comment in full.
            const quote = visualChild(card, "aiMarkQuote-0")
            verify(quote.text.indexOf("\u201cResearch finding 1.5") === 0)
            // The AI panel moves to the other dock from its title's right-click menu (this fork).
            panel.dockSide = "right"
            const spy = createTemporaryObject(spyComponent, null, {target: panel, signalName: "dockSideChosen"})
            findChild(panel, "aiMoveSide").triggered()
            compare(spy.signalArguments[0][0], "left")
        }
        // A note an answer proposes reads as the note will: its Markdown drawn, not stripped to plain lines.
        function test_aProposedNoteShowsItsMarkdown() {
            const id = researchStore.createAiThread({title: "Note", provider: "claude", model: "m"})
            made.push(id)
            researchStore.appendAiMessage(id, {role: "user", content: "Write a note", display: "Write a note"})
            researchStore.appendAiMessage(id, {role: "assistant", content: "Here.\n<note_new title=\"Big picture\">\n## Idea\n- **Occlusion** links observation\n</note_new>"})
            const controller = createTemporaryObject(controllerComponent, null)
            const panel = createTemporaryObject(panelComponent, scene, {controller: controller})
            verify(controller.openThread(id))
            let body = null
            tryVerify(function() { body = visualChild(panel, "aiNoteBody"); return !!body && body.visible })
            const text = body.children[0]
            verify(text.text.indexOf("<b>") >= 0 || text.text.indexOf("font-weight") >= 0, "bold drawn")
            verify(text.text.indexOf("**") < 0)
        }
        // x-or-b's f9c1d66: each chat keeps what was typed in it; another chat in the same view shows its own.
        function test_eachChatKeepsItsUnsentQuestion() {
            const a = newChat("First"), b = newChat("Second")
            const tab = createTemporaryObject(tabComponent, scene, {threadId: a, width: 500, height: 600})
            tryCompare(tab.controller, "threadId", a)
            let box = null
            tryVerify(function() { box = visualChild(findChild(tab, "aiTabPanel"), "aiQuestion"); return !!box })
            box.text = "half a question about the first"
            tab.threadId = b
            tryCompare(tab.controller, "threadId", b)
            tryCompare(box, "text", "")
            box.text = "for the second"
            tab.threadId = a
            tryCompare(tab.controller, "threadId", a)
            tryCompare(box, "text", "half a question about the first")
            tab.threadId = b
            tryCompare(box, "text", "for the second")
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
        }
    }
}
