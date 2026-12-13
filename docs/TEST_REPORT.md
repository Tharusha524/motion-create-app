# Test Report

## Run: 2026-12-13 — optional Gemini helper, version 0.8.27

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **344 passed**, 14 skipped (need real models, a Gemini key or `CF_TEST_*` files) |
| Release UI | `cf_ui_tests` | **98 / 98 passed** |
| Real HTTPS | `Gemini.RealService` with `CF_TEST_GEMINI_HTTPS=1` (a made-up key, one tiny request to Google) | Google answered over HTTPS; the made-up key became "Google did not accept the API key" — the address and the key header are right |
| Installer | `scripts/make-installer.bat` | `CartoonForgeStudio-0.8.27-Setup.exe`, 36 MB, with Qt Network and `tls\qschannelbackend.dll`; the gathered app starts with a bare `PATH` and loads its own Qt Network |

New tests (against a stand-in Gemini server on 127.0.0.1, no key or money needed):
**Gemini.RequestsAreWrittenRight**, **Gemini.AnswersAndErrorsAreRead**, **Gemini.JobsTalkToTheServer**
(the key only in the header; 429; turned off sends nothing; no connection),
**Gemini.TheKeyIsStoredEncrypted** (DPAPI round trip; the key not in the settings file),
**GeminiUi.SettingsKeepTheKeySafeAndTestIt**, **GeminiUi.DrawsThingsOnline**,
**GeminiUi.DrawsACharacterInATPose** (cut out, joints found; a blocked request adds nothing) and
**GeminiUi.ChoosesMotionsForUnknownVerbs**. Not run: real drawing with a real key (it costs money);
`CF_TEST_GEMINI_KEY` runs it.

## Run: 2026-12-13 — fixing joints and face marks by hand, version 0.8.26

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **340 passed**, 13 skipped (need real models or `CF_TEST_*` files) |
| Release UI | `cf_ui_tests` | **94 / 94 passed**; the new test also passed 5 times in a row |

New test: **CharacterStudio.MisplacedJointsAndMarksAreDragged** — a click away from 13 placed joints
changes nothing; the left elbow dragged with real mouse events lands within 1 % and the others stay;
arrow keys move it 2 and 10 preview pixels, undone in one step; a press away from the joints drags
nothing; Undo puts the elbow back; face marks moved (eyes kept left to right), undone, and Clear Face
starts again. A screenshot showed the name label missing at first (its box was measured from an
empty bounding rectangle); fixed by measuring the text's width and line height.

## Run: 2026-12-13 — WebM and see-through video, version 0.8.25

The installer branch was merged in first; everything below ran with the
shipped FFmpeg, rebuilt with libvpx 1.17, libopus 1.6 and ProRes
(16.5 MB, still only Windows DLLs).

| Run | Command | Result |
|---|---|---|
| Merge check | `cf_core_tests`, `cf_ui_tests` after merging, old shipped FFmpeg | **336** and **92 / 92 passed** |
| Release core | `cf_core_tests` | **340 passed**, 13 skipped (need real models or `CF_TEST_*` files); `Transparent.WebmAndProResThroughFfmpeg` runs (not skipped) |
| Release UI | `cf_ui_tests` | **93 / 93 passed** (`WebmProResAndSeeThrough` makes a see-through WebM) |
| Without VP9 | the same two new tests with the old FFmpeg | Pass: WebM greyed out and refused with the encoder named |
| Encoding speed | the shipped FFmpeg, 96 frames scaled to 1920 × 1080 | H.264 (Windows) 132 fps, VP9 46 fps, VP9 see-through 20 fps, ProRes 4444 16 fps |
| Installer | `scripts/make-installer.bat` | `CartoonForgeStudio-0.8.25-Setup.exe`, 35 MB, with the libvpx and Opus licences beside FFmpeg; the gathered app starts with a bare `PATH` and loads only its own Qt (no D3Dcompiler) |

New tests: **Transparent.OnlyCharactersAndWhatTheyHold**, **Transparent.FramesAreSeeThroughAndLit**,
**Transparent.PngImagesKeepTheSeeThroughParts**, **Transparent.WebmAndProResThroughFfmpeg** (alpha
read back through `alphaextract`; ProRes colours within 6/255; WebM with Opus sound) and
**ProductionStudio.WebmProResAndSeeThrough**.

Found and fixed: the installer script still copied `D3Dcompiler_47.dll`, which the build no longer
deploys (it worked before only because an old copy lay in the main build folder); Windows has its own.

## Run: 2026-12-13 — episodes and render queue, version 0.8.24

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **336 passed**, 13 skipped (need real models or `CF_TEST_*` files) |
| Release UI | `cf_ui_tests` | **92 / 92 passed**; the two new tests also passed 5 times in a row (`--gtest_repeat=5`) |

New tests: **ProjectManifest.EpisodesRoundTrip**, **ProductionStudio.EpisodesHaveTheirOwnScenes** and
**ProductionStudio.RenderQueueMakesExportsInTurn** (two episodes as WAV plus a scene as PNG frames;
stop at once, then start again; files checked).

## Run: 2026-12-13 — AI-drawn things, version 0.8.23

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **335 passed**, 13 skipped (need real models or `CF_TEST_*` files) |
| Release core, real model | `Drawing.RealThings` with SD-Turbo (CPU) on biscuit packet, cup, umbrella, ball, book, phone | All six drawn (35–190 s each, the model loaded each time). The first cut-out (edge flood) kept only the biscuit packet: the model draws dark corners and a speckled off-white. After the fix (decide on a blurred copy, keep the biggest piece) `Drawing.RealThingCutOut` cut out **all six** cleanly; a cast shadow apart from the thing is dropped, one touching it stays |
| Release UI | `cf_ui_tests` | **90 / 90 passed** |

New tests: **Drawing.ThingsAreDrawnAlone**, **StoryCheck.DrawnThings**, **StoryStudio.DrawsThingsWithAI**,
and the real-model **Drawing.RealThings** / **Drawing.RealThingCutOut**.

## Run: 2026-12-13 — fix-up brush, version 0.8.22

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **333 passed**, 11 skipped (need real models or `CF_TEST_*` files) |
| Release UI | `cf_ui_tests` | **89 / 89 passed** |

New tests: **PictureCharacter.FixUpBrush** and **CharacterStudio.PictureFixUpBrush**.

## Run: 2026-12-13 — effects and transitions, version 0.8.21

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **332 passed**, 11 skipped (need real models or `CF_TEST_*` files) |
| Release core, pictures | `Effects.PicturesToLookAt` with `CF_TEST_EFFECTS_OUT` on a park scene | Rain, snow, leaves, sparkles with glow, fog, smoke and dust look right |
| Release UI | `cf_ui_tests` | **88 / 88 passed** |

New tests: **Effects.SavedWithTheScene**, **Effects.WeatherIsDrawnAndMoves**,
**Effects.GlowLightensAndBlurSoftens**, **Effects.TransitionsMixTwoPictures**,
**Effects.FilmUsesTheTransition** and **Effects.StoryWordsSetTheWeather**.

## Run: 2026-12-13 — T-pose pictures, version 0.8.20

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **326 / 326 passed** |
| Release core, real picture | `Rig.RealPicture` with `CF_TEST_RIG_JOINTS=auto` on the user's T-pose office worker (1199 × 1312) | Joints found by themselves within a few percent of hand-placed ones; standing with arms down, waving, walking, knees bent and both arms up are clean (no smears, lines or sleeve stubs) |
| Release UI | `cf_ui_tests` | **88 / 88 passed** |

New tests: **Rig.TPosePictures** (joints of a drawn T-pose figure; arms hang
down at rest and are held out at 80°; other pictures give nothing) and
**CharacterStudio.TPosePicturesGetTheirJoints** (joints set on adding a
T-pose picture, not for another picture; Find Joints again after clearing).

## Run: 2026-12-13 — smooth elbows and knees, version 0.8.19

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **325 / 325 passed** (skipped: need real models or `CF_TEST_*` files) |
| Release core, real picture | `Rig.RealPicture` on the user's front-view office worker (4× sharper) in six poses | Knees and elbows bend in a smooth curve (squat, walking); no mesh lines |
| Release UI | `cf_ui_tests` | **87 / 87 passed** |

New test: **Rig.LimbsBendSmoothlyAtTheJoint** — each arm and leg is also one
picture; a bent forearm is drawn all the way from the elbow to the hand, and
the elbow's outside corner is filled.

## Run: 2026-12-13 — holding things, version 0.8.18

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **324 / 324 passed** (skipped: need real models or `CF_TEST_*` files) |
| Release UI | `cf_ui_tests` | **87 / 87 passed** |

New tests:

| Test | Covers |
|---|---|
| Holding.HeldByIsSavedAndAnimated | Saved and loaded, the text form, things can be held and characters cannot |
| Holding.ThingsFollowTheHand | The right and left hands at rest and reaching; a held thing drawn in the hand, in front of its holder; a flipped holder; a missing holder |
| Holding.MotionsForHoldingThings | The four motions exist; give reaches and comes back, take ends holding, pick up bends down |
| Holding.StoriesGiveTakeAndEatThings | Giving from Mia to Leo (held by each in turn, Leo takes, facing each other); roles with a drawn biscuit packet that is eaten; picking up a book (a shape); a bench the scene has is not added again |

## Run: 2026-12-13 — Check Story, version 0.8.17

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **320 / 320 passed** (skipped: need real models or `CF_TEST_*` files) |
| Release UI | `cf_ui_tests` | **87 / 87 passed** |

New tests:

