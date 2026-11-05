import QtQuick
import Owelk.Ui

// The background picture (Settings › Appearance › Background picture) laid out on an area (Home, around the PDF
// pages), never stretched: a cut-out (a transparent background) stands at the bottom at the chosen share of the
// area's height (no wider than 45% of the area), on the side chosen; a photo covers the area, cropped, keeping the
// side chosen. Nothing is loaded while there is none.
Item {
    id: root
    readonly property real aspect: DesktopPet.backdropAspect > 0 ? DesktopPet.backdropAspect : 1
    visible: DesktopPet.backdrop.toString().length > 0
    clip: true
    Image {
        objectName: "backdropImage"
        readonly property bool cutout: DesktopPet.backdropCutout
        width: cutout ? Math.min(root.width * .45, root.height * root.aspect) * DesktopPet.backdropScale / 100 : root.width
        height: cutout ? width / root.aspect : root.height
        readonly property real free: root.width - width
        x: DesktopPet.backdropAlign === "left" ? 0 : DesktopPet.backdropAlign === "center" ? free / 2 : free
        y: root.height - height
        // Not before the screen is known: a 0×0 size would decode the whole picture first.
        source: root.visible && Screen.width > 0 ? DesktopPet.backdrop : ""
        // Decoded once at the screen's size, not again on each resize.
        sourceSize: Qt.size(Math.ceil(Screen.width * Screen.devicePixelRatio), Math.ceil(Screen.height * Screen.devicePixelRatio))
        fillMode: cutout ? Image.PreserveAspectFit : Image.PreserveAspectCrop
        horizontalAlignment: DesktopPet.backdropAlign === "left" ? Image.AlignLeft : DesktopPet.backdropAlign === "center" ? Image.AlignHCenter : Image.AlignRight
        asynchronous: true
        opacity: DesktopPet.backdropStrength / 100
    }
}
