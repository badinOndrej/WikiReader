# WikiReader TODO

## 1. PocketBook Hardware & System Polish
- [x] **Screen rotation (`EVT_ORIENTATION`)**: Handle portrait/landscape orientation changes and reflow/repaginate the active article cleanly.
- [x] **DPI / resolution scaling**: Scale header, footer, button, margin, and UI font sizes relative to screen size / `GetDeviceDPI()` so the UI fits 6", 7", 8", and 10" PocketBook models cleanly.
- [x] **Status bar / clock / battery / Wi-Fi**: Re-enable PocketBook's status panel (`PANEL_ENABLED` + `PanelHeight()` offset) or draw a compact clock, battery, and Wi-Fi indicator.
- [x] **True offline saving (image prefetching)**: When tapping **Save**, offer or automatically prefetch and cache all images in the article into SQLite so saved articles are 100% self-contained offline.
- [x] **Go to page**: Tapping the `X / Y` page indicator in the bottom bar opens a quick page-jump input / slider for long articles.
- [x] **App launcher icons**: Add PocketBook `.bmp` launcher icons (`icons/`) matching `MyNotes`.

## 2. Wikipedia Content & Rendering
- [x] **Tap-to-zoom image viewer**: Tapping an inline image opens a full-screen viewer with higher-resolution scaling and the full caption.
- [x] **Better tables & infoboxes**: Improve column alignment and allow expanding/collapsing long infoboxes and data tables instead of hard row caps.
- [x] **Math formula rendering**: Render Wikimedia `<math>` formulas cleanly (either via their rasterized PNG thumbnails or Unicode/symbol formatting instead of raw LaTeX `alt` text).
- [x] **Optional References / Footnotes**: Add a setting to include the References section and/or show inline citation popups on tap.
- [x] **Search suggestions (`Did you mean…`)**: Surface MediaWiki `searchinfo.suggestion` and exact-title shortcuts on the Search screen.
- [x] **Image loading indicator**: Show brief visual feedback when fetching uncached images on slow Wi-Fi connections.
- [x] **GIF support**: Including animations in the full-screen image viewer

## 3. Reading Ergonomics & Extras
- [x] **Find in article**: Search for a word or phrase inside the currently open article and jump between highlighted matches.
- [x] **Native PocketBook dictionary lookup**: Long-press a non-link word to look it up via InkView's `OpenDictionaryView()`.
- [x] **E-ink refresh cadence**: Make the full-refresh page interval configurable in Settings.
- [x] **Home screen discovery feed**: Optional *Featured Article* / *On This Day* card on the Home screen when online.
- [ ] **Offline `.zim` archive support (future)**: Optional local Kiwix `.zim` reader mode for fully offline Wikipedia without Wi-Fi.
- [x] **UI language**: Ability to change the UI language from the settings, not just articles
- [ ] **Clear search field**: Option to clear the search field for a new search
- [ ] **Image viewer slide to pan**: In zoomed-in mode in full-screen image viewer, sliding, rather than tapping, pans the image preview