| Test | Covers |
|---|---|
| StoryRoles.PeopleNamedByWhoTheyAre | Roles after "the"/"a"/"her" and at the start of a sentence, "old man" over "man", names and other words are not roles, Sinhala roles without their case ending, role lookup |
| StoryRoles.TheyBecomeCharactersWithAFittingLook | "the kid", "the shop owner" in the cast, doing their motions and faces; grandpa grey with glasses, a short kid, a police officer's jacket and cap, a mother's hair |
| StoryCheck.ThingsAStoryNames | "biscuit packet", plurals, "ice cream", nothing in a plain sentence, Sinhala things |
| StoryCheck.NearestMotions | gives, hugged, stopped, drinking, picks up, unknown verbs |
| StoryCheck.ListsWhatIsReadyMadeOrMissing | Library character ready, role characters made, a stand-in place, missing things, an unknown verb's doer and nearest motion; choosing the motion fixes it |
| StoryStudio.CheckStoryListsAndFixesThenBuilds | The window's four groups, Draw Backgrounds offered, one motion by hand and the nearest for the rest, one undo step, building makes the kid and the shop owner |

## Run: 2026-12-13 — installer with the app's own FFmpeg, version 0.8.16

| Run | Command | Result |
|---|---|---|
| Release core, shipped FFmpeg | `cf_core_tests` with `bin/ffmpeg` = the FFmpeg built by `scripts/build-ffmpeg.bat` | **315 / 315 passed** (MP4 and GIF export, OGG/MP3/FLAC and video sound, studying a video) |
| Release UI, shipped FFmpeg | `cf_ui_tests` | **86 / 86 passed** |
| Installer | `scripts/make-installer.bat` | `CartoonForgeStudio-0.8.16-Setup.exe`, 35 MB; the gathered app starts with a bare `PATH` and loads only its own Qt, C++ runtime and plugin files |
| FFmpeg by hand | the user's sample cartoon (720 × 1280 H.264, AAC) | Read, and 3 s re-encoded with `h264_mf` + AAC in 1.5 s |

Changed tests: the sound and video-study tests use sample files in
`tests/data` (made once with a full FFmpeg) and probe frames as PPM, so they
run with the shipped FFmpeg, which has no MP3/Vorbis encoders or test
pictures. This caught a wrong muxer name (`f32le` is `pcm_f32le` in
`configure`), fixed before shipping.

## Run: 2026-12-13 — mouth shapes from the voice, version 0.8.15

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **315 / 315 passed** (9 skipped: need real models or `CF_TEST_*` files) |
| Release core, real voices | `cf_core_tests --gtest_filter=VoiceShapes.RealVoice` with `CF_TEST_VOICE_WAV` (Windows David and Zira saying "ah, ee, oo, oh", words and a sentence) and `CF_TEST_VOICE_MODELS=D:\CartoonForge\Voices` (Sinhala Roshan and Sanuki: අම්මා, ඊයේ, ඌරා, ඔව්, ආයුබෝවන්) | Passed; read by eye: "ah" open, "ee" spread, "oo"/"oh" round for all four voices (with glides at vowel ends), "s"/"f" teeth, pauses closed; Sinhala lines now get shapes (before: none) |
| Release UI | `cf_ui_tests` | **86 / 86 passed** |

New tests:

| Test | Covers |
|---|---|
| VoiceShapes.VowelsFromFormants | The vowel chart: ah, cup, ee, bit, oo, book, oh, aw, the a in "about" |
| VoiceShapes.ReadFromTheSound | Synthetic vowels (pulse train through three formants) for a man's voice and a higher voice (formants 1.2×, pitch 220 Hz): six vowels, hiss, a quiet hum and the pauses between |
| VoiceShapes.FramesTakeTheCommonShape | Per-frame majority, open frames without a shape keep the one before, trimmed clips, no shapes → none |
| VoiceShapes.LipSyncFollowsTheVoice | The Lip Sync path keys the voice's shape, not the spelling ("Mama" said as "ee" → e), and a Sinhala line gets shapes |
| VoiceShapes.RealVoice | Optional: prints the shapes of a WAV file or of each voice model |

## Run: 2026-12-13 — smooth picture characters, version 0.8.14

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **311 / 311 passed** (8 skipped: need real models or `CF_TEST_*` files) |
| Release core, real pictures | `cf_core_tests --gtest_filter=Rig.RealPicture` with `CF_TEST_RIG_PICTURE` / `CF_TEST_RIG_JOINTS` on three pictures from the user's sheet, made 4× sharper: front with arms down, side view, hands on hips | Passed; checked by eye in six poses (still, waving, two walking steps, knees bent, both arms up): parts come apart along their outlines, body filled in behind the arms, feet stay on the ground |
| Release UI | `cf_ui_tests` | **86 / 86 passed** |

New tests:

| Test | Covers |
|---|---|
| Rig.SavedLoadedAndChecked | Joints and facing saved and loaded; unfinished, outside and unknown values refused |
| Rig.CutsThePictureIntoParts | Each part gets its own colour and not the others'; joint areas in both parts; the body filled in behind a crossing arm; parts kept for the next frame |
| Rig.PartsTurnAtTheirJoints | Rest, arms out and up, elbow, head tilt, a walking step, lowered body (feet stay, knees outward, knee joined), hop, side view forward and backward |
| Rig.RiggedCharactersBendInsteadOfSwitching | Drawn as before at rest; a raised arm leaves the place it was clear; walking uses the bent standing picture; wider bounds |
| Rig.RealPicture | Optional: a real picture in six poses |
| CharacterStudio.PicturesGetJointsAndBend | The window: erasing background left inside, 13 joints named in order, unfinished joints, side view, face marks still work, trying each move, saved with the character and back for editing |

## Run: 2026-12-13 — sharper pictures, version 0.8.13

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **307 / 307 passed** (7 skipped: need real models, `CF_TEST_STYLE_VIDEO`, `CF_TEST_DRAW_DIR`, `CF_TEST_UPSCALE_PICTURE` or `CF_TEST_PICTURE_SHEET`) |
| Release core, real upscaler | `cf_core_tests --gtest_filter=Drawing.RealUpscale` with `CF_TEST_DRAW_DIR=D:\CartoonForge\Drawing` (sd-cli CPU, RealESRGAN_x4plus_anime_6B) and a 123 × 345 pose cut from the user's sheet | Passed: 492 × 1380 in 18–23 s on an i5-1135G7; clean lines and shading, no light rim on a dark background |
| Release UI | `cf_ui_tests` | **85 / 85 passed** |

New tests:

| Test | Covers |
|---|---|
| Drawing.FindsTheUpscaler | The `upscale` folder first, "esrgan" files elsewhere, tiny files left out, upscalers not listed as drawing models; the program's arguments |
| Drawing.SharperPicturesKeepTheirShape | Which pictures are worth it; the plain picture for the upscaler; see-through parts put back; the simple way (4×, no dark rim, at most 1600 tall) |
| Drawing.JobUpscalesAPicture | The stand-in program upscales 4×; a failing upscaler is reported |
| Drawing.RealUpscale | Optional: a real picture with the real upscaler |
| CharacterStudio.PicturesAreMadeSharper | The window: small used pictures made sharper in the background (OK off meanwhile), a big one left; face marks and see-through parts kept; saved as new assets; the simple way without an upscaler |

## Run: 2026-12-13 — picture characters, version 0.8.12

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **304 / 304 passed** (6 skipped: need real models, `CF_TEST_STYLE_VIDEO`, `CF_TEST_DRAW_DIR` or `CF_TEST_PICTURE_SHEET`) |
| Release core, real sheet | `cf_core_tests --gtest_filter=PictureCharacter.RealSheet` with `CF_TEST_PICTURE_SHEET` (an AI-made sheet of 10 characters, faces and poses, 1312 × 1199) | Passed: 52 pictures found — every figure, head and pose, no labels |
| Release UI | `cf_ui_tests` | **84 / 84 passed** |

New tests:

| Test | Covers |
|---|---|
| PictureCharacter.ChoosesThePictureFromThePose | Standing, both walking steps, one walking picture for both, running, sitting, waving, both arms up, missing pictures |
| PictureCharacter.SavedLoadedAndChecked | JSON round trip, asset list, same use twice, marks outside, size limits |
| PictureCharacter.SizesAndPlaces | Standing size, eyes keep pictures the same size, usual sitting height, size and offset, bounds |
| PictureCharacter.DrawsThePictureForThePose | The right picture for each pose; sitting on the ground; blink covers the eyes; talking opens the mouth; a face picture over the face, colour-matched |
| PictureCharacter.BackgroundsAndSheets | Background removed but white inside outlines kept; a sheet split into its three figures (label, line and speck left out); cropping |
| PictureCharacter.StoryMotionsShowTheirPictures | A story with a picture character: walking, sitting and standing pictures shown, a happy face, blinks |
| PictureCharacter.RealSheet | Optional: splits a real sheet |
| CharacterStudio.PictureCharacterFromPicturesAndASheet | The dialog: files and a sheet, cut out and cropped, uses (taken from another picture), face marks in order, unfinished marks, size; making the character adds assets; Edit Pictures keeps existing assets; undo |

## Run: 2026-12-13 — AI-drawn backgrounds, version 0.8.11

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **299 / 299 passed** (4 skipped: need real voice, speech and AI writer models, or `CF_TEST_STYLE_VIDEO`) |
| Release core, real drawing | `cf_core_tests --gtest_filter=Drawing.RealModel` with `CF_TEST_DRAW_DIR=D:\CartoonForge\Drawing` (sd-cli master-1236 CPU, SD-Turbo Q8, TAESD) | Passed: an empty cartoon office, 704 × 384, in 34 s on an i5-1135G7; no people or text |
| Release UI | `cf_ui_tests` | **83 / 83 passed** |

