# Development Roadmap

Each phase ends only when its important workflows are implemented, tested
and documented, and it has no critical failures (development rules 22–23).

| Phase | Scope | Key deliverables |
|---|---|---|
| **1 — Foundation** ✅ | Shell and data | CMake/Qt app, dashboard, theme, project manager, SQLite, autosave/recovery, asset manager, settings |
| **2 — Character Studio** ✅ | Characters | Undo framework; character model; original part library; face/body/clothing customization; expressions; character library; PNG/SVG import and export |
| **3 — Scene Studio** ✅ | Composition | Custom QPainter 2D canvas (TD-015); layers (lock/hide/order); characters, images and shapes; drag-and-drop from palettes; camera frame; templates; scene save/autosave/recovery; background asset import worker (TD-016) |
| **4 — Animation Engine** ✅ | Motion | Frame-based timeline stored in each scene (TD-017); tracks and keyframes with move/copy/paste; step, linear, ease and Bézier interpolation with a curve editor; character joints with two-bone IK for arms and legs; camera animation; 12 presets as keyframe generators; real-time preview with quality levels and a character sprite cache (TD-018) |
| **5 — Audio & Production** ✅ | Sound and export | Sound tracks stored in each scene (scene format 3); miniaudio decoding, playback and recording (TD-020); trim, fades, volume, waveforms; film order (TD-021); export via `ffmpeg.exe` as a separate program (TD-019): MP4 with `h264_mf`/`h264_qsv` + AAC, GIF, PNG sequence, WAV; background export with progress, estimate, cancel, logs |
| **6 — Story Generation** ✅ | Automatic mode | Rule-based offline parser → editable storyboard stored in project.json (TD-022); casting from the character library or new characters; backgrounds from templates; action→animation preset mapping with warnings; dialogue placeholders on the sound tracks (TD-023); built as ordinary scenes in one undo step, rebuilt in place |
| **7 — AI Integration** ✅ | Optional plugins | **Done (0.7.0): text-to-speech** — speech engine plugins (TD-024), voice manager in Settings (name, language, size, licence, RAM), Windows voices and optional VITS voice models on ONNX Runtime, Make Voices / Speak fill dialogue placeholders; **0.7.1: lip sync and timing** (TD-025); **0.7.2: subtitles and whisper.cpp speech recognition** (TD-026); **0.7.3: AI story writer** — a local GGUF model (llama.cpp, separate `cf_llm` helper) writes a script the rule-based parser reads (TD-027). Nothing bundled by default and nothing sent online |
| **8 — Advanced** | Polish features | **Started (0.8.0): facial animation** — six mouth shapes from the words of a line, blinks and eye looks as animation keys, Blink / Look around motions, story scenes blink and look at the speaker (TD-028); **0.8.1: parallax** — a depth per object, camera moves, backgrounds with depth (TD-029); **0.8.2: lighting and shadows** — light presets per scene, soft cast shadows, glowing lights (TD-030); **0.8.3: smarter scene building** — time of day from the words, closer staging for conversations, walking to named things, a story camera (TD-031); **0.8.4: turning round** — facing is animated, Turn around motion, story characters turn to walk to things behind them (TD-032); **0.8.5: 3D module** — glTF/GLB models imported and drawn as cartoons in 2D scenes, turn, tilt and the model's own motions on the timeline, two sample models (TD-033); **0.8.6: guided build tour** — a cursor shows how a story is built, step by step (TD-034); **0.8.7:** the tour also makes the new characters in the Character Studio. Phase 8 done |
| **9 — Finalization** | Ship | **Started:** full test pass done (release, debug and AddressSanitizer builds). To do: performance tuning, crash-recovery testing, installer (Inno Setup), user documentation, licence audit and SBOM, Windows packaging |

## Cross-cutting rules

- Same project format and engine for manual and automatic creation.
- Core libraries stay UI-free and testable.
- Optional components (FFmpeg, AI and 3D) load on demand; the editor works
  without them.
- Licence check before adding any dependency, model or asset.
