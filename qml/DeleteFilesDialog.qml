import QtQuick
import Owelk.Ui

// The question before "Delete Paper and Its File…": the papers go to Owelk's Trash (they can be restored there)
// and their PDFs go from their folders to the system Trash now. It says how many files, and from which folders.
ConfirmDialog {
    id: root
    objectName: "deleteFilesDialog"
    property var sources: []
    // researchStore.filesOfPapers: {papers, files, inOwelk, outside, missing, folders}.
    property var plan: ({})
    signal deleted()
    function begin(list) {
        sources = list
        plan = researchStore.filesOfPapers(list)
        open()
    }
    readonly property int papers: plan.papers || 0
    readonly property int files: plan.files || 0
    title: papers === 1 ? "Delete the paper and its file?" : "Delete " + papers + " papers and their files?"
    message: {
        const paperPart = (papers === 1 ? "The paper goes" : "The papers go") + " to Owelk's Trash. "
        if (!files)
            return paperPart + "There is no file to move: " + (papers === 1 ? "it is" : "they are")
                + " already gone, or Owelk made the PDF from a Word or Hangul document, which stays where it is."
        const filePart = (files === 1 ? (papers === 1 ? "Its PDF goes" : "1 PDF goes") : files + " PDFs go")
            + " to the system Trash now, out of " + (plan.folders || []).join(", ") + ". "
        const missing = plan.missing || 0
        const missingPart = missing ? missing + (missing === 1 ? " paper has" : " papers have") + " no file to move. " : ""
        return paperPart + filePart + missingPart
            + "To undo, restore the paper in Library › Trash and take the file back out of the system Trash."
    }
    actionText: "Delete"
    onConfirmed: {
        const list = sources
        Qt.callLater(function() { researchStore.deletePapersAndFiles(list); root.deleted() })
    }
}