Speed of one 704 × 384 picture (2 steps) on the i5-1135G7 laptop: CPU build
74 s (48 s of it decoding), CPU build with TAESD 25–35 s, Vulkan build on
Intel Iris Xe 200 s (first load included).

New and changed tests:

| Test | Covers |
|---|---|
| Drawing.FindsModelsAndTheProgram | Image models in sub-folders, model.json values, turbo defaults, fast decoder found; language models, small files and decoders left out; the program in `engine` |
| Drawing.SizesArgumentsAndProgress | Picture size from the video shape (multiples of 64, 256–1024); program arguments (negative words only when followed, sampler, decoder); progress lines |
| Drawing.PlacesAndPrompts | Place words in English and Sinhala; colour names; prompt from place, light and style; same place = same seed; places from the scene template |
| Drawing.PicturesTakeTheStyleColours | A drawn picture becomes calmer with a muted style; no style = unchanged |
| Drawing.JobDrawsAPicture | The stand-in program: progress, the picture, its size, the arguments |
| Drawing.JobReportsFailuresAndStops | Program errors, crash, no picture, missing program, Stop |
| Drawing.ScenesUseTheDrawnPicture | A built scene has the picture behind its characters, covering the frame, no shapes, the template's light; a missing picture gives the simple background and a warning; saved with the story |
| Drawing.RealModel | Optional: draws one real picture |
| VideoStyle.ColoursMoveTowardTheStyle | Now also: far hues stay (orange with a blue video), near hues move part of the way |
| StoryStudio.DrawsBackgroundsWithAI | Draw Backgrounds button; no program found; drawing two scenes with the stand-in, prompts, Use Backgrounds is one undo step, built scene uses the picture, back to the simple background, undo |

## Run: 2026-12-12 — style from a video, version 0.8.10

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **291 / 291 passed** (4 skipped: need real voice, speech and AI models, or `CF_TEST_STYLE_VIDEO`) |
| Release core, real cartoon | `cf_core_tests --gtest_filter=VideoStyle.RealCartoon` with `CF_TEST_STYLE_VIDEO` (a 24 s vertical cartoon short) | Passed: 9 shots, "muted · indoor · normal pace · still camera"; clothes white, near-black, blue-grey; skin #e6b484; hair #202831; under 1 s |
| Release UI | `cf_ui_tests` | **82 / 82 passed** |

New tests:

| Test | Covers |
|---|---|
| VideoStyle.ShotsLightAndCamera | Cuts, shot lengths, a light per shot and for the video, still camera, shape, pace |
| VideoStyle.ColoursOfTheCharacters | Skin, hair and clothes found in the middle; backgrounds are not clothes; palette most used first |
| VideoStyle.PaceAndMoving | Fast cuts and slow shots, a panning camera, empty input |
| VideoStyle.SavedAndLoaded | JSON round trip, bad values, kept with the story; stories without a style unchanged |
| VideoStyle.NewCharactersWearTheStyle | Skin, hair, clothes from the style; same name = same look; no style = no change |
| VideoStyle.ColoursMoveTowardTheStyle | Muted, dark styles make colours calmer and darker; alpha kept |
| VideoStyle.ScenesAndPace | Pace on action moments only; the video's light when the story has none; still camera; background colours change |
| VideoStyle.ProjectSize | Shape kept, size limits, even numbers |
| VideoStyle.StudiesAVideoFile | A real two-shot video through FFmpeg: size, length, progress, shots and light; cancel, wrong files, missing FFmpeg |
| VideoStyle.RealCartoon | Optional: prints what is found in a real cartoon |
| StoryStudio.StyleFromAVideo | Style button and line, one undo step (and one for the shape), pace in the storyboard, built characters and scenes follow it, Remove Style, undo |
| StoryStudio.StyleDialogWatchesAVideo | Without FFmpeg; showing the style in use; watching a video in the background, results, shape choice |

## Run: 2026-12-12 — more story words and Sinhala stories, version 0.8.9

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **282 / 282 passed** (3 skipped: need real voice, speech and AI models) |
| Release UI | `cf_ui_tests` | **80 / 80 passed** |

New and changed tests:

| Test | Covers |
|---|---|
| StoryParser.MoreActionWords | 20 sentences with the new words: clap, nod, "shakes her head", "lies down", "looks around", tiptoe, hug, climb, shrug, kick, bow, cheer, think, shiver, eat, throw, point, jog; new face words (yawns, worried) |
| StoryParser.EveryMotionHasAnAnimation | Every motion the parser makes, English and Sinhala, has an animation preset |
| StoryParser.SinhalaStory | Sinhala cast, scene headings, settings, dialogue, narrator, "to Leo" is not the subject, "she" = last character, "Mia and Leo dance" together, feelings |
| StoryParser.SinhalaNamesFoundWithoutCastLine | Names from dialogue and sentences with a known verb; a name with a case ending is the same character |
| StoryParser.SinhalaLightAndSettings | Sinhala place and time words choose the background and light; sunset, lights off and night fall change the light |
| StoryParser.UnknownVerbsAreNotedNotGuessed | Now uses "polishes" ("climbs" is known) |
| AnimationPresets.EveryPresetProducesValidKeys | 31 presets |

## Run: 2026-12-12 — light changes during a scene, version 0.8.8

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (voice and recognition models) | **279 / 279 passed** |
| Release UI | `cf_ui_tests` | **80 / 80 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.8, close via window | Responding, exit code 0, private memory 71.0 MB |

New tests (6):

| Test | Covers |
|---|---|
| LightChange.LightValuesAreAnimatable | Eight light values on the light target only; white when there is no light colour; darkness 0 = no shadows; clamping; objects cannot take light values |
| LightChange.SunsetNightAndLightsOff | Sunset fades day → evening and keeps the sun's side; night after sunset; pictures get darker; lights off / on switch in one frame; back to plain is neutral; bad input |
| LightChange.SavedWithTheScene | Light keys round trip; scene stays format 4; unknown future values are skipped |
| LightChange.EditingTheLightAtAFrame | Edits without keys change the scene light (presets still match, "no colour" stays); with keys they key the frame; auto-key; deleting the last key keeps its value |
| LightChange.StorySentencesChangeTheLight | 16 sentences recognised (or not: "turns around", "sets the table"); light moments in the storyboard; "Night falls" does not pick the night background; saved and validated; built scene goes day → night, the sun sinks and fades, the room goes dark; picture `light-change-sunset-night` |
| AnimationStudio.LightChangesDuringTheScene | Seven light changes in the Motions list, no selection needed; Light row; canvas shows evening after the sunset; deleting all light keys keeps the light; undo |

## Run: 2026-12-12 — Phase 9 full test pass, version 0.8.7

Machine: Intel i5-1135G7, plugged in, Balanced power plan. Today it ran
about half as fast as on earlier days: the 0.8.3 build, rebuilt and run
side by side with this one, drew the busy test scene in 150–179 ms (78–83 ms
when 0.8.3 was released) and this build in 136–168 ms, so the code has not
become slower.

| Run | Command | Result |
|---|---|---|
| Release core, random order ×3 | `cf_core_tests --gtest_shuffle --gtest_repeat=3` (voice and recognition models) | Rounds 1–2: **274 / 274**. Round 3: 273 / 274 — SceneRenderer.BusySceneFrameTime averaged 450 ms (limit 250) on the hot machine; fixed below, then **274 / 274** |
| Release UI, random order ×3 | `cf_ui_tests --gtest_shuffle --gtest_repeat=3` | **79 / 79** in every round |
| Debug core | `msvc-debug` `cf_core_tests` | First 269 / 274: 4 speed limits (debug is unoptimized) and StoryWriter.JobReportsFailuresAndStops; fixed below, then all pass |
| Debug UI | `msvc-debug` `cf_ui_tests` | **79 / 79** |
| AddressSanitizer core | `msvc-asan` `cf_core_tests` | **274 / 274**, no memory errors reported |
| AddressSanitizer UI | `msvc-asan` `cf_ui_tests` | **79 / 79**, no memory errors reported |
| Real AI writer | `StoryWriter.RealModelWritesAScript` (Qwen 3.5 4B Q4_K_M) | First run timed out at 300 s. With a 600 s limit: **passed** in 403 s at 0.5 tokens/s — a good five-scene script with Sam and Grandma (see KI-050; for speed tuning) |
| App launch | `CartoonForgeStudio.exe` 0.8.7, close via window | Responding, exit code 0, private memory 70.7 MB |

Found and fixed:

- **The Debug build did not link:** `cf_llm.exe` linked the release-only
  llama.cpp libraries into a debug program. It is now left out of Debug
  builds (and of AddressSanitizer builds).
- **Speed limits in Debug builds:** the time is still measured and printed,
  but the limit is checked only in optimized builds (`CF_EXPECT_FASTER_THAN`).
- **The fake AI helper's "crash"** used `abort()`, which in a debug build
  shows a message box for about 40 s and then exits with code 3 instead of
  crashing. It now ends with `__fastfail`, as `abort()` does in release
  builds. The test takes 2 s instead of 43 s.
- **SceneRenderer.BusySceneFrameTime** judged the average of 10 frames,
  which jumped with machine load (120–450 ms for the same code). It now
  judges the fastest frame and prints both.
- **The real AI-writer test** waits up to 600 s and, if the model is still
  writing, says how far it got.
- New `msvc-asan` preset (`CF_ASAN` option) for memory-error test runs.
- Builds twice stopped on a file briefly locked by an antivirus scan
  (`LNK1168`, `CreateProcess: Access is denied`); running the build again
  carried on. Noted in BUILD_INSTRUCTIONS.

## Run: 2026-12-12 — build tour makes the characters, version 0.8.7

