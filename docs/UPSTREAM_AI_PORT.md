# Taking upstream's AI as it is (x-or-b/Owelk, upstream/main 2d606ee)

Asked 2026-11-16: "오웰크의 ai 답변들이 주인장의 버전을 그대로 따와줘". Work on branch `feature/upstream-ai`.

## Plan

1. C++ `src/ai/*`: upstream's files, plus what only this fork has:
   - `translateSearch` / `searchTranslated` (Korean search, 3fa7af1; used by `src/SearchText.cpp`)
   - the `guide` action (Paper Guide, b99c195) in AiContext and the chat title
   - `glossCacheKey` (0c8eb03; used by `qml/GlossPopup.qml`) if GlossPopup stays the fork's
2. Store: upstream's AI API (`ResearchStoreAi.cpp`: folders, manual order, truncate/fork, overviews, askedPapers,
   replaceNote). Schema: this fork's step 17 made `ai_topics` + `ai_threads.topic_id`; upstream's 17 made
   `ai_folders` + `ai_threads.folder_id`, its 22 adds `position`. New fork steps 21 and 22 bring a fork library
   over without losing chats: folders from topics (id, title), `folder_id` from `topic_id` (or the paper's
   `document:<id>` folder from links, as upstream's 17), then `position`.
3. QML: upstream's `AiController`, `AiPanel`, `AiRuns`, `AiTab`, `ThreadsPanel`, `AiNotice`, `AiNames.js`, and the
   wiring in `Main.qml`, `DockSidebar.qml`, `DocumentWorkspace.qml`, `SettingsAi.qml`, `HomeView.qml`, the pet.
   Keep this fork's: AI chat tabs (already upstream's), per-tab panel memory, answer typeface/justify.
4. Tests: `tests/AiTest.cpp`, `tests/tst_ai.qml`, `tests/tst_threads.qml` from upstream where they fit.

## Progress

- [x] 1. C++ src/ai (upstream + translateSearch, guide; glossCacheKey dropped with the fork GlossPopup)
- [x] 2. Store + migration (ResearchStoreAi.cpp upstream; askedPapers/paperOverviews/replaceNote; steps 21, 22; LibrarySync ai_folders) — store tests still to update
- [x] 3. QML (Threads panel in Main, workspace drag/paperBeside/readerAsked, ChatGPT sign-in row, icons)
- [x] 4. Tests (AiTest upstream + fork, store migration test, tst_threads rewritten, tst_aitab), docs
