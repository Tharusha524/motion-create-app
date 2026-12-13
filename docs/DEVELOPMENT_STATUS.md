# Development Status

_Last updated: 2026-12-13 — version 0.8.27_

## Current phase: Phase 9 — Finalization (started)

| Item | Status | Notes |
|---|---|---|
| Full test pass | ✅ Done | Release (random order ×3), Debug and AddressSanitizer builds: core 274, UI 79 pass; no memory errors; Debug build fixed; steadier speed test; real AI writer passes (slow: 0.5 tokens/s today) |
| Light changes during a scene (0.8.8) | ✅ Done | The scene light is animatable (colour, strength, brightness, shadows: a **Light** row on the timeline); 7 light changes in the Motions list; story sentences "The sun sets.", "Night falls.", "Mia turns off the light." change the light, and the sun sinks / fades (TD-035) |
| More story words and Sinhala stories (0.8.9) | ✅ Done | 16 new motions with their animations (look, clap, point, nod, shake the head, bow, hug, cheer, think, shrug, kick, climb, sneak, shiver, lie down, eat, throw; 31 in all) and many more words for the old ones and for faces; stories written in Sinhala: cast, scene and narrator lines, motions, faces, names with endings, he / she / they, places and light |
| Style from a video, step 1 (0.8.10) | ✅ Done | Story Studio → **Style from Video…** watches a cartoon (FFmpeg, offline) and finds its shots, light, look, pace, camera, palette and the colours its characters wear (clothes, skin, hair); new characters, built scenes, light, camera and moment lengths follow it; optional video shape (TD-036) |
| Style from a video, step 2 (0.8.11) | ✅ Done | Story Studio → **Draw Backgrounds…**: a local image model (stable-diffusion.cpp `sd-cli`, e.g. SD-Turbo; optional, not shipped) draws an empty cartoon background per scene from its place words (English and Sinhala), light and the video style's colours; the picture replaces the simple background when built, one undo step (TD-037). Drawn characters wait for rigging (limit 3) |
| Picture characters (0.8.12) | ✅ Done | Character Studio → **Picture Character…**: pictures of one character (files or a split sheet, background removed) for standing, walking, running, sitting, waving and faces; the picture follows the pose, so every motion and story works; three clicks on eyes and mouth give blinking, talking and face changes (TD-038) |
| Sharper pictures (0.8.13) | ✅ Done | **Make Sharper** / **Make All Small Sharper** in the Picture Character window: small pictures become 4× bigger and sharper with a local AI upscaler (Real-ESRGAN anime model run by the drawing program, about 20 s a picture on the laptop), else the simple way; face marks stay (TD-039) |
| Smooth picture characters (0.8.14) | ✅ Done | Click 13 joints on the standing picture (front or side view): it is cut into body, head, upper arms, forearms, thighs and shins along its outlines, the body behind the arms is filled in, and every motion bends the parts smoothly (walking, waving, both arms up, knees bending with the feet on the ground, head tilts); "Try a move" shows it in the window; an eraser clears background left inside a picture (TD-040) |
| Optional Gemini helper (0.8.27) | ✅ Done | **Settings → Online AI (Gemini)**: off by default; your own API key, stored encrypted for your Windows user (never in a project or log); **Test**; model names. When on: Draw Backgrounds / Draw Things can draw with **Gemini online** (seconds instead of minutes); **Draw with Gemini…** in the Picture Character window draws a described character in a T-pose (joints found by themselves); **Ask Gemini** in Check Story chooses motions for unknown verbs. Needs the internet, may cost money, sends the request's words and pictures to Google (TD-053) |
| Fixing joints and face marks by hand (0.8.26) | ✅ Done | Picture Character window: a joint (found by itself or clicked) or a face mark in the wrong place is **dragged** to its place; the point under the mouse grows and shows its name; the **arrow keys** nudge the chosen point (Shift: 10 pixels); **Undo** takes back moved points too; a click away from a finished set no longer starts the marking again (Clear Joints / Clear Face do) (TD-052) |
| WebM and see-through video (0.8.25) | ✅ Done | Export to **WebM** (VP9 + Opus) and **MOV for video editors** (ProRes 422 HQ, or 4444 with alpha); **See-through background**: only the characters and what they hold, for WebM, ProRes and PNG images, to lay over other video. The app's own FFmpeg now has libvpx, libopus (BSD) and ProRes; formats an FFmpeg cannot make are greyed out (TD-051). The installer work (0.8.16) is merged into this line |
| Episodes and render queue (0.8.24) | ✅ Done | Production Studio: **episodes** — named films of chosen scenes in their own order, beside the whole film (New Episode / Rename / Delete, undoable, saved in project.json); **render queue** — **Add to Queue** / **Add All Episodes**, then **Start Queue**: exports made one after another in the background, **Stop** keeps the rest waiting, a failed one does not stop the others (TD-050) |
| AI-drawn things (0.8.23) | ✅ Done | Story Studio → **Draw Things…** (also from Check Story): the AI drawing model draws each thing the story names (biscuit packet, cup, ball …) alone on white; it is cut out, cropped, takes the style colours and is used in every scene that names it, held and given like before; things not drawn stay simple shapes (TD-049) |
| Fix-up brush for pictures (0.8.22) | ✅ Done | Picture Character window → *Click on the picture to → Fix with a brush*: **Mend** covers stray lines, spots and leftover background with the colours around it; **Paint a colour** (right-click the picture to take a colour); **Erase**; brush size as seen; **Undo** for brush strokes and background erasing (TD-048) |
| Effects and transitions (0.8.21) | ✅ Done | Weather over a scene (rain, snow, falling leaves, sparkles, fog, smoke, dust) with amount and wind; glow and blur of the whole picture; scenes start with a cut, fade, dissolve or wipe in the finished video; story words ("raining", "misty", "වැස්ස", "මීදුම") set the weather and story scenes fade in (TD-047) |
| T-pose pictures (0.8.20) | ✅ Done | A picture drawn in a T-pose gets its 13 joints by itself (on adding it, or **Find Joints**); arms drawn held out hang down when the pose says nothing; the body ends at the shoulder of an arm held out, and thin scraps of an arm's edge are left out of the body — clean moves with nothing hidden (TD-046) |
| Smoother bending (0.8.19) | ✅ Done | Rigged pictures bend their elbows and knees smoothly: each arm and leg is one picture, rigid away from the joint and drawn through a small mesh around it that blends the two parts' turns — no cut-out edge at the joint (TD-045) |
| Holding things (0.8.18) | ✅ Done | Four new motions — give, take, hold, pick up (35 in all, English and Sinhala words); things a moment names come into the scene (a drawn picture or a simple shape) and sit in a character's hand (a new **Held by** track); stories give, take, pick up, hold and eat things, the giver and taker facing each other (TD-044) |
| Check Story (0.8.17) | ✅ Done | Story Studio → **Check Story…**: characters, places, things and actions the story needs, each ready / made when building / missing, with fixes (nearest motion for unknown verbs, draw a background for a stand-in place); people named by who they are ("the kid", "the shop owner", Sinhala too) become characters with a fitting look; an unknown verb's doer is the name before it (TD-043) |
| Installer with FFmpeg (0.8.16) | ✅ Done | `scripts\make-installer.bat` makes `CartoonForgeStudio-<version>-Setup.exe` (Inno Setup, per-user, no admin): the app, only the Qt parts it loads, ONNX Runtime, whisper.cpp, the C++ runtime, licences, and an FFmpeg built for the app (LGPL only, no OpenH264, with its source); Quick Sync greyed out when the FFmpeg lacks it (TD-042) |
| Mouth shapes from the voice (0.8.15) | ✅ Done | Lip sync reads the mouth shape from the sound every 10 ms — vowels from their formants (linear prediction, scaled to the voice's pitch), hiss for teeth, a hum for closed lips — so shapes follow the real timing and work for Sinhala, any voice and recordings; English spelling is only the fallback (TD-041) |
| Fixing the fixable limits | In progress | 1 light changes ✅ · 2 more story verbs + Sinhala stories ✅ · 3 rigging for picture characters ✅ · 4 mouth shapes from the voice ✅ · 5 FFmpeg in the installer ✅ |
| Future build list | Planned | In order: smoother bending (no visible joint edges) · effects and transitions (rain, snow, smoke, glow, blur, fade, wipe) · simple fix-up brush · AI-drawn things for stories · episodes and a render queue · WebM and transparent video export · small manual fix tools (move a joint) · optional Gemini drawing (needs internet; the app stays offline-first). Heavy manual tools (frame-by-frame drawing, Xsheet, graph editor, node compositing) are low priority: the app makes cartoons from stories |
| Speed tuning | Next | AI writer speed first |

## Phase 8 — Advanced ✅

| Item | Status | Notes |
|---|---|---|
| Facial animation (0.8.0) | ✅ Done | New character values *Mouth shape*, *Blink*, *Look left/right*, *Look up/down* (TD-028), keyable in the Animation Studio; six drawn talking mouths, closing lids, moving pupils |
| Mouth shapes in lip sync (0.8.0) | ✅ Done | Lip sync shapes the mouth from the words of the line (English spelling rules) as well as the loudness |
| Blink / Look around motions | ✅ Done | 14 motions in all |
| Story scenes come alive | ✅ Done | Built characters blink every 2.5–5 s (repeatable) and look at whoever speaks |
| Parallax (0.8.1) | ✅ Done | **Depth** per object in the Scene Studio (TD-029); far layers move and zoom less when the camera moves; built-in backgrounds have depths and wider ground |
| Camera moves (0.8.1) | ✅ Done | Pan left / right, zoom in / out, slow drift in the Motions list |
| Lighting and shadows (0.8.2) | ✅ Done | Scene **Lighting** in the Scene Studio: 6 presets, light colour, brightness, shadow direction/length/darkness (TD-030); objects **cast shadows** (characters by default) and **glow**; built-in backgrounds come lit |
| Smarter scene building (0.8.3) | ✅ Done | Time of day from the words → scene light (editable per storyboard scene); conversations stand closer; "walks to the bench" ends at the bench; a story camera that pushes in toward the speaker and goes wide for big moves, or **Keep the camera still** (TD-031) |
| Turning round (0.8.4) | ✅ Done | Facing is an animated value (**Facing left** in the Animation Studio, **Turn around** motion); story characters turn to walk to things or people behind them and turn back on arrival; "turns to Mia" (TD-032) |
| 3D module (0.8.5) | ✅ Done | glTF 2.0 / GLB import (a .gltf is packed into one .glb), own software renderer (`cf_model3d`): cartoon, soft or flat looks with outline; turn, tilt and the model's motions (skins, node animation) keyed on the timeline; Robot and Toy rocket samples (TD-033) |
| Guided build tour (0.8.6) | ✅ Done | **Show me how it's built** in the Story Studio: after Build Scenes a drawn cursor replays the build — new characters made part by part in the Character Studio (0.8.7), scenes, characters dragged in, motions and playback, voices — with captions, **Faster**, **Skip to end** / Esc; the build itself is already done in one undo step (TD-034) |
| Tests | ✅ 353/353 | Core 274, UI 79 (the optional real-model AI writer test is run on its own, see TEST_REPORT) |

## Phase 7 — AI Integration ✅ (text-to-speech, lip sync, subtitles, speech recognition and the AI story writer)

| Item | Status | Notes |
|---|---|---|
| Speech engine plugins | ✅ Done | `speech::SpeechEngine` / `SpeechRegistry` (TD-024): voices with language, size, memory and licence; thread-safe; offline only |
| Windows voices | ✅ Done | SAPI 5, Desktop and OneCore voices (here: David, Mark, Zira + Desktop David/Zira); ~30–300 ms per line |
| Voice models | ✅ Done | Optional VITS ONNX voices described by `voice.json` (letters, romanize tables, blanks); ONNX Runtime loaded only when used; tokens checked against the models' own test files (Sinhala Roshan and Sanuki: 6/6 lines each); ~3–4 s for the first line (model load) |
| Voice manager | ✅ Done | Settings → Voices: table, try a voice, default voice, speed, models folder, ONNX Runtime path, status |
| Story Studio | ✅ Done | Voice per cast member and for the narrator (Automatic = different voices in turn); **Make Voices** fills the placeholders of the built scenes in one undo step, or makes them again; chosen voices survive a new storyboard |
| Audio Studio | ✅ Done | **Speak…** dialog (line, voice, Listen) replaces the selected line or adds one at the playhead; **Voice All Lines** for the scene; recording a placeholder clears its voice |
| Lines | ✅ Done | Clips keep `speaker`, `line`, `voice` |
| Lip sync (0.7.1) | ✅ Done | Mouth follows loudness (closed / small / half / wide) for made voices and story recordings; **Lip Sync** button for any clip (TD-025) |
| Timing (0.7.1) | ✅ Done | A story line longer than planned moves the rest of the scene (animation and sound) later |
| Subtitles (0.7.2) | ✅ Done | From each clip's words: `.srt` file and/or words in the picture on export (TD-026) |
| Speech recognition (0.7.2) | ✅ Done | Optional whisper.cpp: **Transcribe** / **Transcribe All** in the Audio Studio; Settings → Speech recognition (models, language, folders) |
| AI story writer (0.7.3) | ✅ Done | Optional local GGUF model (llama.cpp in the `cf_llm` helper, TD-027): Story Studio → **AI Writer…** turns a story into a script or writes one from an idea; text streams in, Stop, edit, **Use This Script** (one undo step) and Make Storyboard; Settings → AI story writer |
| Tests | ✅ 307/307 | Core 235, UI 72. See TEST_REPORT |

## Workspaces

| Workspace | State |
|---|---|
| Dashboard | Working |
| Character Studio | Working |
| Scene Studio | Working |
| Animation Studio | Working |
| Audio Studio | Working |
| Production Studio | Working |
| Asset Library | Working (foundation) |
| Settings | Working |
| Story Studio | Working |

## Next

1. Phase 9 (Finalization): full test pass, performance tuning,
   crash-recovery testing, installer (Inno Setup), user documentation,
   licence audit and SBOM, Windows packaging.