| Run | Command | Result |
|---|---|---|
| Release UI | `cf_ui_tests` | **79 / 79 passed** |
| Release core | not run again: no core change since 0.8.6 (274 / 274) | — |
| App launch | `CartoonForgeStudio.exe` 0.8.7, close via window | Responding, exit code 0, private memory 71.1 MB |

Changed: StoryStudio.BuildTourShowsTheSteps also checks the Character
Studio step — the first new character is selected, the ones not made yet
are left out of the list, the body is shown done but not the clothes, the
saved character is unchanged; after Esc every character is listed with its
saved look. Screenshot: `tour-making-character`.

## Run: 2026-12-12 — Phase 8 (guided build tour), version 0.8.6

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`) | **274 / 274 passed** (the optional real AI-writer model test skipped: no AI writer change) |
| Release UI | `cf_ui_tests` | **79 / 79 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.6, close via window | Responding, exit code 0, private memory 71.7 MB |

New test: StoryStudio.BuildTourShowsTheSteps — the box is on by default;
Build starts the tour with a caption; while a character is being added the
Scene Studio shows fewer objects; mouse clicks on the overlay change
nothing; while playing, the Animation Studio shows every object; Esc stops
the tour and leaves the first scene at frame 0, not playing; at 64× it ends
by itself; with the box off no tour starts and the setting is saved.
Screenshots: `tour-adding-character`, `tour-playing` (`CF_SCREENSHOT_DIR`).

Changed: StoryStudio.ExampleToStoryboardToScenes turns the tour off first.

## Run: 2026-12-12 — Phase 8 (3D module), version 0.8.5

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`) | **273 / 273 passed** (the optional real AI-writer model test not run: no AI writer change) |
| Release UI | `cf_ui_tests` | **78 / 78 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.5, close via window | Responding, exit code 0, private memory 71.4 MB |

Measured: the sample robot walking in a 1920×1080 frame takes 91 ms (drawn
fresh each frame, as in an export). SceneRenderer.BusySceneFrameTime now
reports 120–140 ms on this machine; the 0.8.4 code measured the same today
(124–140 ms), so the machine is slower than on earlier runs, not the code.

New tests (17):

| Test | Covers |
|---|---|
| Model3d.SampleModelsLoad | Both samples load without warnings; robot motions and their lengths; framing around the rest pose; picture sheet (`CF_SCREENSHOT_DIR`) |
| Model3d.DrawsACartoonPicture | Transparent picture, model centred and standing on the bottom edge, eyes and outline visible; no outline when turned off |
| Model3d.TurnsAndTilts | Side view narrower, back view hides the eyes, same height and ground line whatever the turn; seen from above still fits |
| Model3d.PlaysItsMotions | Waving raises the arm into the margin; motions loop; walking changes the legs |
| Model3d.Styles | Cartoon uses a few flat shades, Soft many, Flat almost none; style ids round trip |
| Model3d.GltfWithSeparateFilesIsPackedIntoOneGlb | .gltf with a .bin in a sub-folder (escaped name) and a PNG texture; packed into one .glb that needs no folder; texture drawn; a missing file is named; a .glb is kept as it is |
| Model3d.RefusesFilesOutsideItsFolder | `../`, absolute paths and web addresses are not read |
| Model3d.ClearMessagesForFilesItCannotUse | Not glTF, glTF 1.0, Draco, no surfaces, a value list past its data, a triangle using a missing point |
| Model3d.DamagedFilesNeverCrash | 60 cut-off files refused; 80 files with random bytes changed load or fail without crashing, and draw if they load |
| Model3d.SkinnedMeshesBend | Two-bone skin bends 90°; step keys jump |
| Model3dScene.SavedWithTheScene | Model object defaults, JSON round trip, clamping, format 5 only with a model |
| Model3dScene.TurnTiltAndMotionAreAnimated | Model values only on models; turn keys; motion starts at its key, a repeated key does not restart it; plays without keys; motion time not saved |
| Model3dScene.ImportedAndDrawnInAScene | Import into `models/`, shared cache, drawn in a scene (front and back), canvas cache gives the same picture, shadow, missing placeholder, used-by list, export input, thumbnail |
| Model3dScene.ImportChecksAndPacksModels | Duplicate detected; .gltf + .bin stored as one .glb; junk refused and nothing added |
| Model3dScene.FrameTime | Timing above |
| SceneStudio.ThreeDModels | 3D tab with samples; adding copies the sample into the project once; Turn, Tilt, Motion, Look and outline (undoable); saved and opened again |
| AnimationStudio.ThreeDModelsTurnAndMove | 3D turn keyed over a second; 3D motion stepped from the playhead; Set Key records turn, tilt and motion |

Changed: SceneAnimation.AnimationIsSavedInsideTheScene and SceneAudioModel.SavedInsideTheSceneAndOldFilesOpen expect format 4 (scenes without 3D models stay readable by older builds).

## Run: 2026-12-12 — Phase 8 (turning round), version 0.8.4

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`) | **259 / 259 passed** (the optional real AI-writer model test not run: no AI writer change). In the first full run SceneRenderer.BusySceneFrameTime missed its time limit while the machine was busy; alone it passed 3 times (78–83 ms), and the whole suite passed on the rerun |
| Release UI | `cf_ui_tests` | **76 / 76 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.4, close via window | Responding, exit code 0, private memory 70.3 MB |

New tests (2):

| Test | Covers |
|---|---|
| Staging.TurningAround | "turns around" flips; "turns to Mia" faces her; Mia already facing Leo gets no turn; running to Leo stops in front of him |
| AnimationStudio.CharactersCanTurnAround | Facing left keys a stepped turn at the playhead and follows the frames; Turn around motion; a walk after a turn goes left; undo removes it |

Changed: Staging.WalkingToSomethingEndsThere — a bench behind Leo is now reached: he turns, takes a short walk to it, and turns back to the others. Animation preset count 15 (Turn around).

## Run: 2026-12-12 — Phase 8 (smarter scene building), version 0.8.3

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`) | **258 / 258 passed** (the optional real AI-writer model test not run: no AI writer change) |
| Release UI | `cf_ui_tests` | **75 / 75 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.3, close via window | Responding, exit code 0, private memory 70.7 MB |

New tests (6):

| Test | Covers |
|---|---|
| Staging.TimeOfDayFromTheWords | Time words → light (first wins), park at sunset, `Setting:` line, a room at night, no extra light for the night background; saved with the storyboard; unknown light refused |
| Staging.StoryLightChangesTheBackground | Evening keeps the background's shadow side and lowers the sun; night hides the sun; no time word keeps daylight |
| Staging.ConversationsStandCloserThanWalks | Talking scene: characters closer, centred, facing each other; a walking scene keeps the wide spacing |
| Staging.WalkingToSomethingEndsThere | "walks to the bench" ends on the bench; a plain walk keeps its length; a bench behind the walker is ignored |
| Staging.TheCameraMovesWithTheStory | Frame 0 is the wide (rest) shot; push-in to 1.12× toward each speaker; wide again for a run; **both characters stay in the picture every frame**; Keep the camera still; a quiet one-character scene gets no camera moves |
| Staging.ExampleStoryPictures | "Night at home" is a room lit for the night; screenshot sheet of the example story |

Changed: StoryStudio.EditingTheStoryboard also sets the scene's Light and Keep the camera still (undoable).

## Run: 2026-12-12 — Phase 8 (lighting and shadows), version 0.8.2

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`) | **253 / 253 passed** (the optional real AI-writer model test was run separately: passed in 236 s (about 1 token/s on a busy machine)) |
| Release UI | `cf_ui_tests` | **75 / 75 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.2, close via window | Responding, exit code 0, private memory 70.2 MB |

Measured: a lit night frame with three characters at 1920×1080 takes
35 ms; the busy 133-object scene (now with shadows) 78 ms at 1280×720
(42 ms without lighting).

New tests (6):

| Test | Covers |
|---|---|
| Lighting.PresetsAndJson | Six presets, None is neutral, each matches itself (also with another shadow direction), JSON round trip, a hand-changed value is "custom", bad values clamped or dropped |
| Lighting.SceneAndObjectsSaveTheirLight | Night template lighting and lamp glow; scene round trip; defaults not written; characters cast shadows unless `shadow: false`; glow clamped |
| Lighting.ShadowsFallOnTheGroundAtTheLightsAngle | Shadow transform keeps the feet, lays the head back flattened, falls right/left with the angle; drawn shadow darkens the ground beside the feet; nothing drawn when the object casts none; shapes can cast shadows |
| Lighting.TintBrightnessAndGlows | Night darkens and keeps blue; brightness above 100 % lightens; a glowing lamp lights its surroundings; **neutral light draws exactly as before** |
| Lighting.TemplatesAreLitAndFast | Every built-in background is lit with shadows; screenshot sheet; lit full-HD frame under 400 ms |
| SceneStudio.LightingAndShadowControls | Light preset keeps the shadow direction, "Custom" after a hand change, every lighting control, shadow controls disabled without shadows, Casts a shadow / Glow on objects, undo, night template shows "Night" |

## Run: 2026-12-12 — Phase 8 (parallax), version 0.8.1

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`, `CF_TEST_STORY_MODEL`) | **247 / 248 passed** — `StoryWriter.RealModelWritesAScript` (optional, real Qwen 4B model) timed out at 300 s, also when run alone |
| Release UI | `cf_ui_tests` | **74 / 74 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.1, close via window | Responding, exit code 0, private memory 69.4 MB |

The real-model failure is the machine, not the code: `cf_llm.exe` on its
own took 4 min 30 s to load the model and write 4 tokens (50 s for a whole
script on 2026-12-11). Nothing in the AI writer changed in this version.

