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
| KI-012 | Info | The FFmpeg build on the dev machine contains OpenH264 compiled in, which Cisco's patent licence does not cover. | Do not ship it; see TD-008. Phase 5 runs it only as an external program in the dev build (copied to `bin/ffmpeg`); choose the FFmpeg build to ship (without OpenH264) in Phase 9. |
| KI-014 | Info | The linker occasionally fails with `LNK1104: cannot open file ...exe` right after a clean build. No process was holding the file; running the build again succeeds. Probably antivirus scanning the freshly written executable (not confirmed). | Rerun the build. Consider excluding `build\` from real-time scanning on the dev machine. |
| KI-013 | **Medium** | The C: drive on the dev machine is now **full (0 GB free)**. Settings and logs live on C: (small) and may fail to save. The compiler also failed to write temp files there (error C1069), so the build script now keeps temp files in `build\tmp` on D: (`CF_TEMP`). | Free space on C:. Consider an option to keep settings/logs on D: (Phase 9). |
| KI-015 | Low | Asset imports and removals are not undoable (TD-006). Undoing a character import removes the character but keeps its imported images in the Asset Library. | Acceptable; revisit if users find it confusing. |
| KI-016 | Low | Characters built from images have no expressions (the face is part of the artwork). | Per-expression layers in Phase 4 (rigging) or later. |
| KI-017 | Low | Library thumbnails are drawn on the UI thread (about 4.6 ms each, cached per version). Fine for hundreds of characters. | Move to a background job if libraries get very large. |
| KI-018 | Low | In the Character Studio, image layers still use spin boxes for position and size (scene objects can now be dragged in the Scene Studio). | Reuse the scene canvas handles for character layers (Phase 4, with bone editing). |
| KI-019 | Info | `qoffscreen.dll` is copied next to the test executables so UI tests can run headless. The build folder therefore has one platform plugin the app does not need. | Packaging (Phase 9) deploys from a clean folder. |
| KI-020 | Low | ~~Busy scenes redraw slowly~~ — **fixed in Phase 4**: characters are drawn from a sprite cache (TD-018), 20 characters 54 → 6.7 ms per frame. A character whose pose changes every frame (during animation) still misses the cache on that frame; very large scenes (> 500 objects) remain untested. | Measure during Phase 5 export work. |
| KI-021 | Low | Scene editing has no multi-select, grouping, snapping guides or copy/paste between scenes yet. | Add with the Animation Studio work (Phase 4) or polish (Phase 8). |
| KI-022 | Low | ~~Pose only editable in the Animation Studio~~ — the Animation Studio now poses characters (joints, IK). The Scene Studio itself still has no pose controls; it shows frame 0. | Acceptable: posing belongs to animation. |
| KI-023 | Low | Scene list thumbnails are drawn on the UI thread (small, cached per change). | Move to a background job if projects get many large scenes. |
| KI-024 | Low | During an import, a duplicate file is detected only after it has been copied; the copy is then deleted (TD-016). | Acceptable. |
| KI-025 | Info | Templates are made of simple shapes only. There is no bundled background artwork, because only original, licence-clear art may ship. | Add original artwork packs in Phase 9 (samples), or let users import their own. |
| KI-026 | Info | Headless (offscreen) UI tests cannot trigger window-level keyboard shortcuts; the scene canvas therefore also handles Ctrl+D itself, and that path is what the test covers. | None needed. |
| KI-027 | Low | `AssetImport.EventLoopKeepsRunningDuringLargeImport` sometimes fails when the **whole** core suite runs (longest UI gap 528–1702 ms vs. the 500 ms limit) because other tests load the HDD at the same time. Run alone it passes (gaps 21–331 ms, three runs). Not caused by Phase 4 code. | Move the test to a separate "performance" label, or raise the limit on HDD machines. |
| KI-028 | Low | Not measured yet: preview speed with many characters whose pose changes every frame (a changing pose misses the sprite cache). Playback stays in real time by skipping frames, and the dropped-frame count is kept. | Measure; use Half/Quarter quality meanwhile; consider caching poses per frame. |
| KI-029 | Low | No animation layers/clips (grouping keys into reusable blocks), no onion skinning, no per-key easing for text (expression) tracks. Copy/paste of keys works only within one scene. | Phase 8 (polish). |
| KI-030 | Info | Bézier handles accept overshoot (y outside 0..1), so a value can briefly go past its key — intentional for "bounce" effects. | None. |
| KI-031 | Low | Decoded sounds are kept in memory (about 23 MB per stereo minute, up to 1 GB, then the least used are dropped). A film with hours of music would use a lot of RAM while exporting. | Stream long files from disk if needed. |
| KI-032 | Low | Audio editing basics only: no sound while scrubbing, no solo, no snapping clips to each other, no crossfades, no volume keyframes, no sound in the Scene Studio. Fades are linear. | Phase 8 (polish). |
| KI-033 | Low | Recording uses Windows' default microphone; there is no device chooser or input gain. Playback uses the default output. | Add device choice in Settings. |
| KI-034 | Low | Export draws frames on one thread. Measured only for test scenes (MP4 640×360, 48 frames with sound: under 1 s). Long 1080p films with many characters are not measured yet. | Measure; draw frames on several threads if needed. |
| KI-035 | Info | Imported videos are used only for their sound; their pictures cannot be placed in scenes yet. | Later phase. |
| KI-036 | Info | With sound, playback starts when the sound card first asks for sound (a short delay on some devices), so picture and sound begin together. | None. |
