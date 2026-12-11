# Known Issues

| ID | Severity | Issue | Plan |
|---|---|---|---|
| KI-001 | Medium | Asset import (hashing + copying) runs on the UI thread. Fine for images (about 2 ms each), but importing a large video file freezes the window until the copy finishes. | Move import to a worker with progress and cancel (Phase 3, before video assets matter). |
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
| KI-018 | Low | Image layers cannot be dragged on the canvas yet; position and size use spin boxes. | Direct manipulation comes with the Scene Studio canvas (Phase 3). |
| KI-019 | Info | `qoffscreen.dll` is copied next to the test executables so UI tests can run headless. The build folder therefore has one platform plugin the app does not need. | Packaging (Phase 9) deploys from a clean folder. |