New tests (6):

| Test | Covers |
|---|---|
| Parallax.DepthIsSavedAndChecked | `depth` written only when not 1, round trip, clamped to 0–3 on load |
| Parallax.FarLayersMoveAndZoomLess | Depth 1 unchanged, 0 fixed on screen (move and zoom), 0.5 half the move and √ of the zoom, 2 twice the move; transform = moved objects; withoutParallax gives back real values; nothing moves at the rest camera |
| Parallax.RestCameraIsTheFirstFrame | Still scenes and frame 0 drawn as placed; after a pan the sky stays on screen and the bench does not move |
| Parallax.CameraMoves | Five moves; pan by a quarter picture; held before the start; untouched values get no track; moves chain; bad input refused |
| Parallax.TemplatesStayCoveredWhenTheCameraMoves | Every built-in background has far layers and shows no gaps after half a picture of panning and a 1.4× zoom-out |
| AnimationStudio.CameraMovesAndParallax | Camera move with nothing selected; the canvas draws a depth-0.5 box half-way along; **dragging it stores its real position**; an edit without moving makes no stray position change |

Changed: SceneStudio.PropertiesEditObjectAndCamera also sets **Depth**.

## Run: 2026-12-12 — Phase 8 (facial animation), version 0.8.0

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`, `CF_TEST_STORY_MODEL`) | **243 / 243 passed** |
| Release UI | `cf_ui_tests` | **73 / 73 passed** |
| App launch | `CartoonForgeStudio.exe` 0.8.0, close via window | Responding, exit code 0, private memory 70 MB |

New tests (9):

| Test | Covers |
|---|---|
| FaceModel.MouthShapesAndPoseJson | Six shape ids and labels; pose JSON round trip; bad values fixed on load; default pose writes no face keys |
| FaceModel.NewPropertiesAreAnimated | Property ids; blink interpolates, look is clamped, mouth shape steps, unknown shapes fall back to automatic; only characters get face properties |
| FaceRenderer.MouthShapesBlinksAndLooksChangeTheDrawing | Every shape looks different; **every eye style** half-blinks, closes, looks left/right and up |
| FaceLipSync.MouthShapesFromWords | Spelling rules (m/b/p, f/v, oo, ee, silent e, "we"), non-Latin and empty text give none; open frames share the shapes in order |
| FaceLipSync.ShapeKeysAreWrittenAndCleared | Shape keys over the line, automatic before and after; lip sync without words removes them (and the empty track); a second line keeps the first |
| FacePresets.BlinkAndLookPresets | Blink: eyes closed only a few frames, open at the ends; Look around: left, then right, then front |
| FacePresets.AddBlinksAndKeyLook | Same seed → same blinks, other seed → different; 3–8 blinks in 20 s; adding again replaces; look moves in two frames and holds |
| FaceStory.BuiltScenesBlinkAndListenersLookAtTheSpeaker | Built characters blink differently; while Mia speaks, she and Leo look at each other; build is repeatable |
| AnimationStudio.FaceControlsKeyMouthShapeBlinkAndLook | Mouth shape combo (7 items), Blink and Look spins key at the playhead and follow the frame; Set Key keys them only once animated; Blink and Look around motions; undo |

Changed: AnimationPresets.EveryPresetProducesValidKeys now expects 14 motions.

## Run: 2026-12-11 — Phase 7 (AI story writer), version 0.7.3

Adds llama.cpp 1.1.0-dev (static, CPU, AVX2) in `cf_llm.exe` and the model
Qwen3.5-4B Q4_K_M (GGUF, 3.0 GB, Apache-2.0) for the optional test
(`CF_TEST_STORY_MODEL`). Machine: Intel i5-1135G7 (4 cores, 8 threads).

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`, `CF_TEST_STORY_MODEL`) | **235 / 235 passed** |
| Release UI | `cf_ui_tests` | **72 / 72 passed** |
| App launch | `CartoonForgeStudio.exe` 0.7.3, close via window | Responding, exit code 0, private memory 52.8 MB |

New tests (10):

| Test | Covers |
|---|---|
| StoryWriter.CleansWhatTheModelWrote | Thinking blocks (closed, open, lone end tag), code fences, `**`, bullets, numbered lines, "Here is…" opening, "Narration:" → "Narrator:", blank lines |
| StoryWriter.RequestsAndInputChecks | Empty / too long input refused; the prompt lists every background, the animatable verbs and the line forms; script vs idea mode (temperature, seed, project characters only for ideas) |
| StoryWriter.ModelsAreFound | GGUF files and sub-folders; `model.json` name and licence; Apache LICENSE detected; `mmproj`, small and non-GGUF files skipped |
| StoryWriter.JobStreamsTheScriptFromTheHelper | Fake helper: text arrives in pieces (a UTF-8 character split across two), stages loading → reading → writing, speed read; the script parses into 2 scenes, 2 cast, right backgrounds; thinking and markdown cleaned |
| StoryWriter.JobReportsFailuresAndStops | Helper error message, helper crash, missing helper, **Stop keeps the partial text** within 5 s, destroying a running job stops the helper |
| StoryWriter.RealModelWritesAScript | **Real Qwen3.5-4B writes a 5-scene script of the kite story; the parser finds Sam and Grandma and their actions** (optional) |
| StoryWriterUi.WritesAScriptAndMakesTheStoryboard | Dialog: script mode, model list, Write (one at a time), status, Write Again; **Use This Script replaces the text and makes the storyboard; two undos bring the user's text back** |
| StoryWriterUi.IdeasFailuresAndStop | Idea mode without an idea, model error shown, Stop keeps the text, closing while writing |
| StoryWriterUi.NothingToWriteWith | No models / no helper: Write disabled with the reason |
| StoryWriterUi.SettingsPanel | Settings → AI story writer: table, licence, Look Again finds a new model, **the model in use does not change when a new one sorts first**, choosing a model is saved; shown in Settings |

### Measured (Release)

| Operation | Result |
|---|---|
| `cf_llm --info` (vocabulary only) | 0.8 s |
| Qwen3.5-4B, kite story → script (~225 tokens), model already in memory | 50–54 s (4.3–4.4 tokens/s; prompt reading ~18 s) |
| Same, model read from disk first | 125–205 s (1.2–1.7 tokens/s overall) |
| 4 vs 8 threads | No difference (memory bound) |

### Problems found and fixed during this run

1. The llama CMake package needs the C language enabled (`enable_language(C)`).
2. Adding a model that sorts first silently switched the writer to it when
   no model had been chosen; the model in use is now kept.
3. The real-model test waited only 60 s; a cold start needs up to ~3.5
   minutes, so it now waits 5 minutes (and no longer reads an empty result
   on timeout).

## Run: 2026-12-11 — Phase 7 (subtitles and speech recognition), version 0.7.2

Adds whisper.cpp 1.9.5 (CPU) and the model whisper-small (ggml, 190 MB)
for the optional recognition test (`CF_TEST_RECOGNITION_MODELS`).

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`, `CF_TEST_RECOGNITION_MODELS`) | **229 / 229 passed** |
| Release UI | `cf_ui_tests` | **68 / 68 passed** |
| App launch | `CartoonForgeStudio.exe` 0.7.2, close via window | Responding, exit code 0, private memory 52.3 MB |

New or changed tests (12 new):

| Test | Covers |
|---|---|
| Subtitles.WrapAtSpacesAndCutLongWords | Line breaking at 42 characters, long words cut |
| Subtitles.CuesFollowTheFilmAndSkipSilentClips | Cues in film time; placeholders, muted clips and tracks and clips without words skipped; cut at the scene end |
| Subtitles.LongLinesAreSplitIntoTwoLinePieces | Pieces of at most two lines, back to back, covering the clip, same words |
| Subtitles.SrtAndVttText | SRT (CRLF, comma milliseconds, hours) and WebVTT (escaped); no empty lines inside a cue |
| Subtitles.TextAtATime | Overlapping cues stacked, at most two |
| Subtitles.DrawnAtTheBottom | Words drawn in the lower half only, white text |
| Subtitles.ExportWritesSrtAndBurnsIn | WAV export writes `film.srt`; no file without words; PNG frames show the words only while spoken, `.srt` inside the folder |
| Recognizer.MonoAt16kHz | 48 kHz stereo → 16 kHz mono, clip part only |
| Recognizer.ModelsAreFoundAndChecked | `.bin` files and model folders with `model.json`; non-models, GGUF, garbage headers, small files, unknown weight types, bad mel counts and heads are not offered (whisper.dll would stop the program) |
| Recognizer.WhisperHearsAWindowsVoice | **Real whisper-small hears a Windows voice word for word**: "Where is my kite? It flew over the big green tree." (optional) |
| Voices.TranscribeWritesTheWordsOfAClip | Audio Studio: Transcribe uses the clip's part and the chosen language, one undo step; typing words; failure and silence change nothing; Transcribe All fills only empty clips in one step; disabled without models |
| Voices.RecognitionSettings | Settings → Speech recognition: model table, model and language choices saved, status, no models |
| ProductionStudio.ExportsTheFilmAsWav (changed) | Subtitle file written next to the WAV; burning in is off for WAV |

### Measured (Release)

| Operation | Result |
|---|---|
| whisper-small, one short line (about 3 s of speech) incl. loading the model | 11.2 s (first clip) |

### Problems found and fixed during this run

1. whisper.dll stopped the test program on a file with a whisper magic
   number but a wrong header (`GGML_ASSERT`); model headers are now checked
   before a model is listed (KI-048).
2. Drawing subtitle text crashed in a program without a GUI application
   (the core tests); `drawSubtitle` now does nothing there, and the core
   tests run as an off-screen GUI application.
3. The Words box was too narrow to read; it now has its own line.

## Run: 2026-12-11 — Phase 7 (lip sync and timing), version 0.7.1

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`) | **219 / 219 passed** |
| Release UI | `cf_ui_tests` | **66 / 66 passed** |

