import QtQuick
import QtQuick.Controls
import Owelk.Ui

// A picture pet: one of the reader's own pictures in a small window that floats above other apps, like the
// cat (Pets window, from any pet's menu or Settings › Appearance). It shows a face for each moment: held while
// dragged, poked when clicked, talking (happy, worried, a break) with something to say, thinking while an answer
// is written, sleepy after a quiet while, else its usual face; a moment without faces of its own shows talking's
// for news, else the usual face, else its profile picture. Of several faces one is picked each time, or they take
// turns; an animated GIF moves by itself. A click moves only the pet; a double click brings Owelk forward (at what
// the bubble says). Only the first pet out says things in a bubble; the others show them on their faces.
Window {
    id: pet
    objectName: "petPictureWindow"
    signal openRequested()
    signal threadRequested(string threadId)
    signal forYouRequested()
    signal pdfsDropped(var urls)
    signal explainRequested(string text)
    signal petsRequested()
    property string petId: ""
    // Its place among the pets out, for where it first stands.
    property int index: 0
    // The first pet out: it says things in a bubble.
    property bool speaks: true
    property QtObject ai: null
    property QtObject forYou: null
    // Owelk in front with a document: minutes of reading are counted for a break.
    property bool reading: false
    property bool ownerActive: Qt.application.state === Qt.ApplicationActive
    // A minute, in milliseconds (tests shorten it).
    property real minute: 60000
    // Its record (DesktopPet.pet), read again when the pets change.
    property var record: DesktopPet.pet(petId)
    Connections { target: DesktopPet; function onPetsChanged() { pet.record = DesktopPet.pet(pet.petId) } }
    readonly property var faces: record && record.faces ? record.faces : ({})
    readonly property url profile: record && record.profile ? record.profile : ""
    readonly property bool hasProfile: profile.toString().length > 0

    function received(urls, text) {
        const pdfs = (urls || []).filter(function(url) { return /^file:.*\.pdf$/i.test(String(url)) })
        if (pdfs.length) { pdfsDropped(pdfs); return true }
        const words = String(text || "").trim()
        if (!words.length) return false
        explainRequested(words)
        return true
    }

    // ---- what it says ----
    // {text, mood, ttl} with thread, forYou, writing or reminder, as the cat's.
    property var message: null
    onOwnerActiveChanged: {
        if (ownerActive) { if (message && !message.reminder) message = null }
        else if (writing && !message) sayWriting()
    }
    function say(next) {
        if (DesktopPet.dormant) return
        if (ownerActive && !next.reminder) return
        message = next
        stir()
        if (!next.writing) hop.restart()
    }
    function sayWriting() {
        const threads = Object.keys(answering).map(function(request) { return answering[request] })
        if (threads.length) say({text: "답변 쓰는 중…", thread: threads[threads.length - 1], writing: true, ttl: 0})
    }
    function act() {
        const m = message
        message = null
        if (!m || m.reminder) return
        if (m.thread) threadRequested(m.thread)
        else if (m.forYou) forYouRequested()
        else openRequested()
    }
    // A click moves only the pet (its poked face, a hop); a break reminder goes. Owelk stays where it is.
    function tapped() {
        if (message && message.reminder) message = null
        poke()
    }
    function doubleTapped() {
        if (message && !message.reminder) act()
        else openRequested()
    }
    Timer { id: bubbleClock; interval: pet.message && pet.message.ttl ? pet.message.ttl : 8000; onTriggered: pet.message = null }
    onMessageChanged: if (message && message.ttl) bubbleClock.restart()
    property var answering: ({})
    readonly property bool writing: Object.keys(answering).length > 0
    Connections {
        target: pet.ai
        ignoreUnknownSignals: true
        function onStarted(request, threadId) {
            const next = Object.assign({}, pet.answering); next[request] = threadId; pet.answering = next
            pet.sayWriting()
        }
        function onFinished(request) {
            const thread = pet.answering[request]
            if (thread === undefined) return
            pet.settle(request)
            pet.say({text: "답변이 준비됐어요!", mood: "happy", thread: thread, ttl: 8000})
        }
        function onFailed(request, error) {
            const thread = pet.answering[request]
            if (thread === undefined) return
            pet.settle(request)
            pet.say({text: "AI가 답하지 못했어요", mood: "worried", thread: thread, ttl: 8000})
        }
    }
    function settle(request) {
        const next = Object.assign({}, answering); delete next[request]; answering = next
        if (message && message.writing && !writing) message = null
    }
    property int knownPapers: 0
    onForYouChanged: knownPapers = forYou && forYou.items ? forYou.items.length : 0
    Connections {
        target: pet.forYou
        ignoreUnknownSignals: true
        function onChanged() {
            const count = pet.forYou.items.length
            if (count > pet.knownPapers) pet.say({text: "For You에 새 논문 " + (count - pet.knownPapers) + "편", mood: "happy", forYou: true, ttl: 8000})
            pet.knownPapers = count
        }
    }
    // A break after DesktopPet.breakMinutes of reading (the pet that speaks counts them).
    property int readMinutes: 0
    Timer {
        objectName: "pictureReadingClock"
        interval: pet.minute; repeat: true
        running: pet.reading && pet.speaks && DesktopPet.breakMinutes > 0 && !DesktopPet.dormant
        onTriggered: {
            pet.readMinutes = pet.readMinutes + 1
            if (pet.readMinutes < DesktopPet.breakMinutes) return
            pet.readMinutes = 0
            pet.say({text: DesktopPet.breakMinutes + "분 읽었어요. 잠깐 쉴까요?", reminder: true, ttl: 6000})
        }
    }
    Timer { interval: 5 * pet.minute; running: !pet.reading; onTriggered: { pet.readMinutes = 0; if (pet.message && pet.message.reminder) pet.message = null } }

    // ---- its face ----
    readonly property string mood: held ? "held" : poking ? "poke"
        : message && !message.writing ? (message.mood || (message.reminder ? "rest" : "talk"))
        : writing ? "think" : sleepy ? "sleepy" : "usual"
    function faceName(name) {
        if (faces[name]) return name
        if (["happy", "worried", "rest"].indexOf(name) >= 0 && faces.talk) return "talk"
        return faces.usual ? "usual" : ""
    }
    readonly property string faceShown: faceName(mood)
    readonly property var face: faces[faceShown] || null
    // Of several faces: another one each time the moment comes ("random"), or the next one, also every so often
    // while it lasts ("cycle"); each moment goes on from its last face.
    property int frame: 0
    property var lastFrames: ({})
    function pickFrame() {
        const name = faceShown, set = faces[name], count = set ? set.frames.length : 0
        const last = lastFrames[name]
        let next = 0
        if (count > 1 && set.mode === "cycle") next = last === undefined ? 0 : (last + 1) % count
        else if (count > 1 && last === undefined) next = Math.floor(Math.random() * count)
        else if (count > 1) next = (last + 1 + Math.floor(Math.random() * (count - 1))) % count
        if (name) lastFrames[name] = next
        frame = next
    }
    onFaceShownChanged: pickFrame()
    onFacesChanged: pickFrame()
    Timer {
        objectName: "petFaceTurn"
        interval: 600; repeat: true
        running: pet.visible && !DesktopPet.dormant && !!pet.face && pet.face.mode === "cycle" && pet.face.frames.length > 1
        onTriggered: { pet.frame = (pet.frame + 1) % pet.face.frames.length; pet.lastFrames[pet.faceShown] = pet.frame }
    }
    readonly property var current: face ? face.frames[Math.min(frame, face.frames.length - 1)] : null
    readonly property url shown: current ? current.url : profile
    readonly property bool animated: !!current && !!current.animated
    // As wide as its widest face (the profile picture when it has none), so each stands the same height at the
    // bottom middle.
    readonly property real aspect: {
        const clamp = function(a) { return Math.max(.3, Math.min(1.6, a || 1)) }
        let widest = 0
        for (const name in faces) for (const f of faces[name].frames) widest = Math.max(widest, clamp(f.aspect))
        return widest > 0 ? widest : pet.hasProfile ? clamp(record.profileAspect) : 1
    }
    // Sleepy after half an hour with nothing (ten minutes late at night).
    property bool sleepy: false
    function stir() {
        sleepy = false
        idleClock.interval = (new Date().getHours() < 6 ? 10 : 30) * minute
        idleClock.restart()
    }
    Timer { id: idleClock; onTriggered: pet.sleepy = true }
    property bool poking: false
    function poke() { poking = true; pokeFace.restart(); hop.restart(); stir() }
    Timer { id: pokeFace; interval: 1500; onTriggered: pet.poking = false }

    // ---- the window ----
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint | Qt.WindowDoesNotAcceptFocus
    transientParent: null
    color: "transparent"
    title: record && record.name ? record.name : "Owelk"
    palette.window: Theme.sidebar
    palette.windowText: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.onAccent
    palette.button: Theme.control
    palette.buttonText: Theme.text
    palette.text: Theme.text
    palette.base: Theme.content
    // Room above the picture for a hop.
    readonly property int headroom: 14
    height: DesktopPet.height + headroom
    width: Math.max(40, Math.round(DesktopPet.height * aspect))
    Component.onCompleted: {
        knownPapers = forYou && forYou.items ? forYou.items.length : 0
        DesktopPet.prepare(pet)
        const at = DesktopPet.placeFor(petId, width, height, index)
        x = at.x; y = at.y
        visible = true
        DesktopPet.floatEverywhere(pet)
        pickFrame()
        stir()
        fitLater.restart()
    }
    onVisibleChanged: if (visible) { DesktopPet.floatEverywhere(pet); fitLater.restart() }
    onWidthChanged: fitLater.restart()
    onHeightChanged: fitLater.restart()
    onShownChanged: fitLater.restart()

    // Clicks on the transparent parts go to whatever is behind it; worked out again when the face changes.
    function fitClicks() {
        if (!visible) return
        content.grabToImage(function(result) {
            DesktopPet.letClicksThrough(pet, result.image, Qt.size(pet.width, pet.height), 0)
        }, Qt.size(Math.max(1, Math.round(width / 2)), Math.max(1, Math.round(height / 2))))
    }
    Timer { id: fitLater; interval: 200; onTriggered: pet.fitClicks() }

    Item {
        id: content
        objectName: "petPictureContent"
        width: pet.width; height: pet.height
        Item {
            id: art
            y: pet.headroom
            width: pet.width; height: DesktopPet.height
            transform: [Translate { id: lift }, Translate { id: bob }]
            scale: drop.containsDrag ? 1.06 : 1
            transformOrigin: Item.Bottom
            Behavior on scale { NumberAnimation { duration: 120 } }
            Image {
                objectName: "petPicture"
                anchors.fill: parent
                visible: !pet.animated
                // From the face itself, so a moment's change never hands an animation to it (or the reverse).
                source: Screen.width <= 0 ? "" : pet.current ? (pet.current.animated ? "" : pet.current.url) : pet.profile
                fillMode: Image.PreserveAspectFit
                verticalAlignment: Image.AlignBottom
                sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
                asynchronous: true
                onStatusChanged: if (status === Image.Ready) fitLater.restart()
            }
            // An animation shows only the part its frames draw (crop, 0-1 of its size), standing at the bottom middle.
            Item {
                id: moving
                objectName: "petAnimationArea"
                readonly property var crop: pet.current && pet.current.crop ? pet.current.crop : ({x: 0, y: 0, width: 1, height: 1})
                readonly property real partAspect: pet.current ? pet.current.aspect : 1
                readonly property real shownHeight: Math.min(parent.height, parent.width / Math.max(.01, partAspect))
                visible: pet.animated
                clip: true
                width: shownHeight * partAspect; height: shownHeight
                x: (parent.width - width) / 2; y: parent.height - height
                AnimatedImage {
                    objectName: "petAnimation"
                    width: moving.width / moving.crop.width; height: moving.height / moving.crop.height
                    x: -moving.crop.x * width; y: -moving.crop.y * height
                    source: pet.current && pet.current.animated ? pet.current.url : ""
                    // Once loaded too: a picture that stopped by itself leaves it stopped.
                    playing: moving.visible && !DesktopPet.dormant && status === AnimatedImage.Ready
                    fillMode: Image.Stretch
                    asynchronous: true
                    onStatusChanged: if (status === Image.Ready) fitLater.restart()
                }
            }
        }
    }
    DropArea {
        id: drop
        anchors.fill: parent
        onDropped: function(event) { if (pet.received(event.urls, event.hasText ? event.text : "")) event.acceptProposedAction() }
    }
    SequentialAnimation {
        id: hop
        NumberAnimation { target: lift; property: "y"; to: -pet.headroom; duration: 140; easing.type: Easing.OutQuad }
        NumberAnimation { target: lift; property: "y"; to: 0; duration: 360; easing.type: Easing.OutBounce }
    }
    // A slow bob only while an answer is being written.
    SequentialAnimation {
        objectName: "petBob"
        running: pet.writing && pet.visible && !DesktopPet.dormant
        loops: Animation.Infinite
        onRunningChanged: if (!running) bob.y = 0
        NumberAnimation { target: bob; property: "y"; to: -4; duration: 600; easing.type: Easing.InOutSine }
        NumberAnimation { target: bob; property: "y"; to: 0; duration: 600; easing.type: Easing.InOutSine }
    }

    // ---- held: the system moves the window (where it cannot, the window follows the pointer) ----
    property bool held: false
    property bool followByHand: false
    property point dragCursor
    property point dragWindow
    property real movedAt: 0
    function beginDrag(cursor) {
        held = true
        dragCursor = cursor
        dragWindow = Qt.point(x, y)
        stir()
    }
    function dropped() {
        if (!held) return
        held = false
        movedAt = Date.now()
        DesktopPet.rememberFor(petId, x, y)
    }
    // The button coming up ends it (the release may not reach the window). Tests turn this off.
    property bool followPointer: true
    Timer {
        interval: 100; repeat: true
        running: pet.held && pet.followPointer
        onTriggered: if (!DesktopPet.leftButtonDown()) pet.dropped()
    }
    FrameAnimation {
        running: pet.held && pet.followPointer && pet.followByHand
        onTriggered: {
            const cursor = DesktopPet.cursor()
            DesktopPet.move(pet, pet.dragWindow.x + cursor.x - pet.dragCursor.x, pet.dragWindow.y + cursor.y - pet.dragCursor.y)
        }
    }
    property point pressCursor
    DragHandler {
        objectName: "petPictureMove"
        target: null
        onActiveChanged: {
            if (active) {
                pet.beginDrag(pet.pressCursor)
                pet.followByHand = pet.startSystemMove() === false
            } else pet.dropped()
        }
    }
    TapHandler {
        objectName: "petPictureTap"
        onPressedChanged: if (pressed) pet.pressCursor = DesktopPet.cursor()
        onTapped: if (Date.now() - pet.movedAt > 600) pet.tapped()
        onDoubleTapped: pet.doubleTapped()
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu.popup() }
    Menu {
        id: menu
        objectName: "petPictureMenu"
        popupType: Popup.Window
        // Its window, like the pet's, does not bring Owelk forward when a choice is clicked (Open Owelk does).
        onOpened: DesktopPet.floatEverywhere(contentItem.Window.window)
        palette.windowText: Theme.text
        palette.text: Theme.text
        palette.buttonText: Theme.text
        palette.highlight: Theme.accent
        palette.highlightedText: Theme.onAccent
        MenuItem { text: "Open Owelk"; onTriggered: pet.openRequested() }
        MenuItem { objectName: "petPicturePets"; text: "Pets…"; onTriggered: pet.petsRequested() }
        MenuItem { objectName: "petPictureHide"; text: "Hide " + pet.title; onTriggered: DesktopPet.setPetOn(pet.petId, false) }
    }

    // The bubble, in its own window above the pet (below it near the top of the screen), only for the pet that
    // speaks. A double click does what it says; the right button dismisses it.
    Window {
        id: bubble
        objectName: "petPictureBubble"
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint | Qt.WindowDoesNotAcceptFocus
        transientParent: null
        color: "transparent"
        title: pet.title
        readonly property bool wanted: pet.speaks && pet.message !== null && pet.visible && !DesktopPet.dormant
        property string said: ""
        visible: wanted || card.opacity > 0
        width: card.width + 4; height: card.height + 4
        readonly property bool below: pet.y - height - 2 < (pet.screen ? pet.screen.virtualY : 0)
        x: Math.round(Math.min(Math.max(pet.x + pet.width / 2 - width / 2, (pet.screen ? pet.screen.virtualX : 0) + 4), (pet.screen ? pet.screen.virtualX + pet.screen.width : 4000) - width - 4))
        y: below ? pet.y + pet.height + 4 : pet.y - height + pet.headroom
        Component.onCompleted: DesktopPet.prepare(bubble)
        onVisibleChanged: if (visible) DesktopPet.floatEverywhere(bubble)
        Connections { target: pet; function onMessageChanged() { if (pet.message) bubble.said = pet.message.text } }
        Rectangle {
            id: card
            x: 2; y: 2
            width: Math.min(260, words.implicitWidth + 24); height: words.implicitHeight + 16
            radius: Theme.radiusLarge
            color: Theme.raised
            border.color: Theme.border
            opacity: bubble.wanted ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.InOutQuad } }
            Label {
                id: words
                objectName: "petPictureBubbleText"
                x: 12; y: 8; width: parent.width - 24
                text: pet.message ? pet.message.text : bubble.said
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                color: Theme.text
            }
        }
        TapHandler { objectName: "petPictureBubbleTap"; onDoubleTapped: pet.act() }
        TapHandler { acceptedButtons: Qt.RightButton; onTapped: pet.message = null }
    }
}
