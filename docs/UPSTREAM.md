# Upstream (x-or-b/Owelk)

This fork (Rubberboat/Owelk) branched from x-or-b/Owelk at db014ff. Nothing comes from upstream unless it is chosen here.
Commits not listed below are undecided.

## Ported

| Upstream | Here | What |
|---|---|---|
| d0a697f | f699d94 | feat: rename kept PDFs after their papers by hand |
| 7f7b7a2 | 0fcbbd4 | feat: pictures dropped on a PDF page become image annotations there |
| 0b14dfc, 9071ec3 | aa44ad0 | feat: the PDF toolbar puts the page in the middle; faint lines between tabs |
| 7ddbc9d | e1231a6 | fix: a click anywhere else takes the cursor out of Home's search and the AI box |
| 9beeae6 | 878027f | feat: long work shows its progress in the status bar |
| d0a697f | 165468f | feat: web search engines of one's own |
| ffd0688 | 92b7723 | feat: shortcuts in sections, and more of them to set |
| 43b3382 | 372bbbd | feat: back and forward go through places, as in a browser |
| ab40617 | 75aee3d | feat: attach several papers, a collection or the whole library in an AI chat |
| 73f78f3 | e680d50 | feat: closed vertical tabs show each paper's first letter on a small tile |
| 257cfce, 7b30803 | e621d66 | feat: Library select mode beside Add; Delete and Backspace remove the chosen papers; papers drag onto collections |
| 6be8699, d8acd5a | e6a52ba | feat: paper names from chosen parts (title, first author, year, arXiv ID) for files and for how papers show |
| 9c7cd52 | acb07cb | fix: Rename Now says when every PDF already has its name; numbered twins stay as they are |
| e2835c6, 97e6dc3 | 194854e | feat: search engines can be hidden from Home's engine button, sites fill in their search address, Default is a small pill |
| abbbd6d | e73643d | fix: settings content scrolls inside the dialog's outline, not over it |
| 959f08e | a5c53df | test: the several-papers test compares iterators of one backlink list |
| 606b23d, bf17e39, 9bcecec, 9633aa2, d7dc283, b14cb7f, 858c469, 88093f1, 93a6711, c04da7c, 52ee1e5, e43a368 | 7048e9f | feat: For You: new papers for followed topics (arXiv) and collections (Semantic Scholar), explained by the AI |
| 5954e6d, 30196f4, d0b60a9, 72e759e, d25f9a0, 7acc169 | 5039248 | feat: For You previews a paper's PDF, tells free PDFs from page-only papers, and gets PDFs through the browser |
| 1b6fdf2 | 69e795a | feat: in the Library panel a collection unfolds to its papers (all of them); a paper there opens on click |
| b9f836e, d10a392 | 1bdf17c | fix: the text index forgets papers deleted on another computer; a missing PDF can leave the Library from its list; Locate opens the relink dialog again |
| 8c4b564 | fd6f0a7 | Add the desktop pet service: setting, place, click-through, dormancy |
| aeb7218 | cee6eec | Add the desktop pet window: Allmeng-E the tuxedo cat draws, moves and reacts to Owelk |
| 777fc77 | 36d5607 | Add Desktop pet to Settings › Appearance: switch, size, break reminder |
| 1ac9db2, 8c4b564 | 1b4fb94 | Picture pets with a face for each moment, and the background picture behind Home and around PDF pages (reimplemented beside the cat, up to three pets out, the Pets window) |
| 1ac9db2, 8c4b564 | a424799 | Pet pictures trimmed to what they draw (upstream's keptPicture) and the background picture through the pages under the ink (upstream's PictureLayer); this fork adds the photo cut-out on macOS and the switch for the pages |
| upstream/main 2d606ee (AI: src/ai, AiController, AiPanel, AiRuns, AiTab, ThreadsPanel, AiNotice, AiNames, ResearchStoreAi, askedPapers/paperOverviews/replaceNote, schema 17 and 22 as this fork's 21 and 22, LibrarySync ai_folders, ContextTap, LinkReporter, Theme.redrawText) | upstream AI | The AI taken whole (2026-11-16, docs/UPSTREAM_AI_PORT.md); this fork keeps translateSearch, the Paper Guide, its Gloss popup and its answer typeface |
| 873790a, a4ede36, b7cdd67 (with ReferenceFinder::figures from 2fb42e1, f5df374), f9c1d66, 82971a8, 2befd44, b4a29de (sync triggers only) | Nov 17-19 batch | Reading Guide comments, margin labels and figure regions with Detailed/Concise, each chat keeps its draft and place, Ask AI goes to the last chat, Symbols stay with the last PDF, upserts saved with sync on |
| 6e9c710, bfd14b4, 2d606ee, 5c82a6b, f90fe77, a70e02a, 843a2db, 8722852, bed543e (without its reading time), 7588e94, 8bb9e4d, 2d65441, 390dfce, cf0b19c, e6e8580, 2bfd419 | Nov 13-16 batch | link status, Copy Citation, papers attached to chats (schema 24 chat_only), backups, index shrink, sync log, web cache, build |
| 4883602, af3c064, cde0687 (without iOS) | Reading Guide | feat: a Reading Guide marks a paper's key passages with comments, added from the chat's card; it replaces this fork's Paper Guide (schema 23 highlights.ai_origin; HistoryStep.more from bd00948) |
| 17a0254 (without the pet) | three lines | feat: a paper marked as read offers three lines about it (Write Note, Draft with AI) |
| 07ddd9e | readable answers | feat: readable AI answers (size, line spacing, a centred column in wide chat tabs, native glyphs), set in Settings › AI › Answer text; without its Back-to-the-question fix and translations |
| a7ffbd0, 5828fca | AI chat tabs | feat: an AI chat opens in a tab of its own (Open in New Tab); the chat's own controller, without upstream's shared AiRuns, so the panel closes when a chat opens in a tab |
| e1f5485, 82e8d5f | 2026-12-10 batch | fix: an annotated PDF copy can never empty the original (FileFingerprint::sameFile, QSaveFile) |
| 826cb93 | 2026-12-10 batch | fix: names from the sync folder can no longer reach files outside Owelk's folders |
| 815b942 | 2026-12-10 batch | fix: a second launch never starts another Owelk on the same data while the first is busy |
| 562b536 | 2026-12-10 batch | fix: AI answers and notes never fetch pictures from the web (here also the Compare Papers result) |
| 7e7db99 | 2026-12-10 batch | fix: file names Owelk makes are ones Windows accepts too (src/FileNames.h; in uniqueFile, downloadTarget, localPaperPath, safeName) |
| 4b471e0 | 2026-12-10 batch | docs: the MIT license; the original notice kept and this fork's added below it |
| cfd8d5f | 2026-12-10 batch | feat: a paper deleted for good takes its PDF out of the sync folder (sync_gone; a chat's attachment counts as using the PDF) |
| 355d066 | 2026-12-10 batch | fix: Delete for good leaves alone a paper or chat restored in the meantime (taken as the ground for 21f014a) |
| 21f014a | 2026-12-10 batch | feat: deleting a paper for good clears the PDF's hidden copies (with the later chat_only condition; without forgetRelinksTo) |

The 2026-12-10 batch (the nine rows above) was written without a build: not compiled, tests not run.

## Skipped

| Upstream | Why |
|---|---|
| 5c1525f, 8e1fd0a | For You sync timing: built on upstream's For You (explain-all, summaries), which this fork's For You does not have. |
| 1b4b1c8, 6c00c7e | Cloned copies in the sync folder: built on upstream's sync passes (removeUnusedPapers, sendMissingPapers, FileCopy). |
| 46de7cd, 3796110, 4b68b1b, f901509 | Chat attachments syncing and their cleanup: upstream's sync engine (sync_gone, chat-files) and Words. |
| cfd387c, 23f15a4 | Settings categories and search: For You has a page of its own here (noted with 7048e9f). |
| bb8b2a8 | Mouse Back/Forward: left out with the For You port (noted with 7048e9f). |
| 959f08e (CI part) | Only its test change was taken (a5c53df). |
| 8c4b564, aeb7218, 777fc77 (focus mode, app icon) | Only the desktop pet's window, service and settings were taken; this fork has its own reading focus. |
| Picture theme colours (Theme.cpp's picture palette, ImagePalette) | 2026-11-05: the picture shows behind Home, around and through the pages; the interface keeps its theme's colours. |

## This fork only

| Here | What |
|---|---|
| (this commit) | A chat tab dragged back onto the AI panel opens there and the tab closes (AiPanel.claimDrop/dropTab); upstream only drags chats out of the panel. |
| 2026-12-10 batch | Show in Finder selects the paper's file, from the paper menu, Paper Details, the tab menu and the Files panel (src/ui/FileReveal); upstream has no such entry. |
| 2026-12-10 batch | Delete Paper and Its File…: the paper to Owelk's Trash and its PDF from its folder to the system Trash, after a question (deletePapersAndFiles, DeleteFilesDialog). |
| 2026-12-10 batch | The app keeps its icon in Finder and the Dock after tools/install-local.sh (AppIcon::removeBrokenIcon; the script leaves "Icon\r" alone). |