New or changed tests (5 new):

| Test | Covers |
|---|---|
| LipSync.LoudnessAndMouthShapes | Loudness per 10 ms; shapes for loud / pause / quieter parts; trimmed clips; quiet sound stays closed; one-frame flickers smoothed |
| LipSync.MouthKeysReplaceTheTalkMotionAndTimeCanBeInserted | Speaker → character (ignoring case); mouth keys replace the talk motion, close after, keep later lines; hold key for a new track; `insertTime` moves keys and clips, skips the line itself, refuses past the limit |
| LipSync.MadeVoicesMoveMouthsAndSlowLinesMoveTheStory | Example story with slow voices: lines keep their order without overlapping, scenes grow, every speaker's mouth opens during their lines and closes after; one undo restores everything |
| LipSync.MouthOpensInSteps | The four openings draw differently (closed, small, half, wide) |
| Voices.LipSyncButtonMovesTheChosenMouth | Audio Studio: choose the character, Lip Sync follows a sound with a pause, one undo step, the speaker is remembered |
| VoiceLines.LongerLinesPushLaterLinesAndTheSceneGrows (changed) | A hand-added line only pushes later lines; a story line moves all later keys and clips |
| Voices.AudioStudioSpeaksNewAndSelectedLines (changed) | A line added by hand leaves the animation unchanged |

## Run: 2026-12-11 — Phase 7 (text-to-speech), version 0.7.0

**Environment:** as below (Phase 6), plus ONNX Runtime 1.31.1 (CPU) for the
voice-model test and the Windows voices Microsoft David, Mark, Zira (OneCore)
and David/Zira Desktop. Voice models used by the optional test
(`CF_TEST_VOICE_MODELS`): Sinhala VITS "Roshan" and "Sanuki".

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` (with `CF_TEST_VOICE_MODELS`) | **215 / 215 passed** |
| Release UI (desktop, real fonts) | `cf_ui_tests` | **65 / 65 passed** |
| Debug | — | Not run this phase |
| App launch | `CartoonForgeStudio.exe` 0.7.0, close via window | Responding, exit code 0, private memory 50.6 MB |

### New automated tests in Phase 7 (17)

| Suite | Tests | Covers |
|---|---|---|
| SpeechText | 2 | Cleaning (brackets, markup), sentence splitting with a length limit, SAPI rate mapping, size text; resampling to 48 kHz stereo, silence trimming |
| SpeechRegistry | 2 | Voices listed, text cleaned before speaking, speed clamped, unknown voice / empty / too long / failing / cancelled lines refused; **automatic voices**: narrator = default, characters = other voices of the same language in turn, chosen voices kept, missing ones replaced |
| VitsVoices | 3 | **Tokenizer** (drop, romanize tables longest-first, letters, blanks, case); model folders listed with name, language, licence, size and memory, broken folders skipped; **real models (optional): tokens equal the models' own test files and both Sinhala voices speak** |
| WindowsVoices | 1 | **Every installed Windows voice speaks** a line (Desktop and OneCore); faster speed gives shorter speech |
| VoiceLines | 5 | Clip `speaker`/`line`/`voice` and story voice choices saved; placeholders of a built story listed with speakers and voices; **SpeechJob + applySpokenLines replace every placeholder in one undo step**, WAVs imported and removed, undo/redo exact; **longer lines push later lines and the scene grows**; failed and cancelled lines reported |
| Voices (UI) | 4 | Story Studio: voice combos ("Automatic (Bob)"), **Make Voices** fills all placeholders in one step, choosing a voice and making them again, voices survive a new storyboard, undo back to placeholders; Audio Studio: **Speak** a new line at the playhead, replace a selected placeholder with edited text, failing line changes nothing, **Voice All Lines**; Speak dialog; voice manager table, default voice, Listen, speed; Settings shows the manager |

### Measured (Release)

| Operation | Result |
|---|---|
| Windows voice, one short line | 27–300 ms (first call slowest) |
| Sinhala VITS voice, first line incl. loading the 114 MB model | 3.1–3.9 s (Roshan), 4.1–4.3 s (Sanuki) for 2.3–3.0 s of speech (two runs) |

### Problems found and fixed during this run

1. A raw string in a test ended early at `(test)"`; used a custom delimiter.
2. A test looked at a deleted (not yet destroyed) cast combo; it now
   flushes deferred deletes first.

## Run: 2026-12-11 — Phase 6, version 0.6.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3, FFmpeg 8.1 (LGPL dev build). Project and
test data on D: (HDD). UI tests use the silent "null" sound device.

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **202 / 202 passed** |
| Release UI (desktop, real fonts) | `cf_ui_tests` | **61 / 61 passed** |
| Debug | — | Not run this phase |
| App launch | `CartoonForgeStudio.exe` 0.6.0, close via window | Responding, exit code 0, private memory 66.5 MB |

### New automated tests in Phase 6 (23)

| Suite | Tests | Covers |
|---|---|---|
| StoryParser | 7 | **Example story → 3 scenes** with the expected moments, backgrounds and cast; screenplay format (INT./EXT., cues, parentheticals); prose quotes, "said Tom", he/she/they; **unknown verbs become notes, not guesses**; narration, name filtering ("Dogs run. The dogs bark."), settings; library casting incl. "Captain Rex"; 250-scene story is fast and capped |
| StoryModel | 2 | JSON round trip, unknown fields kept, every limit; **placeholder clips are valid and silent** even with a careless lookup |
| StoryBuilder | 4 | **Built scenes**: characters placed and facing each other, length = moments, motion in time, placeholders on Dialogue/Narrator tracks, expression held until it changes; **walkers stay in the frame**; story characters look the same for the same name; crowds and bad input |
| StoryProject | 4 | Story undo/redo (typing merges), limits, **save, reopen and crash recovery**; an unreadable story is kept unchanged in project.json; **build = one undo step**, rebuild replaces the same scenes, a deleted scene is made again; sound cache ignores placeholders |
| StoryStudio (UI) | 6 | Placeholder page replaced, page without a project; **typing stored and undoable**, cursor kept after undo/redo, stored when leaving the page; **Example → Make Storyboard → Build Scenes → Open in Animation Studio**, undo; editing scenes and moments through the widgets (spin-box steps merge); casting an existing character and building again; **recording replaces a dialogue placeholder** |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` now checks that
no workspace is an information page; `SceneAudioModel.SavedInsideTheSceneAndOldFilesOpen`
checks scene format 4, that format 3 files open and that newer files are refused.

### Measured performance (Release, D: HDD)

| Operation | Result |
|---|---|
| Parse a 250-scene story (20 000 characters) | 14–23 ms |
| Build the 3-scene example (planning) | under 15 ms for the whole test |
| MP4 640×360, 48 frames with sound | 534 ms |

### Problems found and fixed during this run

1. A name used only with unknown verbs ("Mia climbs the tree") was not
   recognised, so the sentence became narration → a capitalised subject
   followed by a verb-like word now counts as a name.
2. "Rex" (found as a subject) and "Captain Rex" (from the library) became
   two characters → a short name inside a longer one is merged.
3. After undo/redo in the story text the cursor jumped to the start →
   it is placed at the end of what changed.
4. Walks and runs carried characters out of the camera frame → the builder
   shortens the travel of that moment.
5. The storyboard list showed only 9 rows next to an empty details box →
   details, cast and warnings now sit side by side under it.

### Not tested yet

- Recording over a placeholder with a real microphone (the null device is
  used).
- Stories written in other languages (KI-037).
- Debug build of this phase.

---

## Previous run: 2026-12-11 — Phase 5, version 0.5.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3, FFmpeg 8.1 (LGPL dev build). Project and
test data on D: (HDD). UI tests use the silent "null" sound device.

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **185 / 185 passed** (an earlier full run hit KI-027 once) |
| Release UI (desktop, real fonts) | `cf_ui_tests` | **55 / 55 passed** |
| Debug | — | Not run this phase |
| App launch | `CartoonForgeStudio.exe` 0.5.0, close via window | Responding, exit code 0, private memory 64.3 MB |

### New automated tests in Phase 5 (36)

| Suite | Tests | Covers |
|---|---|---|
| SceneAudioModel | 3 | JSON round trip and limits; saved inside the scene, **format 1–2 files still open**; editing a copy leaves the original alone |
| AudioFiles | 4 | WAV write/read round trip; resampling and bad files; MP3/OGG/FLAC through FFmpeg; waveform peaks |
| AudioMixer | 2 | Trim, fades, volumes, mute, start offsets; limiter |
| Export | 6 | Film timing and frame choice, letterboxing; settings validation and bitrate; **WAV of a film**; **PNG sequence and Cancel** (nothing left behind); **MP4 with sound and GIF** checked with FFmpeg; clear error without FFmpeg |
| AudioCacheTest | 2 | Background decoding, peaks, errors; memory limit |
| AudioDevices | 2 | Null device plays in real time and the clock stops with it; recording writes a WAV |
| FilmOrderTest | 2 | Order and exclusions resolved against the scene list; undo, save and reopen |
| ProductionStudio (UI) | 6 | Placeholder replaced; **film order undoable**; WAV export; PNG sequence and the Cancel button; **MP4 while editing**; bad settings refused |
| AudioStudio (UI) | 9 | Page without a project; **import and add sounds, undo, save and reopen**; sound still loading added when ready, broken file refused; move, trim, fades, volume, **one undo step per edit**; **mouse drag and trim**, Delete; track properties; playback stops at the end; **recording onto a Voice track**; Animation Studio plays the scene's sound |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` now lists only
the Story Studio; `AnimationStudio.PlaybackAdvancesInRealTime` waits longer
when a busy machine stalls the event loop but still checks the frame never
runs ahead of the clock.

