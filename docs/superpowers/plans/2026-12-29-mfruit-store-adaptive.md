# mFruit Store: a window that fits every screen, plan

Spec: `docs/superpowers/specs/2026-12-29-mfruit-store-adaptive-design.md`.
Each task is tested before the next one starts.

- [x] **1. The list**: `StoreApp::categories`, `AppList::filter` (`""`,
  `"installed"` or a category) and `AppList::categories`; icons off the main
  thread (`FileIcons`). `tst_applist`, `tst_catalogue`, `tst_piapps`.
- [x] **2. The adaptive layout**: `StoreView.layout`, `NavButton`, the sidebar,
  the rail and the tabs; the grid; All Apps, Categories, Installed.
  `tests/qml/tst_layout.qml`, `tst_list.qml`.
- [x] **3. Buttons in the lists**, with progress. An app of Pi-Apps opens its
  page.
- [x] **4. Updates**: apps and system, Update All: `SoftwareUpdates`, from
  Settings, now in `desktop/common`; `AppList::filter` `"updates"`;
  `UpdatesHeader`, `UpdatesFooter`. `tests/qml/tst_updates.qml`,
  `test_store_updates_page`.
- [x] **5. Discover**, from a list in the package: `Discover`, `AppPicks`,
  `discover.json`. All Apps is the first tile in Categories.
- [x] **6. An app's page**: heading, screenshots, size and version:
  `AppPictures`, `Facts`, `Screenshots`. `tst_pictures`,
  `tests/qml/tst_apppage.qml`.
- [ ] **7. On the Pi with the owner**: scrolling, start, each width.
