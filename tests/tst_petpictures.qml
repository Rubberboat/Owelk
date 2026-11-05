import QtQuick
import QtQuick.Controls
import QtTest
import Owelk.Ui
import "../qml" as App

// Picture pets: the reader's own pictures as pets beside the cat (up to three out), a face for each moment, the
// Pets window, and the background picture behind Home and the pages.
Item {
    width: 400; height: 300
    Component { id: pictureComponent; App.PetPictureWindow {} }
    Component { id: petsComponent; App.PetsWindow {} }
    Component { id: layerComponent; App.PictureLayer { width: 400; height: 300 } }
    SignalSpy { id: openSpy; signalName: "openRequested" }
    SignalSpy { id: threadSpy; signalName: "threadRequested" }
    QtObject {
        id: fakeAi
        signal started(int request, string threadId, string provider, string model, bool truncated)
        signal finished(int request, string text, var details)
        signal failed(int request, string error)
    }
    QtObject { id: fakeForYou; property var items: []; signal changed() }
    TestCase {
        name: "PicturePets"
        when: windowShown
        property var made: []
        function cleanup() {
            for (const id of made) DesktopPet.removePet(id)
            made = []
            DesktopPet.setPetOn("cat", true)
            DesktopPet.enabled = false
            DesktopPet.clearBackdrop()
        }
        function newPet(name) {
            const id = DesktopPet.addPet(name)
            verify(id.length > 0)
            made.push(id)
            return id
        }
        function test_picturePetsKeepTheirPicturesAndAtMostThreeAreOut() {
            compare(DesktopPet.pets[0].id, "cat")
            compare(DesktopPet.pets[0].kind, "cat")
            verify(!DesktopPet.removePet("cat"), "the cat is only turned off")
            const id = newPet("Ronnie")
            let pet = DesktopPet.pet(id)
            compare(pet.name, "Ronnie"); compare(pet.kind, "picture")
            verify(pet.on)
            verify(!pet.pictured)
            verify(DesktopPet.petsOut.indexOf(id) < 0, "out once it has a picture")
            // An animated GIF stays one (it keeps moving); stills are kept as PNG with their transparency.
            compare(DesktopPet.addPetFaces(id, "usual", [testInput.pictureFixture("work.gif", 0, 0, false)]), 1)
            compare(DesktopPet.addPetFaces(id, "think", [testInput.pictureFixture("pose-a.png", 120, 200, true),
                                                          testInput.pictureFixture("pose-b.png", 200, 120, true)]), 2)
            pet = DesktopPet.pet(id)
            verify(pet.pictured)
            compare(DesktopPet.petsOut, ["cat", id])
            const gif = pet.faces.usual.frames[0]
            verify(gif.animated)
            verify(String(gif.url).endsWith(".gif"))
            verify(String(gif.url).indexOf(researchStore.dataDirectory) >= 0, "kept in the data folder")
            compare(pet.faces.think.frames.length, 2)
            verify(!pet.faces.think.frames[0].animated)
            verify(String(pet.faces.think.frames[0].url).endsWith(".png"))
            // Trimmed to what is drawn (the fixture's middle half across, three quarters down), so it stands on the
            // bottom of its window: 60×150 of 120×200.
            fuzzyCompare(pet.faces.think.frames[0].aspect, .4, .01)
            verify(!pet.faces.think.frames[0].lifted, "already cut out")
            compare(pet.faces.think.mode, "random")
            DesktopPet.setPetFaceMode(id, "think", "cycle")
            compare(DesktopPet.pet(id).faces.think.mode, "cycle")
            // An animated cut-out keeps its file and shows only the part its frames draw: a 10×10 square at x 2 and
            // at x 8 of 20×20, so x 2 to 18 and y 4 to 14.
            compare(DesktopPet.addPetFaces(id, "happy", [testInput.pictureFixture("cut-move.gif", 0, 0, false)]), 1)
            const moving = DesktopPet.pet(id).faces.happy.frames[0]
            verify(moving.animated)
            fuzzyCompare(moving.crop.x, .1, .001); fuzzyCompare(moving.crop.y, .2, .001)
            fuzzyCompare(moving.crop.width, .8, .001); fuzzyCompare(moving.crop.height, .5, .001)
            fuzzyCompare(moving.aspect, 1.6, .01)
            fuzzyCompare(moving.imageAspect, 1, .01)
            // A photo with a background: cut out to its subject where the system can (macOS 14 and later), the
            // photo kept to go back to; elsewhere it stays the photo.
            compare(DesktopPet.addPetFaces(id, "sleepy", [testInput.pictureFixture("photo-face.png", 120, 90, false)]), 1)
            const photo = DesktopPet.pet(id).faces.sleepy.frames[0]
            if (!DesktopPet.liftsPhotos) {
                verify(String(photo.url).endsWith(".jpg"))
                verify(!photo.lifted)
                fuzzyCompare(photo.aspect, 120 / 90, .01)
                // Nothing to go back to.
                DesktopPet.useOriginalFace(id, "sleepy", 0)
                compare(String(DesktopPet.pet(id).faces.sleepy.frames[0].url), String(photo.url))
            }
            // A photo for its profile (kept as JPEG). The first one is the background too, while there is none.
            DesktopPet.clearBackdrop()
            verify(DesktopPet.setPetProfile(id, testInput.pictureFixture("profile.png", 300, 400, false)))
            pet = DesktopPet.pet(id)
            verify(String(pet.profile).endsWith(".jpg"))
            if (!DesktopPet.liftsPhotos) {
                verify(!pet.profileLifted)
                DesktopPet.useOriginalProfile(id)
                compare(String(DesktopPet.pet(id).profile), String(pet.profile), "nothing to go back to")
            }
            const background = DesktopPet.backdrop.toString()
            verify(background.length > 0)
            verify(!DesktopPet.backdropCutout)
            fuzzyCompare(DesktopPet.backdropAspect, .75, .01)
            verify(DesktopPet.setPetProfile(id, testInput.pictureFixture("profile2.png", 300, 400, false)))
            compare(DesktopPet.backdrop.toString(), background, "a background already chosen stays")
            verify(!DesktopPet.setPetProfile(id, Qt.resolvedUrl("tst_petpictures.qml")), "not a picture")
            // Up to six for a moment.
            const many = []
            for (let i = 0; i < 8; ++i) many.push(testInput.pictureFixture("poke-" + i + ".png", 40, 40, true))
            compare(DesktopPet.addPetFaces(id, "poke", many), 6)
            const gone = DesktopPet.pet(id).faces.poke.frames[0].url
            DesktopPet.removePetFace(id, "poke", 0)
            compare(DesktopPet.pet(id).faces.poke.frames.length, 5)
            verify(!testInput.fileExists(gone), "its file goes too")
            // Three out at once: a fourth waits.
            const second = newPet("Arnold"), third = newPet("Third")
            verify(DesktopPet.pet(second).on)
            verify(!DesktopPet.pet(third).on, "the cat, Ronnie and Arnold are on")
            verify(!DesktopPet.setPetOn(third, true))
            verify(DesktopPet.setPetOn("cat", false))
            verify(DesktopPet.setPetOn(third, true))
            compare(DesktopPet.petsOut, [id], "the others have no pictures yet")
            verify(DesktopPet.renamePet(id, "Ronnie Coleman"))
            compare(DesktopPet.pet(id).name, "Ronnie Coleman")
            // Removed, its pictures go.
            const kept = DesktopPet.pet(id).faces.usual.frames[0].url
            verify(DesktopPet.removePet(id))
            made.splice(made.indexOf(id), 1)
            verify(!testInput.fileExists(kept))
            compare(Object.keys(DesktopPet.pet(id)).length, 0)
        }
        function test_aPicturePetShowsTheFaceForEachMoment() {
            const id = newPet("Faces")
            const usual = testInput.pictureFixture("usual.png", 100, 160, true)
            DesktopPet.addPetFaces(id, "usual", [usual])
            const pet = createTemporaryObject(pictureComponent, null, {petId: id, ai: fakeAi, forYou: fakeForYou, ownerActive: false, followPointer: false})
            verify(pet !== null)
            tryCompare(pet, "visible", true)
            compare(pet.mood, "usual")
            compare(String(pet.shown), String(DesktopPet.pet(id).faces.usual.frames[0].url))
            verify(!pet.animated)
            // As wide as its pictures (trimmed to what they draw: 50×120 of 100×160), as tall as the pets' size.
            compare(pet.height, DesktopPet.height + pet.headroom)
            compare(pet.width, Math.max(40, Math.round(DesktopPet.height * 50 / 120)))
            // Clicked: its poked face, else the usual one; a click opens nothing.
            openSpy.target = pet; openSpy.clear()
            findChild(pet, "petPictureTap").tapped(null, Qt.LeftButton)
            compare(pet.mood, "poke")
            compare(pet.faceShown, "usual")
            compare(openSpy.count, 0)
            DesktopPet.addPetFaces(id, "poke", [testInput.pictureFixture("poked.png", 100, 160, true)])
            tryCompare(pet, "faceShown", "poke")
            compare(String(pet.shown), String(DesktopPet.pet(id).faces.poke.frames[0].url))
            tryCompare(pet, "poking", false, 3000)
            // An answer being written: thinking (an animated face moves, only its drawn part shown, standing at the
            // bottom middle).
            DesktopPet.addPetFaces(id, "think", [testInput.pictureFixture("cut-think.gif", 0, 0, false)])
            fakeAi.started(5, "thread-5", "codex", "model", false)
            compare(pet.mood, "think")
            tryCompare(pet, "faceShown", "think")
            verify(pet.animated)
            const animation = findChild(pet, "petAnimation"), area = findChild(pet, "petAnimationArea")
            verify(animation.playing)
            compare(pet.width, Math.round(DesktopPet.height * 1.6), "as wide as its widest face")
            // (The window grows first, then what is in it.)
            tryVerify(function() { return Math.abs(area.height - DesktopPet.height) <= 1 })
            fuzzyCompare(area.width, DesktopPet.height * 1.6, 1)
            verify(area.clip)
            fuzzyCompare(animation.width, area.width / .8, 1)
            fuzzyCompare(animation.height, area.height / .5, 1)
            fuzzyCompare(animation.x, -.1 * animation.width, 1)
            fuzzyCompare(animation.y, -.2 * animation.height, 1)
            // Done: happy, else talking's face, else the usual one; only a double click opens the answer.
            fakeAi.finished(5, "the answer", {})
            compare(pet.mood, "happy")
            compare(pet.faceShown, "usual")
            DesktopPet.addPetFaces(id, "talk", [testInput.pictureFixture("talk.png", 100, 160, true)])
            tryCompare(pet, "faceShown", "talk")
            threadSpy.target = pet; threadSpy.clear()
            findChild(pet, "petPictureTap").tapped(null, Qt.LeftButton)
            compare(threadSpy.count, 0)
            pet.poking = false
            findChild(pet, "petPictureTap").doubleTapped(null, Qt.LeftButton)
            compare(threadSpy.count, 1)
            compare(threadSpy.signalArguments[0][0], "thread-5")
            compare(pet.message, null)
            // Held: its held face from the press to the release.
            DesktopPet.addPetFaces(id, "held", [testInput.pictureFixture("held.png", 100, 160, true)])
            pet.beginDrag(Qt.point(0, 0))
            compare(pet.mood, "held")
            tryCompare(pet, "faceShown", "held")
            pet.dropped()
            compare(pet.mood, "usual")
            // Only the first pet out says things in a bubble; the others show it on their faces.
            pet.speaks = false
            fakeAi.started(6, "thread-6", "codex", "model", false)
            fakeAi.finished(6, "", {})
            compare(pet.mood, "happy")
            verify(!findChild(pet, "petPictureBubble").wanted)
            pet.speaks = true
            verify(findChild(pet, "petPictureBubble").wanted)
            compare(findChild(pet, "petPictureBubbleText").text, "답변이 준비됐어요!")
            // Hide puts only this pet away.
            DesktopPet.enabled = true
            findChild(pet, "petPictureHide").triggered()
            verify(!DesktopPet.pet(id).on)
            compare(DesktopPet.enabled, true)
        }
        function test_findingPicturesSpreadsThemOverAPetsMoments() {
            DesktopPet.enabled = true
            const window = createTemporaryObject(petsComponent, null)
            window.show()
            tryCompare(window, "visible", true)
            function inside(name) { return findChild(window.contentItem, name) }
            // The cat has no pictures to find; a picture pet does.
            verify(!inside("petsFind").visible)
            inside("petsNewName").text = "Finder"
            inside("petsAdd").clicked()
            const pet = DesktopPet.pets.find(function(p) { return p.name === "Finder" })
            made.push(pet.id)
            tryCompare(inside("petsFind"), "visible", true)
            verify(inside("petsFindQuery").placeholderText === "Finder")
            verify(!inside("petsFindKey") || !inside("petsFindKey").visible) // the key is asked for with GIFs only
            const files = []
            for (let i = 0; i < 6; ++i) files.push(testInput.pictureFixture("find-" + i + ".png", 90, 120, true))
            inside("petsFind").place(files, "spread")
            const made2 = DesktopPet.pet(pet.id)
            verify(made2.profile.toString().length > 0)
            compare(made2.faces.usual.frames.length, 2)
            compare(Object.keys(made2.faces).length, 5) // usual, talk, happy, think, worried: one each after the profile
            // One place: the third picture as Happy's face.
            inside("petsFind").place([testInput.pictureFixture("find-h.png", 90, 120, true)], "happy")
            compare(DesktopPet.pet(pet.id).faces.happy.frames.length, 2)
            inside("petsFind").place([testInput.pictureFixture("find-p.png", 90, 120, true)], "profile")
        }
        function test_thePetsWindowTurnsPetsOnAndMakesOne() {
            DesktopPet.enabled = true
            const window = createTemporaryObject(petsComponent, null)
            window.show()
            tryCompare(window, "visible", true)
            // (Rows a Repeater makes are found through the window's items.)
            function inside(name) { return findChild(window.contentItem, name) }
            compare(window.chosen, "cat")
            verify(!inside("petsPictures").visible)
            // A new picture pet: made and chosen; its pictures below.
            inside("petsNewName").text = "Ronnie"
            inside("petsAdd").clicked()
            const pet = DesktopPet.pets.find(function(p) { return p.name === "Ronnie" })
            verify(pet !== undefined)
            made.push(pet.id)
            compare(window.chosen, pet.id)
            tryCompare(inside("petsPictures"), "visible", true)
            compare(inside("petsNewName").text, "")
            DesktopPet.addPetFaces(pet.id, "usual", [testInput.pictureFixture("w-usual.png", 80, 120, true), testInput.pictureFixture("w-usual2.png", 80, 120, true)])
            tryVerify(function() { return inside("petsFace-usual-1") !== null })
            verify(inside("petsFaceMode-usual").visible)
            // Its profile can be the background (the first one is, while there is none).
            verify(!inside("petsBackdrop").enabled)
            verify(DesktopPet.setPetProfile(pet.id, testInput.pictureFixture("w-profile.png", 90, 120, true)))
            verify(DesktopPet.backdrop.toString().length > 0)
            DesktopPet.clearBackdrop()
            tryVerify(function() { return inside("petsBackdrop").enabled })
            inside("petsBackdrop").clicked()
            verify(DesktopPet.backdrop.toString().length > 0)
            verify(DesktopPet.backdropCutout)
            // Switches: the cat off; with three on, a fourth cannot be.
            const catSwitch = inside("petsOn-cat")
            catSwitch.toggle(); catSwitch.toggled()
            verify(!DesktopPet.pet("cat").on)
            verify(DesktopPet.setPetOn("cat", true))
            const second = DesktopPet.addPet("Two"), third = DesktopPet.addPet("Three")
            made.push(second); made.push(third)
            verify(DesktopPet.pet(second).on)
            verify(!DesktopPet.pet(third).on)
            tryVerify(function() { const s = inside("petsOn-" + third); return s !== null && !s.enabled })
            // Removed from the window: asked first.
            inside("petsRemove").clicked()
            const ask = inside("petsRemoveDialog")
            tryCompare(ask, "opened", true)
            ask.accept()
            verify(Object.keys(DesktopPet.pet(pet.id)).length === 0)
            made.splice(made.indexOf(pet.id), 1)
            compare(window.chosen, "cat")
        }
        function test_theBackgroundPictureStandsOrFills() {
            const layer = createTemporaryObject(layerComponent, null)
            verify(!layer.visible)
            // A cut-out stands at the bottom on the right, at the chosen share of the height (trimmed to what it
            // draws: 100×300 of 200×400).
            verify(DesktopPet.setBackdropFile(testInput.pictureFixture("bg-cut.png", 200, 400, true)))
            verify(DesktopPet.backdropCutout)
            fuzzyCompare(DesktopPet.backdropAspect, 1 / 3, .01)
            verify(layer.visible)
            const image = findChild(layer, "backdropImage")
            DesktopPet.backdropScale = 100
            fuzzyCompare(image.height, 300, .5)
            fuzzyCompare(image.x + image.width, 400, .5)
            fuzzyCompare(image.y + image.height, 300, .5)
            // A layer on part of the area (a page) shows the same part of the picture, while it goes through pages.
            const part = createTemporaryObject(layerComponent, null, {page: true, width: 120, height: 200, areaWidth: 400, areaHeight: 300, origin: Qt.point(250, 60)})
            const partImage = findChild(part, "backdropImage")
            verify(part.visible)
            verify(part.clip)
            fuzzyCompare(partImage.x, image.x - 250, .5)
            fuzzyCompare(partImage.y, image.y - 60, .5)
            fuzzyCompare(partImage.width, image.width, .5)
            DesktopPet.backdropThroughPages = false
            verify(!part.visible)
            verify(layer.visible, "around the pages it stays")
            compare(researchStore.setting("pet.backdropThroughPages"), "0")
            DesktopPet.backdropThroughPages = true
            verify(part.visible)
            DesktopPet.backdropAlign = "left"
            compare(image.x, 0)
            DesktopPet.backdropStrength = 40
            fuzzyCompare(image.opacity, .4, .001)
            compare(researchStore.setting("pet.backdropStrength"), "40")
            // A photo fills the area.
            verify(DesktopPet.setBackdropFile(testInput.pictureFixture("bg-photo.png", 300, 200, false)))
            verify(!DesktopPet.backdropCutout)
            compare(image.width, 400); compare(image.height, 300)
            DesktopPet.backdropAlign = "right"; DesktopPet.backdropScale = 70; DesktopPet.backdropStrength = 25
            DesktopPet.clearBackdrop()
            verify(!layer.visible)
        }
    }
}
