import QtQuick
import Owelk.Ui

// The background picture (Settings › Appearance › Background picture) laid out on an area (Home, the PDF view),
// never stretched: a cut-out (a transparent background) stands at the bottom at the chosen share of the area's
// height (no wider than 45% of the area), on the side chosen; a photo covers the area, cropped, keeping the side
// chosen. A layer on part of the area (a PDF page) shows the same part of the picture: origin is where the layer is
// in the area, and it shows only while the picture goes through the pages. Nothing is loaded while there is none.
Item {
    id: root
    property real areaWidth: width
    property real areaHeight: height
    property point origin: Qt.point(0, 0)
    // On a page, under its ink.
    property bool page: false
    readonly property real aspect: DesktopPet.backdropAspect > 0 ? DesktopPet.backdropAspect : 1
    visible: DesktopPet.backdrop.toString().length > 0 && (!page || DesktopPet.backdropThroughPages)
    clip: true
    Image {
        objectName: "backdropImage"
        readonly property bool cutout: DesktopPet.backdropCutout
        width: cutout ? Math.min(root.areaWidth * .45, root.areaHeight * root.aspect) * DesktopPet.backdropScale / 100 : root.areaWidth
        height: cutout ? width / root.aspect : root.areaHeight
        readonly property real free: root.areaWidth - width
        x: (DesktopPet.backdropAlign === "left" ? 0 : DesktopPet.backdropAlign === "center" ? free / 2 : free) - root.origin.x
        y: root.areaHeight - height - root.origin.y
        // Not before the screen is known: a 0×0 size would decode the whole picture first.
        source: root.visible && Screen.width > 0 ? DesktopPet.backdrop : ""
        // Decoded once at the screen's size (shared by every layer), not again on each resize.
        sourceSize: Qt.size(Math.ceil(Screen.width * Screen.devicePixelRatio), Math.ceil(Screen.height * Screen.devicePixelRatio))
        fillMode: cutout ? Image.PreserveAspectFit : Image.PreserveAspectCrop
        horizontalAlignment: DesktopPet.backdropAlign === "left" ? Image.AlignLeft : DesktopPet.backdropAlign === "center" ? Image.AlignHCenter : Image.AlignRight
        asynchronous: true
        opacity: DesktopPet.backdropStrength / 100
    }
}