### Measured performance (Release, D: HDD)

| Operation | Result |
|---|---|
| MP4 640×360, 48 frames with sound (render + encode) | 520–710 ms |
| 10 s 1080p24 from raw frames (FFmpeg only) | `h264_mf` 3.1 s, `h264_qsv` 18.7 s → `h264_mf` default (TD-008) |
| Busy scene (133 objects), 1280×720 frame, direct drawing (as export does) | 45.3 ms |

### Problems found and fixed during this run

1. **Edits to clips skipped undo and changed the scene directly**: the
   editable clip lookup wrote through Qt's shared list data into the
   library's copy → it now detaches first (regression test added).
2. Starting playback with sound froze the picture for a moment and then
   jumped, because the sound card asks for sound in bursts → the clock now
   runs smoothly from the card's first request, and stops when sound stops.
3. Editing a project's properties dropped the film order (the dialog
   rebuilt the metadata from its own fields) → it keeps fields it does not
   show.
4. A failed export opened a message box → the result is shown inline.

### Not tested yet

- Real microphones and speakers in automated tests (the null device is
  used; recording and playback were not checked by ear this run).
- Long 1080p film exports with many characters (KI-034).
- Debug build of this phase.

---

## Previous run: 2026-12-11 — Phase 4, version 0.4.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3. Project and test data on D: (HDD).

| Run | Command | Result |
|---|---|---|
| Release core | `cf_core_tests` | **163 / 164 passed**; the failure is the HDD timing test KI-027 (passes alone, 3 / 3 runs) |
| Release UI (desktop, real fonts) | `cf_ui_tests` | **40 / 40 passed** |
| Debug | — | Not run this phase |
| App launch | `CartoonForgeStudio.exe` 0.4.0, close via window | Responding, title "CartoonForge Studio", exit code 0, private memory 61.9 MB |

### New automated tests in Phase 4 (37)

| Suite | Tests | Covers |
|---|---|---|
| Animation | 5 | Values between keys; curves start and end exactly at the keys; Bézier matches known shapes; text (expression) tracks always step; JSON round trip and validation limits |
| SceneAnimation | 7 | `sceneAtFrame` applies tracks; edits without Auto-key change the base; **Auto-key creates tracks and keeps earlier frames**; camera edits keyed; delete/duplicate carry tracks; animation saved inside the scene; **format 1 scene files still open** |
| AnimationPresets | 5 | Every preset produces valid keys; walk moves forward and cycles; sit keeps the feet on the ground; talk flaps the mouth and presets chain; bad input refused |
| CharacterIK | 3 | Hand reaches a target in reach; out-of-reach target stretches toward it; the bend closest to the current pose is kept |
| CharacterSpriteCache | 3 | Cached drawing looks the same as direct drawing; **busy scene much faster**; stays within its memory limit |
| CharacterRenderer / SceneRenderer | 2 | Draw cost by size; frame cost breakdown (background, characters, shapes) |
| AnimationStudio (UI) | 12 | Placeholder replaced and page without a project; scenes listed and **canvas fits the camera even when loaded while hidden**; base edit vs. Auto-key, **one undo step per edit**; value fields follow the playhead and key on change; Set Key / Delete Key; move (not before frame 0), copy, paste, curve type and delete keys; jump between keys; presets (characters only) with undo; length change with undo and playhead clamping; **real-time playback**, Space play/pause and arrow keys; **animation survives save and reopen** |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` no longer
lists the Animation Studio.

### Measured performance (Release, D: HDD)

| Operation | Result |
|---|---|
| 20 characters, 1280×720 frame | Direct 54.0 ms → **cached 6.7 ms**; cache 12.1 MB |
| Frame cost breakdown | Park background 3.9 ms, 20 characters 51 ms, 100 shapes 4.5 ms, empty 1.8 ms |
| Character draw cost | 100 px 0.58 ms, 200 px 1.56 ms, 400 px 2.23 ms, 800 px 3.85 ms |
| Busy scene (133 objects), direct drawing (as export will) | 72.9 ms per 1280×720 frame |
| 100 character thumbnails (96×128) | 140 ms |

### Problems found and fixed during this run

1. The scene canvas fitted the camera to its size while still hidden, so a
   scene loaded before the workspace was shown appeared tiny → fitting waits
   until the canvas is visible (also affects the Scene Studio; test added).
2. Applying a motion preset to a shape or image opened an error box → it is
   now refused with a status message, and locked characters are refused too.
3. The Play button tooltip promised Space in the timeline, but Space did
   nothing → implemented (test added).

### Not tested yet

- Real mouse dragging on the timeline and curve editor (the operations
  behind them are tested through the workspace API).
- IK dragging on the canvas with the mouse (the IK solver is tested).
- Preview speed with many characters whose pose changes every frame (KI-028).
- Debug build of this phase.

---

## Previous run: 2026-12-11 — Phase 3, version 0.3.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3. Project and test data on D: (HDD).

| Run | Command | Result |
|---|---|---|
| Release (RelWithDebInfo) | `ctest --preset msvc-release` | **167 / 167 passed** |
| Debug | `ctest --preset msvc-debug` (offscreen) | **165 / 165 passed** (before the 2 performance tests were added) |
| Headless UI | `QT_QPA_PLATFORM=offscreen` | All UI tests passed (28) |
| Desktop UI (real fonts) | `cf_ui_tests --gtest_filter=SceneStudio.*` | 11 / 11 passed, screenshots reviewed |
| Compiler warnings | MSVC `/W4 /permissive-` | 0 (one shadowing warning found and fixed) |

### New automated tests in Phase 3 (38)

| Suite | Tests | Covers |
|---|---|---|
| SceneModel | 6 | JSON round trip of all object kinds (pose, expression, ARGB colours, gradient); **unknown scene and object fields kept**; damaged, foreign, newer-version and unknown-kind files refused; validation limits (name, scale, coordinates, duplicate ids, 2000 objects); camera rectangle and image fitting; **every template valid at 16:9, 9:16 and 4:3, shapes only** |
| SceneRenderer | 7 | Shape bounds follow scale/rotation; **hit test picks the topmost, skips hidden and locked**; character feet anchor, image bounds, missing items detected; **camera frame pixels** (pan, opacity); missing character drawn as a red placeholder; template and busy-scene frame times |
| SceneLibrary | 9 | Add/update/remove **with undo/redo back to a clean project**; no-op edits are not undo steps; merged drag updates; natural name sort and unique names; invalid scenes refused; **save writes only changed files, deletes removed ones, reopen loads them**; damaged files skipped and never deleted; **autosave + recovery after a simulated crash**; **Save As includes unsaved scenes** and copies unreadable files; usage lookup for characters and assets |
| AssetImport | 5 | prepare + commit equals the old import; duplicates discard the staged copy; bad files and cancel leave no staged files; **background job imports 4 files + 1 error + 1 duplicate with progress**; cancel; deleting a running job waits safely and leftovers are removed on reopen; **event loop keeps running during a 256 MB import** |
| SceneStudio (UI) | 11 | Page without a project; templates menu, thumbnails, undo/redo of New Scene; **palette double-click and real drag-and-drop event place objects**; **mouse drag on the canvas = one undo step**, arrow nudges merge; **scale and rotate handles** (Shift snap); layers: order, visibility checkbox, lock blocks canvas clicks, duplicate (button and Ctrl+D), Delete key; **all property fields**, spin-box steps merge into one undo step, Fill camera, camera zoom/centre, rename, reset; **camera frame dragging**; save/reopen and missing-character warning; **background import from the Asset Library, then used in a scene**; screenshots |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` no longer
lists the Scene Studio. All 129 Phase 1–2 tests still pass after moving
character storage onto the shared `DocumentFileStore`.

### Measured performance (Release, D: HDD)

| Operation | Result |
|---|---|
| Night template, one 1920×1080 camera frame | 9 ms |
| Busy scene (park + 20 characters + 100 shapes), 1280×720 frame | **106 ms** — too slow for smooth dragging (KI-020) |
| Import a 256 MB file in the background | 4.4 s; the UI timer kept running (216 ticks of 20 ms, longest gap 97 ms) |
| App start, idle | Private memory 48.4 MB (Phase 2: 48.1 MB). Working set 111 MB, mostly shared Windows DLLs (shell, UI Automation); Phase 2's figure is not directly comparable |

### Manual / end-to-end checks

| Check | Result |
|---|---|
| Launch `CartoonForgeStudio.exe` 0.3.0, close via window | Title "CartoonForge Studio", exit code 0 |
| Visual review (desktop, real fonts): Scene Studio with park scene, two characters, selection handles, layer list, properties; camera at 160 % zoom with the outside area dimmed | Correct after the fixes below |

### Problems found and fixed during this run

1. Layer buttons were cut off ("F…d", "B…k") → normal buttons in two rows.
2. The canvas hint text was clipped → shorter text; details moved to tooltips.
3. A deleted object left the layer **Delete** button acting on nothing →
   selection is cleared and the button disabled (test added).
4. Window-level shortcuts do not fire in headless tests → the canvas also
   handles Ctrl+D itself (KI-026).
5. Signals that rebuild a list from inside that list's own signal could
   delete the item being reported → those edits are deferred or guarded.
6. Validation used a list for duplicate-id checks (slow at 2000 objects) →
   hash set.

### Not tested yet

- Native colour dialogs (shape colour, background) and the Import Files
  dialog: the code behind them is tested through the same functions.
