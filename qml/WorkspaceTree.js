.pragma library

// Serializable model. PDF paths identify sources; tab IDs identify independent views.
var serial = 0
function id(prefix) { return prefix + "-" + Date.now().toString(36) + "-" + (++serial) + "-" + Math.random().toString(36).slice(2, 8) }
function clone(value) { return JSON.parse(JSON.stringify(value)) }
function group(tabs) { return {kind: "group", id: id("group"), tabs: tabs || [], activeTab: tabs && tabs.length ? tabs[0].id : ""} }
function tab(source, position) { return {id: id("tab"), source: source.toString(), position: Object.assign({page: 0, y: 0, x: 0, zoom: 1}, clone(position || {}))} }
// Web pages are tabs too; their source is the current http(s) address.
function webTab(url, title) { return {id: id("tab"), kind: "web", source: webAddress(url), title: title || "", position: {page: 0, y: 0, x: 0, zoom: 1}} }
// A web address as tabs keep it. url.toString() (in QML and C++ QUrl alike) turns %20 back into a space,
// so whitespace is encoded again: the address stays one token and a layout saved with it still loads.
function webAddress(url) { return String(url).trim().replace(/\s/g, function(c) { return encodeURIComponent(c) }) }
function isWebAddress(url) { return /^https?:\/\/[^\s]+$/i.test(webAddress(url)) }
// A typed address becomes a URL; anything else is a search with the given template ("…?q=%s").
// Where words typed as a web search go (Settings › Web and the button beside Home's web search).
var searchEngines = [
    {name: "Google Scholar", label: "Scholar", prefix: "scholar", template: "https://scholar.google.com/scholar?q=%s"},
    {name: "arXiv", label: "arXiv", prefix: "arxiv", template: "https://arxiv.org/search/?query=%s&searchtype=all"},
    {name: "Google", label: "Google", prefix: "google", template: "https://www.google.com/search?q=%s"},
    {name: "DuckDuckGo", label: "DuckDuckGo", prefix: "ddg", template: "https://duckduckgo.com/?q=%s"}
]
// Engines of the reader's own (Settings › Web, address with %s), as WebSearch.js last read them.
var customEngines = []
function setCustomEngines(list) { customEngines = list || [] }
function allEngines() { return searchEngines.concat(customEngines) }
// An engine by its template; one set some other way is named by its site.
function searchEngine(template) {
    const known = allEngines().find(function(e) { return e.template === template })
    if (known) return known
    if (/^https?:\/\/\S+$/i.test(template || "") && template.indexOf("%s") >= 0) {
        const site = template.replace(/^https?:\/\/(www\.)?/i, "").replace(/[\/?#].*$/, "")
        return {name: site, label: site, template: template}
    }
    return searchEngines[0]
}
// "arxiv: words" or "scholar: words" searches there once, whatever engine is chosen;
// "arxiv: 2305.01234" opens that paper's page.
function addressToUrl(text, searchTemplate) {
    const value = text.trim()
    if (!value.length) return ""
    if (/^https?:\/\//i.test(value)) return value
    if (/^arxiv:\s*\d{4}\.\d{4,5}(v\d+)?$/i.test(value)) return "https://arxiv.org/abs/" + value.replace(/^arxiv:\s*/i, "")
    const named = /^([a-z]+):\s*(\S[\s\S]*)$/i.exec(value)
    const engine = named && searchEngines.find(function(e) { return e.prefix === named[1].toLowerCase() })
    if (engine) return engine.template.replace("%s", encodeURIComponent(named[2]))
    if (!/\s/.test(value) && /^[^\/]+\.[a-z]{2,}(\/|:|$)/i.test(value)) return "https://" + value
    return searchTemplate.replace("%s", encodeURIComponent(value))
}
// The web row of the one search field: opens an address, or searches with the engine named in the text
// ("arxiv: words") or the chosen one. "first" when the text reads as an address or names an engine, so
// Enter goes to the web; otherwise the Library's results come first. Null for empty text.
function webIntent(text, searchTemplate) {
    const value = String(text || "").trim()
    if (!value.length) return null
    const url = addressToUrl(value, searchTemplate)
    if (!url.length) return null
    const arxiv = /^arxiv:\s*(\d{4}\.\d{4,5}(v\d+)?)$/i.exec(value)
    const named = /^([a-z]+):\s*(\S[\s\S]*)$/i.exec(value)
    const engine = named && searchEngines.find(function(e) { return e.prefix === named[1].toLowerCase() })
    const address = /^https?:\/\//i.test(value) || (!/\s/.test(value) && /^[^\/]+\.[a-z]{2,}(\/|:|$)/i.test(value))
    const title = arxiv ? "Open arXiv " + arxiv[1]
        : address ? "Open " + value.replace(/^https?:\/\//i, "")
        : "Search " + (engine || searchEngine(searchTemplate)).name + " for \u201c" + (engine ? named[2] : value) + "\u201d"
    return {kind: "web", title: title, url: url, first: !!(arxiv || address || engine)}
}
// What a drop on the window holds: PDFs and folders (isFolder decides) on this computer, Word and Hangul
// documents (office, opened as PDFs), and web addresses.
function droppedFiles(urls, isFolder) {
    const drop = {pdfs: [], folders: [], office: [], web: []}
    for (let i = 0; i < urls.length; ++i) {
        const text = String(urls[i])
        if (/^file:/i.test(text)) {
            if (/\.pdf$/i.test(text)) drop.pdfs.push(urls[i])
            else if (/\.(docx?|dotx?|odt|rtf|hwpx?)$/i.test(text)) drop.office.push(urls[i])
            else if (isFolder(urls[i])) drop.folders.push(urls[i])
        } else if (/^https?:\/\//i.test(text)) drop.web.push(text)
    }
    return drop
}
// Where to look for a paper from its reference-list entry: its DOI or arXiv page when the entry
// names one, otherwise a search (Google Scholar by default) for the entry without its number.
function referenceUrl(entry, searchTemplate) {
    const text = String(entry || "").replace(/\s+/g, " ").trim()
    const doi = /\b(10\.\d{4,9}\/[^\s"<>]+)/.exec(text)
    if (doi) return "https://doi.org/" + doi[1].replace(/[.,;:)\]]+$/, "")
    const arxiv = /arxiv(?:\.org\/abs\/|:\s*|\s+preprint\s+arxiv:\s*)(\d{4}\.\d{4,5})/i.exec(text)
    if (arxiv) return "https://arxiv.org/abs/" + arxiv[1]
    const query = text.replace(/^\s*(\[\d{1,3}\]|\d{1,3}\.)\s*/, "").slice(0, 300)
    return query.length ? searchTemplate.replace("%s", encodeURIComponent(query)) : ""
}
// arxiv.org/abs/<id> → its PDF address; empty for other pages.
function arxivPdf(url) {
    const match = /^https?:\/\/(www\.)?arxiv\.org\/abs\/([^?#]+)/i.exec(url.toString())
    return match ? "https://arxiv.org/pdf/" + match[2] : ""
}
// The library view is a tab without a source; its filter travels with the tab.
// A standalone note; the note itself lives in the store, the tab only names it.
function noteTab(noteId, title) { return {id: id("tab"), kind: "note", source: "", noteId: noteId, title: title || "", position: {page: 0, y: 0, x: 0, zoom: 1}} }
// An AI conversation (its thread lives in the store; the tab only names it).
function aiTab(threadId, title) { return {id: id("tab"), kind: "ai", source: "", threadId: threadId, title: title || "", position: {page: 0, y: 0, x: 0, zoom: 1}} }
function libraryTab(filter) { return {id: id("tab"), kind: "library", source: "", filter: clone(filter || {}), position: {page: 0, y: 0, x: 0, zoom: 1}} }
// Tabs that would only pile up: a Home tab left without being used closes (it stays while it is its
// strip's shown tab), and the Library is one tab in the whole window (the one in view is kept).
// Changes the tree in place; true when a tab was removed (empty strips are then pruned by the caller).
function tidyTabs(tree, activeGroupId) {
    const list = leaves(tree)
    const libraries = []
    list.forEach(function(g) { g.tabs.forEach(function(t) { if (t.kind === "library") libraries.push({group: g, tab: t}) }) })
    const shown = function(e) { return e.group.activeTab === e.tab.id }
    const keep = libraries.length > 1
        ? (libraries.find(function(e) { return e.group.id === activeGroupId && shown(e) }) || libraries.find(shown) || libraries[0]).tab
        : null
    let removed = false
    list.forEach(function(g) {
        const before = g.tabs.length
        g.tabs = g.tabs.filter(function(t) {
            if (t.kind === "home") return t.id === g.activeTab
            return t.kind !== "library" || !keep || t === keep
        })
        if (g.tabs.length === before) return
        removed = true
        if (!g.tabs.some(function(t) { return t.id === g.activeTab })) g.activeTab = g.tabs.length ? g.tabs[g.tabs.length - 1].id : ""
    })
    return removed
}
function homeTab() { return {id: id("tab"), kind: "home", source: "", position: {page: 0, y: 0, x: 0, zoom: 1}} }
// Named tab groups inside one tab strip. Tabs of a group are kept next to each other.
function addLabel(groupNode, name, color) {
    const label = {id: id("label"), name: name.trim().slice(0, 120) || "Group", collapsed: false}
    if (color) label.color = color
    groupNode.labels = (groupNode.labels || []).concat([label])
    return label
}
function setTabLabel(groupNode, tabId, labelId) {
    const at = groupNode.tabs.findIndex(function(t) { return t.id === tabId })
    if (at < 0) return
    const t = groupNode.tabs.splice(at, 1)[0]
    if (labelId) t.label = labelId; else delete t.label
    // Place it after the group's last tab (or back where it was when leaving a group).
    let insert = at
    if (labelId) {
        for (let i = groupNode.tabs.length - 1; i >= 0; --i)
            if (groupNode.tabs[i].label === labelId) { insert = i + 1; break }
    }
    groupNode.tabs.splice(Math.min(insert, groupNode.tabs.length), 0, t)
    pruneLabels(groupNode)
}
// Labels without tabs disappear; a strip without labels has no labels field.
function pruneLabels(groupNode) {
    if (!groupNode.labels) return
    groupNode.labels = groupNode.labels.filter(function(l) { return groupNode.tabs.some(function(t) { return t.label === l.id }) })
    if (!groupNode.labels.length) delete groupNode.labels
}
// A group's tabs stay together. After a tab moved inside a strip: a tab that landed inside another
// group goes to that group's end; a grouped tab that landed away from its group leaves it.
function keepGroupsTogether(groupNode, movedId) {
    const tabs = groupNode.tabs
    let at = tabs.findIndex(function(t) { return t.id === movedId })
    if (at < 0) return
    const moved = tabs[at], prev = tabs[at - 1], next = tabs[at + 1]
    if (prev && next && prev.label && prev.label === next.label && moved.label !== prev.label) {
        tabs.splice(at, 1)
        let last = -1
        for (let i = 0; i < tabs.length; ++i) if (tabs[i].label === prev.label) last = i
        tabs.splice(last + 1, 0, moved)
        at = last + 1
    }
    if (moved.label) {
        const before = tabs[at - 1], after = tabs[at + 1]
        const others = tabs.some(function(t) { return t !== moved && t.label === moved.label })
        if (others && !(before && before.label === moved.label) && !(after && after.label === moved.label)) delete moved.label
    }
    pruneLabels(groupNode)
}
// After tabs move between strips: drop labels a strip does not have, and empty labels.
function tidyLabels(node) {
    leaves(node).forEach(function(g) {
        const known = {}
        ;(g.labels || []).forEach(function(l) { known[l.id] = true })
        g.tabs.forEach(function(t) { if (t.label !== undefined && !known[t.label]) delete t.label })
        pruneLabels(g)
    })
}
// The tabs the bar shows: everything except tabs of a collapsed group (the active tab always shows).
function visibleTabs(groupNode) {
    const collapsed = {}
    ;(groupNode.labels || []).forEach(function(l) { if (l.collapsed) collapsed[l.id] = true })
    return groupNode.tabs.filter(function(t) { return !t.label || !collapsed[t.label] || t.id === groupNode.activeTab })
}
// What a strip lists, in order: each group's label, then its tabs (a folded group lists only its
// label and the active tab). Shared by the horizontal tab bar and the vertical tab list.
function stripItems(groupNode) {
    const byId = {}, list = []
    ;(groupNode.labels || []).forEach(function(l) { byId[l.id] = l })
    let previous = ""
    groupNode.tabs.forEach(function(t) {
        const label = t.label && byId[t.label] ? byId[t.label] : null
        if (label && label.id !== previous)
            list.push({type: "header", label: label, size: groupNode.tabs.filter(function(x) { return x.label === label.id }).length})
        previous = label ? label.id : ""
        if (!label || !label.collapsed || t.id === groupNode.activeTab) list.push({type: "tab", tab: t, label: label})
    })
    return list
}
// A tab's title as tab lists show it.
function tabTitle(t, displayName) {
    return t.kind === "home" ? "Home" : t.kind === "library" ? "Library" : t.kind === "note" ? (t.title || "Untitled note")
        : t.kind === "ai" ? (t.title || "Chat")
        : t.kind === "web" ? (t.title || t.source.replace(/^https?:\/\/(www\.)?/, "")) : displayName(t.source)
}
function leaves(node) { return node.kind === "group" ? [node] : leaves(node.first).concat(leaves(node.second)) }
function find(node, key) { if (node.id === key) return node; return node.kind === "split" ? find(node.first, key) || find(node.second, key) : null }
function owner(node, tabId) { return leaves(node).find(function(g) { return g.tabs.some(function(t) { return t.id === tabId }) }) }
function replace(node, key, replacement) {
    if (node.id === key) return replacement
    if (node.kind === "split") { node.first = replace(node.first, key, replacement); node.second = replace(node.second, key, replacement) }
    return node
}
function prune(node) {
    if (node.kind === "group") return node.tabs.length ? node : null
    node.first = prune(node.first); node.second = prune(node.second)
    return !node.first ? node.second : !node.second ? node.first : node
}
function split(node, target, added, edge) {
    const old = find(node, target)
    const before = edge === "left" || edge === "top"
    return replace(node, target, {kind: "split", id: id("split"), axis: edge === "top" || edge === "bottom" ? "vertical" : "horizontal",
        ratio: .5, first: before ? added : old, second: before ? old : added})
}
// Split groups meet at a 1px edge (the handle widens its grab area beyond it).
var splitGap = 1
function minimum(node) {
    // By what is in front: a paper needs room for its toolbar (zoom, page, tools: 360), a chat reads well
    // narrower (320); Home, the Library, notes and web pages keep 440.
    if (node.kind === "group") {
        const front = (node.tabs || []).find(function(t) { return t.id === node.activeTab })
        return {width: !front ? 440 : front.kind === "ai" ? 320 : !front.kind ? 360 : 440, height: 280}
    }
    const a = minimum(node.first), b = minimum(node.second)
    return node.axis === "horizontal" ? {width: a.width + b.width + splitGap, height: Math.max(a.height, b.height)}
        : {width: Math.max(a.width, b.width), height: a.height + b.height + splitGap}
}
function geometry(node, x, y, width, height, groups, handles) {
    if (node.kind === "group") { groups.push({node: node, x: x, y: y, width: width, height: height}); return }
    const horizontal = node.axis === "horizontal"
    const a = minimum(node.first), b = minimum(node.second)
    const span = (horizontal ? width : height) - splitGap
    const first = Math.max(horizontal ? a.width : a.height, Math.min(span - (horizontal ? b.width : b.height), span * node.ratio))
    handles.push({nodeId: node.id, horizontal: horizontal, x: x + (horizontal ? first : 0), y: y + (horizontal ? 0 : first),
        width: horizontal ? splitGap : width, height: horizontal ? height : splitGap, span: span})
    geometry(node.first, x, y, horizontal ? first : width, horizontal ? height : first, groups, handles)
    geometry(node.second, x + (horizontal ? first + splitGap : 0), y + (horizontal ? 0 : first + splitGap), horizontal ? span - first : width, horizontal ? height : span - first, groups, handles)
}
// A tab this version can open.
function validTab(t) {
    if (!t || typeof t !== "object" || typeof t.id !== "string" || !t.id || typeof t.source !== "string") return false
    if (t.kind === "note" && (typeof t.noteId !== "string" || !t.noteId.length)) return false
    if (t.kind === "ai" && (typeof t.threadId !== "string" || !t.threadId.length)) return false
    if (t.kind === "home" || t.kind === "library" || t.kind === "note" || t.kind === "ai" ? t.source !== ""
        : t.kind === "web" ? !isWebAddress(t.source) : !t.source.startsWith("file:")) return false
    if (!t.position || !Number.isFinite(t.position.page) || t.position.page < 0) return false
    return t.documentId === undefined || typeof t.documentId === "string"
}
// What a saved layout still holds when parts of it cannot be read (changes the node in place): tabs that
// cannot be opened are left out and counted in dropped.count, a split or group that cannot be read is
// left out with its tabs, and the rest is made consistent (IDs, labels, the tab in front). Null when
// nothing is left.
function salvage(node, ids, depth, dropped) {
    if (!node || typeof node !== "object" || depth > 128) return null
    if (node.kind === "split") {
        const first = salvage(node.first, ids, depth + 1, dropped), second = salvage(node.second, ids, depth + 1, dropped)
        if (!first || !second) return first || second
        if (typeof node.id !== "string" || !node.id || ids[node.id]) node.id = id("split")
        ids[node.id] = true
        if (["horizontal", "vertical"].indexOf(node.axis) < 0) node.axis = "horizontal"
        if (!Number.isFinite(node.ratio) || node.ratio <= 0 || node.ratio >= 1) node.ratio = .5
        node.first = first; node.second = second
        return node
    }
    if (node.kind !== "group" || !Array.isArray(node.tabs)) {
        if (node.kind === "group" || Array.isArray(node.tabs)) dropped.count += Array.isArray(node.tabs) ? node.tabs.length : 0
        return null
    }
    if (typeof node.id !== "string" || !node.id || ids[node.id]) node.id = id("group")
    ids[node.id] = true
    node.tabs = node.tabs.filter(function(t) {
        const kept = validTab(t) && !ids[t.id]
        if (kept) ids[t.id] = true
        else dropped.count++
        return kept
    })
    if (!node.tabs.length) return null
    const labels = Array.isArray(node.labels) ? node.labels.filter(function(l) {
        return l && typeof l.id === "string" && l.id && typeof l.name === "string" && l.name.length <= 120
            && (l.color === undefined || typeof l.color === "string")
    }).slice(0, 64) : []
    const labelIds = {}
    node.labels = labels.filter(function(l) { const fresh = !labelIds[l.id]; labelIds[l.id] = true; return fresh })
    node.tabs.forEach(function(t) { if (t.label !== undefined && !labelIds[t.label]) delete t.label })
    if (!node.labels.length) delete node.labels
    if (!node.tabs.some(function(t) { return t.id === node.activeTab })) node.activeTab = node.tabs[0].id
    return node
}
function validate(node, ids, depth) {
    if (!node || depth > 128 || typeof node.id !== "string" || !node.id || ids[node.id]) return false
    ids[node.id] = true
    if (node.kind === "split") return ["horizontal", "vertical"].indexOf(node.axis) >= 0 && Number.isFinite(node.ratio) && node.ratio > 0 && node.ratio < 1 && validate(node.first, ids, depth + 1) && validate(node.second, ids, depth + 1)
    if (node.kind !== "group" || !Array.isArray(node.tabs)) return false
    for (let i = 0; i < node.tabs.length; ++i) {
        const t = node.tabs[i]
        if (!validTab(t) || ids[t.id]) return false
        ids[t.id] = true
    }
    // Named tab groups (optional): labels on the strip, a tab names its label.
    if (node.labels !== undefined) {
        if (!Array.isArray(node.labels) || node.labels.length > 64) return false
        const labelIds = {}
        for (let i = 0; i < node.labels.length; ++i) {
            const l = node.labels[i]
            if (!l || typeof l.id !== "string" || !l.id || labelIds[l.id] || typeof l.name !== "string" || l.name.length > 120) return false
            if (l.color !== undefined && typeof l.color !== "string") return false
            labelIds[l.id] = true
        }
        if (node.tabs.some(function(t) { return t.label !== undefined && !labelIds[t.label] })) return false
    } else if (node.tabs.some(function(t) { return t.label !== undefined })) return false
    return node.tabs.length ? node.tabs.some(function(t) { return t.id === node.activeTab }) : node.activeTab === ""
}
// The layout to show from a saved session: {tree, activeGroup, dropped (tabs left out)}. Tabs that cannot
// be opened are left out and the rest comes back; it throws when nothing can be read (error.newer: saved
// by a newer Owelk, which this one must not overwrite).
function restore(state) {
    if (state.version === 2) {
        let tree = clone(state.tree)
        const dropped = {count: 0}
        if (!validate(tree, {}, 0)) {
            tree = salvage(clone(state.tree), {}, 0, dropped)
            if (!tree || !validate(tree, {}, 0)) throw new Error("Invalid saved tab layout. The saved data has not been overwritten.")
        }
        const list = leaves(tree)
        // Earlier versions could save a web address with spaces in it (see webAddress); it is encoded again.
        list.forEach(function(g) { g.tabs.forEach(function(t) { if (t.kind === "web") t.source = webAddress(t.source) }) })
        return {tree: tree, activeGroup: list.some(function(g) { return g.id === state.activeGroup }) ? state.activeGroup : list[0].id,
                dropped: dropped.count}
    }
    if (state.version && state.version !== 1) {
        const newer = new Error("These tabs were saved by a newer Owelk. Update Owelk to open them; nothing was changed.")
        newer.newer = true
        throw newer
    }
    const a = group(state.left && state.left.source ? [tab(state.left.source, state.left.position)] : [])
    const b = group(state.right && state.right.source ? [tab(state.right.source, state.right.position)] : [])
    let tree = a
    // A hidden legacy right pane is preserved as a background tab, never discarded.
    if (state.split && b.tabs.length) tree = {kind: "split", id: id("split"), axis: "horizontal", ratio: .5, first: a, second: b}
    else if (b.tabs.length) a.tabs = a.tabs.concat(b.tabs)
    if (!a.activeTab && a.tabs.length) a.activeTab = a.tabs[0].id
    return {tree: tree, activeGroup: state.split && state.active === 1 && b.tabs.length ? b.id : a.id, dropped: 0}
}
