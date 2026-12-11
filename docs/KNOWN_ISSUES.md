# Known Issues

| ID | Severity | Issue | Plan |
|---|---|---|---|
| KI-004 | Low | On the D: HDD, creating a project takes about 0.9 s and saving about 0.5 s. No progress indicator is shown (wait cursor only). | Acceptable for now; revisit if documents grow. |
| KI-005 | Low | Renaming a project does not rename its folder. This is deliberate, but it may surprise users. Explained in a tooltip. | Consider "Rename folder too" later. |
| KI-006 | Low | Beginner/Advanced currently only toggles technical details (memory monitor, asset hashes and paths). | Gains meaning when rigging and keyframe tools exist. |
| KI-007 | Low | No first-run wizard, sample projects or tutorials yet. | Phase 9 (samples need original artwork first). |
| KI-008 | Low | `windeployqt` copies more than needed: Qt6Network, TLS plugins, `dxcompiler.dll`, `dxil.dll`, and the unused ODBC/PostgreSQL/Mimer SQL drivers. Version 6.8.3 ignores `--exclude-plugins` for sqldrivers (verified). Unused files are never loaded, but they enlarge the deployment. | Trim during installer work (Phase 9). |
| KI-009 | Low | The executable has no embedded `.ico` (the window icon is set at runtime). | Add during packaging. |
| KI-011 | Info | Locking (`QLockFile`) on network drives is untested. | Document projects on network drives as unsupported, or test. |
| KI-012 | Info | The FFmpeg build on the dev machine contains OpenH264 compiled in, which Cisco's patent licence does not cover. | Do not ship it; see TD-008 (Phase 5). |
| KI-014 | Info | The linker occasionally fails with `LNK1104: cannot open file ...exe` right after a clean build. No process was holding the file; running the build again succeeds. Probably antivirus scanning the freshly written executable (not confirmed). | Rerun the build. Consider excluding `build\` from real-time scanning on the dev machine. |
| KI-013 | **Medium** | The C: drive on the dev machine is now **full (0 GB free)**. Settings and logs live on C: (small) and may fail to save. The compiler also failed to write temp files there (error C1069), so the build script now keeps temp files in `build\tmp` on D: (`CF_TEMP`). | Free space on C:. Consider an option to keep settings/logs on D: (Phase 9). |
| KI-015 | Low | Asset imports and removals are not undoable (TD-006). Undoing a character import removes the character but keeps its imported images in the Asset Library. | Acceptable; revisit if users find it confusing. |
| KI-016 | Low | Characters built from images have no expressions (the face is part of the artwork). | Per-expression layers in Phase 4 (rigging) or later. |
| KI-017 | Low | Library thumbnails are drawn on the UI thread (about 4.6 ms each, cached per version). Fine for hundreds of characters. | Move to a background job if libraries get very large. |
| KI-018 | Low | In the Character Studio, image layers still use spin boxes for position and size (scene objects can now be dragged in the Scene Studio). | Reuse the scene canvas handles for character layers (Phase 4, with bone editing). |
| KI-019 | Info | `qoffscreen.dll` is copied next to the test executables so UI tests can run headless. The build folder therefore has one platform plugin the app does not need. | Packaging (Phase 9) deploys from a clean folder. |
| KI-020 | **Medium** | The scene canvas redraws every visible object on each update, with no caching. A template scene draws in 9 ms, but a busy scene (park + 20 characters + 100 shapes) takes **106 ms per frame**, so dragging feels choppy (about 10 fps). Characters are the expensive part (vector drawing). | Cache each character's drawing as an image while it is not being edited, and redraw only what changed (early Phase 4, needed for animation preview anyway). |
| KI-021 | Low | Scene editing has no multi-select, grouping, snapping guides or copy/paste between scenes yet. | Add with the Animation Studio work (Phase 4) or polish (Phase 8). |
| KI-022 | Low | Characters in a scene show their expression, but their pose can only be changed by the Animation Studio (the pose is already stored per object). | Phase 4. |
| KI-023 | Low | Scene list thumbnails are drawn on the UI thread (small, cached per change). | Move to a background job if projects get many large scenes. |
| KI-024 | Low | During an import, a duplicate file is detected only after it has been copied; the copy is then deleted (TD-016). | Acceptable. |
| KI-025 | Info | Templates are made of simple shapes only. There is no bundled background artwork, because only original, licence-clear art may ship. | Add original artwork packs in Phase 9 (samples), or let users import their own. |
| KI-026 | Info | Headless (offscreen) UI tests cannot trigger window-level keyboard shortcuts; the scene canvas therefore also handles Ctrl+D itself, and that path is what the test covers. | None needed. |
