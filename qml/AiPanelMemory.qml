import QtQuick

// The AI panel as each tab left it: open with its chat in the tabs where it was open, closed in the tabs where
// it was closed. A tab not seen yet keeps the panel as it is. Kept while Owelk runs.
QtObject {
    id: root
    // By tab: {shown, thread}.
    property var byTab: ({})
    // The tab in front, as last told.
    property string front: ""
    // The tab in front changed: what the panel was is kept for the one left; what it was for the new one comes
    // back (null: nothing kept, the panel stays as it is).
    function move(tab, shown, thread) {
        if (tab === front) return null
        if (front.length) {
            const next = Object.assign({}, byTab)
            next[front] = {shown: shown, thread: thread || ""}
            byTab = next
        }
        front = tab
        return tab.length && byTab[tab] ? byTab[tab] : null
    }
    // Set for a tab without leaving it (a chat moved from the panel into a tab closes the panel there).
    function keep(tab, shown, thread) {
        if (!tab.length) return
        const next = Object.assign({}, byTab)
        next[tab] = {shown: shown, thread: thread || ""}
        byTab = next
    }
    // Tabs that are gone are forgotten.
    function prune(tabs) {
        const next = {}
        for (const key in byTab) if (tabs.indexOf(key) >= 0) next[key] = byTab[key]
        byTab = next
    }
}