- Real drag-and-drop with the mouse from the palette (the drop event itself
  is tested; Qt's drag loop cannot run in automated tests).
- Large SVG backgrounds and very large scenes (> 500 objects) on the canvas.
- Importing very large video files (> 2 GB).

---

## Previous run: 2026-12-11 — Phase 2, version 0.2.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3. Project and test data on D: (HDD).

| Run | Command | Result |
|---|---|---|
| Release (RelWithDebInfo) | `scripts\build.bat msvc-release` | **129 / 129 passed** (172 s wall time, one process per test) |
| Debug | `scripts\build.bat msvc-debug` | **129 / 129 passed** |
| Headless UI | `QT_QPA_PLATFORM=offscreen cf_ui_tests.exe` | **17 / 17 passed** |
| Compiler warnings | MSVC `/W4 /permissive-` | 0 |

### New automated tests in Phase 2 (46)

| Suite | Tests | Covers |
|---|---|---|
| CharacterModel | 11 | Unique, round-tripping option ids for all 18 option types; 10 distinct built-in expressions; JSON round trip (parts and image layers); unknown fields kept; **unknown option ids fall back to defaults**; wrong/newer format refused; validation (name, length, id, duplicate/clashing expression ids, layer scale/offset); expression fallback; accessory list rules; seeded randomizer is deterministic and varied |
| CharacterRenderer | 12 | **Every value of every body, face, hair/clothing option changes the drawing** (pairwise); every accessory and every colour changes it; **all 10 expressions look different from each other**; every eye state works with every eye style; bounds stable and growing with leg length; **poses move arms, legs and head**; image layers drawn at the right place and order (pixel check), missing image → placeholder; gallery images for review; thumbnail speed |
| CharacterLibrary | 11 | **Add/update/remove with undo/redo** back to a clean project; invalid input and no-op edits; merge of continuous edits into one undo step; sorting, search and categories; duplicate naming; **save writes files, deletes removed ones, reopen loads them**; **damaged files skipped and never deleted**; duplicate-id files; snapshot restore; **export/import across projects with images** (duplicate image reused, unique name, temp folder cleaned); tampered `.cfchar` refused without changes |
| ProjectUndo | 4 | Metadata edits undoable and drive the unsaved flag (including undo past a save); **characters autosaved and recovered after a simulated crash**; damaged character autosave changes nothing; **Save As includes unsaved characters** and copies unreadable files unchanged |
| CharacterStudio (UI) | 8 | Page without a project; New Character button, Edit → Undo/Redo through the window's actions, unsaved marker; **combo, colour swatch and accessory checkbox edits + undo/redo refresh the controls**; rename/category/empty name refused; category filter; expression preview linked between list and preview box; custom expression appears/undoes; Randomize and Duplicate; **image character with layers**, size spin box merges into one undo step, missing-image warning after asset removal; saved characters reappear after reopen |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` no longer
lists the Character Studio (it is now a working workspace).

### Measured performance (Release, D: HDD)

| Operation | Time |
|---|---|
| Create project | 422–1594 ms (HDD varies; includes loading the empty character library) |
| Import one 256 px PNG | 1.8–2.5 ms |
| Save | 160–919 ms |
| Open | 54–349 ms |
| Draw 100 character thumbnails (96×128) | 141–459 ms (1.4–4.6 ms each, warm vs cold) |
| App start, idle working set | 48.1 MB after 6 s (Phase 1: 42.6 MB) |

### Manual / end-to-end checks

| Check | Result |
|---|---|
| Launch `CartoonForgeStudio.exe` 0.2.0, close via window | Title "CartoonForge Studio", 48.1 MB, exit code 0 |
| Visual review: character gallery (12 random characters), all 10 expressions, Character Studio (Body tab, Hair & Clothes tab with waving pose + laughing, image character with layers) | Correct after the fixes below |

### Problems found and fixed during this run

1. Eyebrows were hidden under the hair fringe → fringe lines raised.
2. Colour swatches inherited the large button padding (only 5 of 8 fitted)
   → compact swatch style, 6 per row.
3. "New Character" button and the Category box were clipped; the preview
   expression box cut off "Laughing" → wider panels and combos.
4. The build failed with `C1069` because **C: is full**; temp files now go
   to `build\tmp` on D: (TD-013, KI-013).
5. Headless UI tests hung: the `qoffscreen` platform plugin was not
   deployed, so Qt showed a blocking error box. It is now copied next to the
   test executables (KI-019).
6. One shadowing warning (`id` parameter) fixed.

### Not tested yet

- Interactive file and colour dialogs (Import/Export `.cfchar`, From
  Images picker's "Import Images…", custom colour): the code paths behind
  them are tested through the library and picker APIs, not by clicking
  the native dialogs.
- Very large character libraries (> 500 characters).
- Large SVG artwork as image layers (only PNG tested automatically).

---

## Previous run: 2026-12-10 — Phase 1, version 0.1.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3, RelWithDebInfo build. Project and test data on
D: (5400 rpm HDD).

**Command:** `ctest --preset msvc-release`

**Result: 83 / 83 passed, 0 failed** (CTest wall time 30.7 s; each test runs
in its own process).

### Automated tests by area

| Suite | Tests | Covers |
|---|---|---|
| FileUtils | 10 | Atomic writes, size limits, SHA-256 known value, directory copy with excludes, Windows file name sanitizing (reserved names, forbidden characters, length), path containment |
| ProjectManifest / VideoSettings | 9 | Round trip, format id, damaged JSON, newer-version refusal, missing id/name, odd video sizes, preservation of unknown fields |
| ProjectDatabase | 5 | Schema creation, reopen keeps data, newer-schema refusal, backup with `VACUUM INTO` (path with apostrophe, overwrite), non-database file |
| Project | 14 | **Project creation**, standard folders, non-empty folder refusal, bad input, name sanitizing, **save + reopen**, open via project.json, backups on save, missing/foreign folders, corrupt manifest (with backup hint), missing database, **lock prevents double open**, repair of deleted folders, **Save As** (copy with assets and unsaved changes; original unchanged), Save As into itself refused |
| CrashRecovery / AutosaveService | 6 | **Simulated crash → recover → save clears recovery**, discard, autosave from a different project refused, writes only when dirty, timer-driven autosave, detaching stops autosave |
| ProjectManager | 6 | Create/open/close lifecycle and recent list, reopening the current project is a no-op, failed open keeps the current project, Save As switches to the copy, close discards autosave while destruction keeps it, autosave interval follows settings |
| AssetManager | 12 | **Import** (copy + metadata), duplicate detection, same name with different content, unsupported/missing/folder refusal, categories, **missing-file detection** and restore by re-import, relocate (and wrong-type refusal), remove, search/filter (LIKE wildcards escaped), rename validation, persistence across reopen, paths escaping the project treated as missing |
| ThumbnailCache | 4 | Aspect-preserving downscale, no upscaling, disk cache reused after source deletion, invalid image |
| AppSettings | 6 | Defaults, persistence, clamping, invalid video ignored, recent list order/dedupe (case-insensitive)/cap, change signals |
| MemoryMonitor | 1 | Working set, peak and total RAM are reported |
| PerformanceSmoke | 1 | Timings below (limits set about 5× higher to catch large regressions only) |
| MainWindow (UI) | 6 | All 9 workspaces in order, navigation, **planned workspaces contain no buttons**, title/dirty/dashboard follow the project lifecycle, asset library import + duplicate + unsupported file + background thumbnails written to cache, theme switching |
| Theme (UI) | 3 | No unresolved stylesheet tokens, text/background contrast, palette applied |

### Measured performance (PerformanceSmoke, D: HDD)

| Operation | Time |
|---|---|
| Create project | 896 ms |
| Import 20 × 256 px PNG | 36 ms total (1.8 ms each) |
| List assets | < 1 ms |
| Save | 473 ms (atomic manifest write + database backup) |
| Close | 387 ms (WAL checkpoint) |
| Open | 139 ms |

Before TD-007 (default rollback journal), one asset import took about 300 ms.

### Manual / end-to-end checks

| Check | Result |
|---|---|
| Launch `CartoonForgeStudio.exe` | Window "CartoonForge Studio" shown; **42.6 MB** working set after 6 s |
| Close via window close | Exit code 0; log shows start and exit lines |
| Open a project from the command line, where a hand-made project has a leftover `.autosave` (crash state) | "Recover Unsaved Changes" dialog shown over "Crash Test — CartoonForge Studio"; missing standard folders recreated |
| Kill the process (stale `.cartoonforge.lock`), then relaunch | Project opens normally (no "already open" error); recovery offered again |
| Visual review of screenshots (dashboard empty/with project, asset library, settings dark, dashboard light) | Layout correct after fixes (see below) |

### Problems found and fixed during this run

1. `NOT NULL constraint failed: assets.tags`: a null `QString` binds as SQL
   NULL in Qt 6. Fixed by binding empty strings (9 asset tests had failed).
2. Unresolved `@` token in the stylesheet comment, caught by a theme test.
3. Asset import took about 300 ms per file on the HDD. Fixed with WAL
   (TD-007).
4. Visual issues: clipped "Show File" button, invisible checkbox and spin-box
   indicators, thumbnail labels misaligned, unnecessary horizontal
   scrollbars. All fixed and re-checked in screenshots.

### Not tested yet

- Debug preset build
- Headless UI test run (`QT_QPA_PLATFORM=offscreen`)
- Interactive dialogs (New Project, Properties, Save As, file pickers):
  exercised indirectly through the core API, not by automated UI clicks
- Low-memory conditions, network drives, read-only folders
- Intel Quick Sync and video export (Phase 5)
