# CartoonForge Studio — User Guide

_Version 0.8.8. This version covers projects, the Character Studio, the
Scene Studio, the Animation Studio, the Story Studio, the Audio Studio,
voices (text-to-speech), the Production Studio, the Asset Library and
Settings._

## Installing

Run **CartoonForgeStudio-<version>-Setup.exe**. It installs for you only
(no administrator needed) unless you choose all users, adds a Start menu
entry (and a desktop icon if you tick it) and starts the app at the end.
Everything the app needs comes with it, including **FFmpeg** for MP4 and
GIF export and for OGG and video sound, the voice engine (ONNX Runtime)
and speech recognition (whisper.cpp). Voice, drawing and story-writer
**models** are not included; add them in Settings. Uninstalling removes
only what was installed: your projects, settings and models stay.

## The window

- **Left sidebar:** the workspaces. Click one, or press **Ctrl+1** to
  **Ctrl+9**.
- **Bottom bar:** the open project's name, autosave status, and (in Advanced
  mode) memory use.
- **F1** lists all keyboard shortcuts.

Pages marked **"Planned · Phase N"** describe a studio that is still being
built. They have no buttons yet.

## Projects

A project is a folder that holds everything for one cartoon. New projects go
to `D:\CartoonForge\Projects` unless you choose another place.

| To… | Do this |
|---|---|
| Start a cartoon | **New Project…** on the Dashboard, or **Ctrl+N**. Choose a name, a location, a video size (for example 1920 × 1080) and a frame rate (24 fps is classic animation). |
| Open one | **Open Project…** (**Ctrl+O**) and pick its `project.json`, or double-click it under *Recent projects*. |
| Save | **Ctrl+S** |
| Make a copy | **File → Save As…** (**Ctrl+Shift+S**). You continue working on the copy, and the original is left as it was. |
| Change name, size or frame rate | **File → Project Properties…** |
| Close | **Ctrl+W** |

When there are unsaved changes, the window title shows `*`, and closing asks
whether to save.

### Undo and redo

**Edit → Undo** (**Ctrl+Z**) and **Redo** (**Ctrl+Y** or **Ctrl+Shift+Z**)
work for character edits, scene edits and project properties. The menu shows what will
be undone, for example "Undo Change hair colour". Undoing everything back to
the last save removes the `*`. Importing or removing assets cannot be undone.

### Autosave and recovery

While you have unsaved changes, CartoonForge writes a recovery copy every
2 minutes. You can change the interval in Settings. The recovery copy never
replaces your own save.

If the app closes unexpectedly, opening the project again asks:
**Recover** restores the unsaved changes (then press Ctrl+S to keep them),
and **Discard** throws them away.

## Character Studio

Design the characters of your cartoon (**Ctrl+2**).

**Create a character**

- **New Character** builds one from ready-made cartoon parts. Give it a
  name and, if you like, a category (for example *Heroes*).
- **From Images…** builds one from your own artwork (PNG or SVG works best,
  with a transparent background). Pick images already in the Asset Library
  or use **Import Images…** in the picker.
- **Picture Character…** makes one from pictures of it drawn in any style —
  for example by an AI image maker, in the style of a cartoon you like.
  Add one picture per pose (**Add Pictures…**) or a whole character sheet
  (**Add a Sheet…**: it is split into separate pictures and its labels are
  left out); plain backgrounds are removed. With Online AI turned on,
  **Draw with Gemini…** draws the character you describe, full-body in a
  T-pose on white: it is added like a picture, and its joints are found by
  themselves. Choose what each picture is:
  **Standing** (the main one), **Walking** (and **Walking, other step**),
  **Running**, **Sitting**, **Waving**, **Both arms up**, or a **Face**
  (happy, sad, angry …). Then click the **eyes** and the **mouth** on the
  standing picture (and on face pictures): the character can then blink,
  talk and change faces. The character changes pictures as it moves: a
  walk shows the walking pictures one step after the other, "sits" the
  sitting picture, a wave the waving one. Use big pictures (1000 pixels
  tall or more) for sharp videos; **Edit Pictures…** changes them later.
  Small pictures (from a sheet, for example) look soft in a video: **Make
  Sharper** makes the chosen picture 4× bigger and sharper, **Make All
  Small Sharper** does it for every used picture under 1000 pixels tall
  (about 20 seconds a picture; **Stop** stops it). The face marks stay. It
  uses a free AI upscaler when one is in the `upscale` folder of the
  drawing folder (for example `RealESRGAN_x4plus_anime_6B.pth`); without
  one the pictures are enlarged the simple way, which is softer.
  **Best: a T-pose picture** — one character, from the front, arms
  straight out to the sides, legs a little apart, plain background, big
  (1000 pixels or more). The app then **finds the joints by itself** when
  you add it (or click **Find Joints**), and the arms hang down when the
  character just stands. Nothing is hidden behind the arms, so every move
  is clean.
  **Smooth moves:** on the standing picture choose *Click on the picture
  to → Mark the joints* and click the 13 joints the window names (neck,
  shoulders, elbows, hands, hips, knees, feet). Set *Drawn from* to the
  front or the side; for a side view, click a hidden far arm or leg on the
  same places as the near one. The picture is then cut into parts that
  bend with every motion — no more jumping between pictures. *Try a move*
  shows it walking, waving or bending its knees. If background was left
  inside the picture (for example between an arm and the body), choose
  *Erase background left inside* and click it. A sitting picture is still
  used for sitting.
- **A joint or face mark in the wrong place** (found by itself, or clicked
  a little off): with *Mark the joints* or *Mark the face* chosen, point
  at it — it grows and shows its name — and **drag** it where it belongs.
  The **arrow keys** then nudge it one pixel at a time (**Shift**: ten).
  **Undo** takes back a moved point. Once all marks are placed, a click
  elsewhere does nothing: **Clear Joints** or **Clear Face** starts again.
- **Fix-up brush:** choose *Click on the picture to → Fix with a brush*
  and drag over the picture. **Mend** paints over a stray line, a spot or
  leftover background with the colours around it; **Paint a colour**
  paints (click the colour button, or right-click the picture to take a
  colour from it); **Erase** makes it see-through. Set the brush size;
  **Undo** takes back brush strokes and background erasing.

**Change the look** (characters built from parts) with the tabs on the
right:

| Tab | Options |
|---|---|
| Body | head shape, body shape, leg length, hands, skin colour |
| Face | eyes and eye colour, eyebrows, nose, mouth size |
| Hair & Clothes | hair style and colour, top, bottom, shoes, each with a colour |
| Extras | glasses, cap, hair bow, necklace, accessory colour |

Click a colour dot, or **…** to choose any colour. **Randomize Look** picks
random parts and colours (Ctrl+Z brings the previous look back).

**Expressions:** every character has 10 built-in expressions (neutral,
happy, sad, angry, surprised, scared, laughing, crying, confused, sleeping).
In the **Expressions** tab click one to preview it, **New…** to make your own
from it, and **Use as Default Expression** to choose the face used when the
character is placed in a scene. The **Preview** boxes under the picture also
let you try a few poses (waving, cheering, …). Poses are only a preview
until the Animation Studio arrives.

**Image characters:** the **Layers** tab lists the images, back to front.
Add more with **Add Images…**, reorder them with the arrow buttons, and
move or resize the selected layer with *Left / right*, *Up / down* and
*Size* (100 % = normal character height). If a layer's image is removed from
the Asset Library, the layer shows a red placeholder and a warning.

**Library:** search by name or category, filter by category,
**Duplicate**, **Delete** (undoable), **Export…** a character to a `.cfchar`
file and **Import…** it into another project. Exported files include the
character's images.

Characters are saved with the project (**Ctrl+S**) and are included in
autosave and crash recovery.

## Scene Studio

Put your characters into places (**Ctrl+3**).

**Scenes** (left): **New Scene** opens a menu: *Blank*, or a template —
*Sunny park*, *Night*, *Room*, *Beach*. Templates are made of simple shapes,
so you can change every part. Their background pieces start **locked** so
clicks reach your characters; unlock them in the layer list to edit them.
**Duplicate** and **Delete** work on the selected scene (Delete can be
undone). Rename a scene in *Properties* when nothing is selected.

**Add things:** the *Add to scene* tabs list your **Characters**, the
**Images** in the Asset Library, and **Shapes**. Drag one onto the canvas,
or double-click it to put it in the middle of the camera view.

**On the canvas:**

| To… | Do this |
|---|---|
| Select | Click the object (or click it in the layer list) |
| Move | Drag it. Hold **Shift** to move only across or only up/down. Arrow keys move 1 px, **Shift**+arrow 10 px |
| Resize | Drag a square corner handle |
| Rotate | Drag the round handle above the object. Hold **Shift** for 15° steps |
| Duplicate / delete | **Ctrl+D** / **Delete** |
| Zoom the view | Mouse wheel, the **−** / **+** buttons, or **Fit Camera** |
| Pan the view | Hold **Space** and drag, or drag with the middle mouse button |
| Move the camera | Drag the edge of the white camera frame |

Each drag is one undo step.

**The camera:** the white frame is what the finished video will show; the
darker area around it will not be in the video. With nothing selected,
*Properties* shows the camera's centre and zoom (200 % shows half as much,
twice as big) and **Reset Camera**.

**Layers** (right, front at the top): tick or untick to show or hide;
**Forward** / **Back** change the order; **Lock** stops an object from
being clicked or dragged on the canvas (you can still edit it in
*Properties*).

**Properties** of the selected object: name, position, rotation, scale,
opacity, *Mirror horizontally*; the expression of a character; the size of
an image or shape; shape type, colour and an optional top-to-bottom
gradient. **Align to camera** centres the object, and **Fill** makes an
image or shape cover the whole camera frame — handy for a background
picture.

If you delete a character or image that a scene uses, the scene shows a red
placeholder and a warning instead. Undo the deletion (or import the image
again) to bring it back.

Scenes are saved with the project (**Ctrl+S**) and are included in
autosave, crash recovery and Save As.

If a scene is animated, the Scene Studio shows and edits its **first
frame**.

### Lighting and shadows

Select nothing (click an empty part of the canvas) to see the scene's
**Lighting**:

- **Light:** *None, Daylight, Morning, Evening, Night* or *Indoor*. It
  colours the whole picture and turns shadows on. Change any value below
  and it shows *Custom*.
- **Light colour**, **Colour strength** and **Brightness** fine-tune the
  look.
- **Shadows**, **Shadow direction** (0° = straight back, negative = to the
  left, positive = to the right — put it on the side away from the sun or
  lamp), **Shadow length** (long for morning and evening) and **Shadow
  darkness**.
- If the light changes during the scene (see *Light changes* in the
  Animation Studio), a note says so and these are the values at the start.

For each object: **Casts a shadow** (on for characters; turn it on for
things standing on the ground, like a bench or a ball) and **Glow** (makes
it a light: a lamp, the moon, the sun). The built-in backgrounds are
already lit.

### Effects

Also with nothing selected, under **Effects**:

- **Weather:** *Rain, Snow, Falling leaves, Sparkles, Fog, Smoke* or
  *Dust*, drawn over the whole scene and moving as it plays. **Amount**
  says how much; **Wind** blows it left (negative) or right.
- **Glow** makes bright parts shine softly (magic, dreams); **Blur** makes
  the picture soft (memories, waking up).
- **Starts with:** how the scene begins after the one before it in the
  video — *Cut*, *Fade through black*, *Dissolve* or a *Wipe* — and
  **Transition time**. You see it in the exported video.

A story that says "it is raining", "a snowy morning", "misty", "වැස්ස" or
"මීදුම" gets that weather by itself, and its scenes fade in.

### 3D models

The **3D** tab of *Add to scene* lists your 3D models and two ready-made
ones, a **Robot** (motions: Idle, Wave, Walk) and a **Toy rocket** (Hover,
Spin). Add one like any other item; a sample is copied into your project the
first time. Import your own models in the Asset Library: glTF 2.0 files
(`.glb`, or `.gltf` with its files next to it).

A model is drawn as a cartoon in its box (resize it with **Size**). With it
selected:

- **Turn**: 0° shows its front, 90° its side, 180° its back.
- **Tilt**: see it from above (more) or below (less).
- **Motion**: a motion stored in the model file, or *Standing still*. It
  plays and repeats along the timeline.
- **Look**: *Cartoon* (flat shades), *Soft shading* or *Flat colours*;
  **Cartoon outline** on or off.

Models cast shadows and take the scene's light like everything else. In the
Animation Studio, key **3D turn**, **3D tilt** and **3D motion** (a new
motion starts at its key) — for example a half turn from 0° to 180°, or Walk
from frame 24.

## Animation Studio

Make your scenes move (**Ctrl+4**). Pick the scene at the top left.

**The idea:** the timeline at the bottom runs from frame 0 to the scene's
**Length** (at the project's frame rate, e.g. 24 frames = 1 second). A
*keyframe* (key) stores a value at one frame; between keys the value moves
smoothly. The red line is the **playhead**: the canvas always shows the
scene at that frame.

**Changing things:** select an object on the canvas or in the timeline and
drag it, or type values on the **Object** tab (position, rotation, scale,
opacity; for characters also expression, joints and the face: *Mouth
open*, *Mouth shape*, *Blink* and *Look left/right / up/down*).

**Faces:** *Mouth shape* picks how the mouth looks while talking — *Ah*,
*Ee*, *Oh*, *Oo*, *F/V* or *M/B/P*; *Automatic* follows the expression and
*Mouth open*. *Blink* 1 closes the eyes (0.5 half-closes them). *Look*
moves the eyes: −1 left/up, 1 right/down, in the character's own
direction. **Set Key** leaves these alone until they have keys.

- A value that **already has keys** gets a key at the playhead.
- A value **without keys** changes for the whole animation — unless
  **Auto-key** is on (it turns red): then the change is recorded as a key
  at the playhead, and the earlier frames keep the old value.
- Values that have keys are shown in **orange**.

**Set Key** records the object's position, rotation, scale and pose at the
playhead; **Delete Key** removes its keys at the playhead. **Reset Pose**
straightens every joint.

**Posing characters:** turn on **Bones** to see the joints. Drag a yellow
hand or foot handle and the arm or leg bends to reach it.

**The camera:** drag the edge of the camera frame. With
Auto-key on (or once the camera has keys) this animates the camera — for a
pan or a zoom-in.

**Camera moves** (at the end of the Motions list): *Pan left*, *Pan
right*, *Zoom in*, *Zoom out* and *Slow drift*. They need no selection and
start from where the camera is at the playhead.

**Light changes** (after the camera moves): *Sunrise*, *Full daylight*,
*Sunset*, *Night falls*, *Lights off*, *Lights on* and *Back to plain*. They
need no selection: the scene's light fades from how it is at the playhead
to the new light over the length you choose (*Lights off* / *on* switch at
once). The keys appear on the **Light** row of the timeline, where you can
move or delete them like any key.

**Parallax (depth):** when the camera moves, things far away should move
less than things close by. In the **Scene Studio**, give an object a
**Depth**: 1 = normal, 0 = stays put in the picture (sky), 0.2–0.8 = far
away (hills, mountains), above 1 = right in front of the camera. The
built-in backgrounds already have depths. Depth only shows when the camera
moves during the animation; at frame 0 everything is where you placed it.

**Motions** tab: ready-made moves for characters — *Idle, Walk, Run, Jump,
Sit, Stand, Fall, Wave, Dance, Talk, Cry, Laugh, Blink* (blinks every few
seconds), *Turn around* and *Look around* (glances left, then right).

**Turning round:** **Facing left (mirrored)** on the Object tab turns the
selected object round. With Auto-key on (or once it has keys) the turn
happens at the playhead; a walk applied after a turn goes the new way. Select a character, put
the playhead where the motion should start, choose a motion and its length
in seconds, and click **Apply**. The motion is written as ordinary keys, so
you can change any of it afterwards. Motions can follow each other (e.g.
Walk, then Wave).

**Timeline:**

| To… | Do this |
|---|---|
| Move the playhead | Click or drag in the ruler; **←** / **→** one frame (**Shift**: 10); **Home** / **End** |
| Play / pause | **▶ Play**, or **Space** in the timeline. **Loop** starts again at the end |
| Jump to the previous / next key | **◀◆** / **◆▶** |
| See an object's tracks | Click its row (the selected object is always open) |
| Select keys | Click a key (**Ctrl**+click adds); drag over empty space to select several; **Ctrl+A** all |
| Move keys | Drag them (whole frames; they snap to the playhead) |
| Copy / paste keys | **Ctrl+C**, then **Ctrl+V** pastes at the playhead |
| Delete keys | **Delete** |
| Change the curve | Right-click a key, or use the **Keys** tab |
| Zoom | **Ctrl**+wheel, or **Fit**; **Shift**+wheel scrolls sideways |

**Keys** tab: shows the selected keys and how the value travels to the
next key: *Hold (step)*, *Linear*, *Ease in*, *Ease out*, *Ease in and out*
(the default) or *Bézier curve* — drag the two handles in the curve editor
to shape it.

**Quality** (*Full*, *Half*, *Quarter*) draws the preview at lower
resolution so playback stays smooth on slow computers. It does not affect
the finished video. Playback keeps real time: if a frame takes too long to
draw, frames are skipped rather than slowing down.

Every change is one undo step (**Ctrl+Z**). Animation is saved inside the
scene, so it is included in save, autosave, crash recovery and Save As.

If the scene has sound (see Audio Studio), **Play** plays it with the
picture; the picture follows the sound so the two stay together. A sound
that is still loading is silent that time and the status bar says so.

## Story Studio

Write a story and let the app turn it into scenes. Everything works
offline; the story is read by rules, not by an AI (an optional AI writer
can help, see *AI Writer* below). The result is ordinary scenes and
characters that you then change in the other studios.

1. **Write** the story on the left (or click **Example**). It is saved
   with the project; **Ctrl+Z** in the text undoes typing.
2. Click **Make Storyboard**. The right side lists the scenes and, inside
   each, its *moments*: who does what, the motion, the face and how long it
   takes.
3. **Check and change** the storyboard. Select a scene to change its title
   or background; select a moment to change who it is, the text, the
   motion, the face, a **Light** change, the length, or to make it start together with the
   moment before. **Remove** takes out what you do not want. Moments with a
   ⚠ could not be turned into animation; the note says why.
   A scene also has a **Light** (time of day; *Automatic* uses the
   background's own) and **Keep the camera still**. Otherwise the camera
   moves gently closer to whoever speaks and back out for walks, runs and
   other big moves.
   **People by who they are** count as characters too: "the kid", "the
   shop owner", "grandma", "a police officer", "ළමයා", "මුදලාලි" … Each
   gets a look that fits (a child is small, a grandpa has grey hair and
   glasses, a police officer wears a dark jacket and cap).
   **Check Story…** lists everything the story needs, in four groups —
   **Characters**, **Places**, **Things** and **Actions** — each ✅ ready,
   ➕ made when you build, or ❌ missing. Fix what is missing: choose a
   motion for an action the app has no motion for (or **Use Nearest
   Motions**: "gives" → point, "asks" → talk, "drinks" → eat …), or **Draw
   Backgrounds…** for a place shown with a stand-in ("Room" for a shop).
   Then **Build Scenes** from there.
   **Things in hands:** a moment that names a thing — "Mia picks up a
   book", "The shop owner gives a biscuit packet to the kid", "The kid eats
   the biscuit" — puts the thing in the scene and in the character's hand:
   **give** reaches out and the other character **takes** it (they turn to
   face each other), **pick up** bends down for it, **hold**/**carry** keeps
   it in front, and food that is **eaten** is gone at the end. A thing
   without a picture of its own is a simple coloured shape. In the
   Animation Studio a thing's **Held by** track says who holds it from
   which frame (Sinhala: දෙනවා, ගන්නවා, අල්ලාගෙන, අහුලනවා).
4. **Cast:** for each name, choose a character from your library or keep
   **New character** (one is made for you; the same name always gets the
   same look). If voices are installed, also choose each character's
   **Voice** and the **Narrator's voice**, or keep **Automatic** (the
   narrator gets the default voice, the characters the other voices of the
   same language in turn).
5. Click **Build Scenes**. The scenes appear in the Scene, Animation, Audio
   and Production studios. **Open in Animation Studio** shows the selected
   scene. One **Ctrl+Z** undoes the whole build. Built characters blink
   now and then, and while someone speaks the others look at them.
   With **Show me how it's built** ticked (next to Build Scenes; on by
   default), a cursor then walks you through what was made: it makes
   each new character in the Character Studio (body, face, then hair and
   clothes), opens each scene in the Scene Studio, drags the characters in, shows the
   motions and plays the scene in the Animation Studio, and visits the
   Audio Studio for the lines. A caption at the bottom says what is
   happening. **Faster** speeds it up (1×, 2×, 4×); **Skip to end** or
   **Esc** stops it. While it runs, mouse clicks on the window are
   ignored. The scenes are already complete before the tour starts, so
   skipping loses nothing. Untick the box to go straight to the result.

**How to write so the app understands:**

| You write | It becomes |
|---|---|
| `Scene 2: The beach`, `# The beach`, `INT. KITCHEN - NIGHT`, `Chapter 3` | A new scene. Words like park, forest, beach, sea, room, kitchen, home, night, moon choose the background |
| `Characters: Mia, Leo` | The cast (optional: names are also found in the text) |
| `Setting: beach` | The background of the current scene |
| `The park at sunset`, `In the morning…`, `INT. KITCHEN - NIGHT` | The scene's light: morning, day, evening or night |
| `Leo walks to the bench.` / `Mia runs to Leo.` | Walks to it (turning round first if it is behind) and stops there; then faces the others again |
| `Leo turns around.` / `Leo turns to Mia.` | Leo turns round / faces Mia |
| `The sun sets.`, `Night falls.`, `It gets dark.`, `The sun rises.`, `The sun comes out.` | The light changes during the scene (the sun sinks at sunset and is gone at night) |
| `Mia turns off the light.` / `Leo turns on the lamp.`, `The lights go out.` | The light switches off / on |
| `Mia: Hello!` or `Mia (happy): Hello!` on its own line | Mia says the line (talking, with that face) |
| `MIA` on one line, the words on the next (screenplay style) | Mia says the line |
| `"Hello," said Mia.` | Mia says the line |
| `Leo walks to the bench.` | Leo walks. Known motions: walk, run, jump, sit, stand up / get up, fall, wave, dance, talk, cry, laugh, wait, turn, look around, clap, point, nod, shake the head, bow, hug, cheer, think, shrug, kick, climb, sneak / tiptoe, shiver, lie down, eat / drink, throw (and similar words: strolls, jogs, hops, kneels, trips, giggles, glances, applauds, embraces, celebrates, wonders, trembles, sips, tosses…) |
| `Mia smiles.` / `Mia is sad.` / `Leo falls asleep.` | A change of face: happy, sad, angry, surprised, scared, confused, sleeping (also worried, grumpy, startled, puzzled, yawns…) |
| Sinhala: `චරිත: මියා, ලියෝ`, `දර්ශනය 1: උද්‍යානයේ`, `මියා දුවනවා.`, `ලියෝ අත වනනවා.`, `මියා: ආයුබෝවන්!` | The same in Sinhala: cast, scenes, motions, faces and lines. Names may take endings (`මියාට`); in `මියා ලියෝ ළඟට දුවනවා` Mia runs to Leo; `ඔහු` / `ඇය` / `ඔවුන්` mean the last character(s). `කථකයා:` is the narrator. Words like `වෙරළ`, `ගෙදර`, `රෑ`, `හවස` choose the background and light |
| `Mia sits down and cries.` | Two moments, one after the other |
| `Mia and Leo dance.` | Both dance at the same time |
| `Suddenly he jumps.` | he / she / they mean the last character(s) mentioned |
| `Narrator: Long ago…`, or any sentence without a character | Told by the narrator |

A sentence with a verb the app does not know (*Mia polishes the lamp*) keeps
the character still and shows a warning; pick a motion for it in the
storyboard.

**Dialogue sound.** Every spoken or narrated line is put on the scene's
**Dialogue** or **Narrator** sound track as a *placeholder*: a dashed clip
that shows the words and where they go, but plays nothing. Click **Make Voices** to let the chosen voices read every placeholder
(see *Voices* below), or in the Audio Studio select a placeholder and click
**Record**: your recording replaces it at the same place. **Make Voices**
again, when every line has a voice, offers to make them again with the
voices chosen now; recordings are never replaced.

**AI Writer.** If a language model is installed (Settings → AI story
writer), **AI Writer…** next to **Example** opens a window where a model on
this computer either **turns your story into a script** — the form shown
in the table above, using only motions and feelings the app can animate —
or **writes a new story from an idea** ("a shy robot who wants to join the
school band"). Click **Write**: the text appears as it is written (about a
minute for a short story; the first time the model loads it can take 2–3
minutes). **Stop** keeps what was written so far. Read the script and edit
it if needed, then click **Use This Script**: it replaces the story text
(**Ctrl+Z** brings yours back) and, with *Make the storyboard right away*
ticked, the storyboard is made from it. **Write Again** tries once more.
Nothing is sent online.

**Style from Video.** Click **Style from Video…** and choose a cartoon you
like. The app watches it on this computer (it needs FFmpeg) and shows what
it found: its colours, the colours its characters wear, their skin and
hair, the look (dark, muted, warm…), the light, how long its shots last and
whether its camera moves. Click **Use This Style**: new characters get
those colours (their shapes stay their own), built scenes take on the
video's colours and light (a scene with its own **Light** keeps it), the
camera stays still if the video's does, and moments get longer for slow
videos and shorter for fast ones. Tick **Make the project's video this
shape too** to make, for example, a vertical video like the one you chose.
Only the style is used: nothing of the video itself is copied, and the
drawings stay in the app's own style. The style line under the buttons
shows the style in use; **Remove Style** goes back to the app's own
colours. Build Scenes again to see a change.

**Draw Backgrounds.** After making the storyboard, click **Draw
Backgrounds…** to let an AI drawing model on this computer draw a new
background picture for each ticked scene: the place the scene is in
(office, street, school… found from the scene's words, English or
Sinhala), as an empty cartoon background in the light and colours of your
video style. Hover over a scene to see what the model is asked to draw.
Click **Draw** and wait (seconds to minutes a picture; **Stop** at any
time), then **Use Backgrounds** and **Build Scenes**: the drawn picture
takes the place of the simple background, behind your characters. **Use
Simple Backgrounds** puts the ticked scenes back to the app's own
background. It needs the free drawing program (stable-diffusion.cpp's
`sd-cli.exe`, in `D:\CartoonForge\Drawing\engine`) and an image model
such as SD-Turbo in a sub-folder of `D:\CartoonForge\Drawing`; check the
model's licence before you sell videos. Nothing is sent online, and only
words are given to the model: nothing of the video you chose is copied.

**Draw Things.** Things the story names (a biscuit packet, a cup, a
ball…) are simple coloured shapes until they are drawn. Click **Draw
Things…** (or **Draw Things…** in Check Story) to let the same AI drawing
model draw each ticked thing as a cartoon picture. It is drawn alone on a
white background, then cut out, so only the thing is used. Each thing is
drawn once and used in every scene that names it, and characters can
hold, give and eat it. Click **Draw**, then **Use Pictures** and **Build
Scenes**. A thing the model cannot draw clearly is tried twice, then stays
a simple shape. **Use Simple Shapes** takes the ticked pictures away
again. Things drawn before start unticked. With Online AI turned on, both windows also offer
**Gemini online** as the model: each picture takes seconds instead of
minutes, and the words describing it are sent to Google.

**Building again.** After changing the storyboard (or making it again from
changed text), **Build Scenes** updates the scenes it made before instead of
adding new ones. It asks first, because changes you made to those scenes in
other studios are replaced. A scene you deleted is made again as a new one.

## Audio Studio

Add dialogue, music and sound effects to a scene, or record your voice.

- Pick the **Scene** at the top. The tracks show the scene's sound; the
  shaded part after the end of the scene is not heard.
- **Sounds** (left) lists the project's audio files, and videos whose sound
  can be used (those need FFmpeg). **Import Sound…** adds a file to the
  Asset Library. Double-click a sound, or select it and click **Add at
  Playhead**, to put it at the playhead on the selected track (a new track
  is made if none is selected).
- **Move** a clip by dragging it, also to another track; it snaps to the
  playhead. **Trim** it by dragging its left or right edge. **Delete**
  removes the selected clip.
- **Clip** panel: volume (0–200 %), fade in and fade out (ms), mute.
- **Track** panel: name, volume, mute, **Remove Track**; **New Track**
  adds one.
- **▶ Play** (or **Space** in the tracks) plays from the playhead and
  stops at the end of the scene. Click the ruler to move the playhead;
  **Home** goes to the start.
- **● Record** records from the microphone (Windows' default input)
  while a level meter shows it is working. **■ Stop** adds the take to
  the Asset Library and places it on a **Voice** track where recording
  began. If a dialogue placeholder (from the Story Studio) is selected when
  you start, the take replaces that placeholder instead, with lip sync and
  timing (see *Voices*).
- **Mouth of … / Lip Sync** (Clip panel) makes a character's mouth follow
  the selected clip's sound.
- **Words** (Clip panel) is what is said in the clip: its subtitle. Lines
  from the Story Studio and **Speak…** fill it in; for a recording or an
  imported sound, type it or click **Transcribe** to let speech
  recognition write it down (see *Speech recognition*). **Transcribe All**
  does every clip in the scene that has a sound but no words yet.

- **Speak…** lets a voice say a line: type it (or keep the selected
  line's words), choose the voice, **Listen**, then **Speak**. With a line
  selected (a placeholder or a line spoken before) the voice replaces it;
  otherwise the line goes on the **Voice** track at the playhead. **Voice
  All Lines** speaks every placeholder of the scene.

Supported files: WAV, MP3 and FLAC work on their own; OGG and the sound
of MP4/MOV/WEBM/MKV videos need FFmpeg (see Settings). Every change is one
undo step and is saved inside the scene.

## Production Studio

Put the scenes in order and make the finished video.

- **Film** (left): the scenes play in this order. Select a scene and use
  **Earlier** / **Later** to move it; untick a scene to leave it out. Both
  are undoable and saved with the project. Until you change the order the
  film follows the Scenes list (by name); after that, new scenes are added
  at the end.
- **Episodes**: the list at the top of **Film** shows the *Whole film*
  or an episode. **New Episode…** makes one — a film of its own, for
  example one story of a series — then tick the scenes it has (they join
  at the end) and put them in order with **Earlier** / **Later**. A new
  scene does not join an episode by itself. **Rename…** and **Delete**
  change it (deleting keeps the scenes). Everything is undoable and saved
  with the project. With an episode chosen, *Whole episode* exports it.
- **Export**: the **Whole film** (or **Whole episode**) or **One scene**, then:
  - **Format**: MP4 video (H.264 + AAC sound), **WebM video** (VP9 +
    Opus sound, for the web), **MOV for video editors** (ProRes, large
    files that edit well), animated GIF, PNG image sequence (a folder of
    numbered frames) or WAV sound only. A format the FFmpeg in use cannot
    make is greyed out.
  - **See-through background (characters only)** for WebM, ProRes and PNG
    images: the video has no background — only the characters, 3D models
    and the things they hold, with their shadows — so a video editor can
    lay it over other video. The scene's light still colours the
    characters; weather is drawn over everything (turn it off if you do not
    want it); a *fade through black* becomes a fade in and out of nothing.
  - **Size**: the project size, 720p 24 fps, 1080p 24 fps, 1080p 30 fps,
    GIF 480p 12 fps, or **Custom** width, height and fps. When the shape
    differs from the project's, the picture is centred with black bars.
  - **Quality** (Smaller file / Normal / High quality) and **Encoder**
    (the Windows encoder is recommended; Intel Quick Sync needs an Intel
    graphics chip) for MP4.
  - **Include sound** for MP4.
  - **Subtitles**: **Subtitle file (.srt)** saves the words of every clip
    as subtitles next to the video (for a PNG sequence, inside its
    folder), for video players and YouTube. **Subtitles in the picture**
    draws them at the bottom of every frame. Only clips with words get
    subtitles; a long line is shown in parts.
  - **Save to**: by default the project's `renders` folder.
- **Export** runs in the background: you can keep working. The progress
  bar shows the frame, speed and time left; **Cancel** stops it and
  nothing half-finished is left behind.
- **Render queue**: to make several videos one after another, set up an
  export and click **Add to Queue** instead of Export (each keeps its own
  format, size and file), or **Add All Episodes** to queue every episode
  with the settings shown. Then **Start Queue**: the exports are made in
  turn in the background while you keep working. **Stop** stops the one
  being made (nothing half-finished is kept) and the rest keep waiting for
  the next Start; one that fails does not stop the others. **Remove**
  takes a waiting export out; **Clear Finished** empties the done ones.
  The queue is not saved: it is empty when the project is opened again.
- **Finished exports** lists results; **Show in Folder** and **Open Log**
  (each export writes a log in `renders/logs`).

MP4, WebM, ProRes and GIF need FFmpeg (the one that comes with the app
makes all of them). PNG and WAV export always work.

## Asset Library

Use it to bring your own pictures and sounds into a project.

- **Import Files…**, or drag files from File Explorer onto the page.
  Supported: PNG, JPG, BMP, GIF, SVG, WAV, MP3, OGG, FLAC, MP4, MOV, WEBM,
  MKV and 3D models (GLB, glTF 2.0). A `.gltf` and the files it uses are
  packed into one `.glb`; a model the app cannot read (another version,
  compressed meshes, a damaged file) is refused with the reason. Importing runs in the background: a progress bar shows the
  current file, you can keep working, and **Cancel** stops it (files
  already imported stay).
- Files are **copied** into the project folder, so the project still works if
  you move or delete the originals.
- Importing the same file twice is detected, and it is not added again.
- Select an asset to rename it, add **tags** (for example `forest, night`)
  or mark it as a **Favorite**.
- Use the search box and type filter to find assets.
- If an asset's file disappeared from the project folder, it shows a warning
  icon. Tick **Missing files** to list those, then use **Relocate…** to pick
  a replacement, or import the original file again.
- **Remove** deletes the copy inside the project. Your original file is not
  touched. If characters or scenes use the image, you are warned first.

## Settings

- **Theme:** Dark or Light.
- **Interface level:** Beginner hides technical details. Advanced shows
  memory use and file details (hash, paths).
- **Autosave every:** 1–60 minutes, or Off.
- **Default folder** and **New project video** used by New Project.
- **FFmpeg:** where `ffmpeg.exe` is. **Automatic** looks next to the
  application and in the `CF_FFMPEG` environment variable. The line below
  shows the version found. FFmpeg is needed for MP4 and GIF export and for
  OGG and video sound; the installed app has its own (in its `ffmpeg`
  folder). You can choose another FFmpeg here; the one that comes with the
  app uses Windows' own H.264 encoder only, so **Intel Quick Sync** is
  greyed out in the Production Studio unless your FFmpeg has it.
- **Voices:** the voice manager; see *Voices* below.
- **Speech recognition:** models and language; see *Speech recognition*
  below.
- **Online AI (Gemini):** optional, and off until you turn it on. Google's
  Gemini draws backgrounds, things and character pictures in seconds and
  suggests motions for verbs the app does not know. It **needs the
  internet**, **may cost money** on your Google account, and **sends the
  words of each request to Google** (Google's terms apply;
  its pictures carry Google's invisible SynthID mark). Get a key at
  aistudio.google.com/apikey, tick **Use Gemini online**, paste the key
  and click **Save Key**, then **Test**. The key is stored encrypted for
  your Windows user — never in a project, never shown again; **Forget
  Key** removes it. **Picture model** and **Text model** can be changed when
  Google renames its models (empty = the cheapest).
- **AI story writer:** the language models found (size, memory, licence),
  the one to use and the **Models** folder (default
  `D:\CartoonForge\StoryModels`). Put a GGUF chat model there, for example
  `Qwen3.5-4B-Q4_K_M.gguf` (about 3 GB; it needs about 4 GB of free
  memory), then click **Look Again**. A `model.json` (`name`, `licence`) or
  a LICENSE file beside it gives its licence; check it before you publish.

## Voices

Voices read dialogue aloud (text-to-speech). They run on this computer:
your text is never sent anywhere. **Settings → Voices** is the voice
manager:

- The table lists every voice with its language, kind, size on disk,
  roughly how much memory it needs and its **licence**. Check the licence
  before you publish a video made with a voice.
- **Try a voice:** select one, type something and click **Listen**.
- **Default voice** is used for the narrator and new lines; **Speaking
  speed** (50–200 %) applies to every voice made from now on.
- **Windows voices** come with Windows (e.g. Microsoft David, Zira, Mark).
  Add more languages in Windows Settings → Time & language → Speech, then
  click **Look Again**.
- **Voice models** are optional extra voices: each is a folder with
  `model.onnx` (a VITS voice) and `voice.json` (its name, language,
  licence and alphabet), put in the **Voice models** folder (default
  `D:\CartoonForge\Voices`). They run with **ONNX Runtime**
  (`onnxruntime.dll`, MIT licence), which is found next to the application
  or chosen under **ONNX Runtime**. A model is loaded the first time it
  speaks; the first line takes a few seconds.

Made voices are added to the Asset Library like recordings.

**Lip sync.** When a voice or a recording replaces a story line, the
speaker's mouth follows the sound: closed in pauses, a little, half or wide
open. The **sound of the voice** shapes the mouth too — open for "ah",
wide for "ee" and teeth for "s", round for "oh" and "oo", pressed lips for
a hum ("m", "n"), teeth on the lip for a soft "f" — in any language,
including Sinhala, and for recordings of your own voice. (Only when the
sound gives no shapes do the words of an English line decide.) For any other clip, select it in the Audio Studio, choose the
character under **Mouth of** and click **Lip Sync**.

**Timing.** When a story line (voice or recording) takes longer than the
storyboard planned, the rest of the scene — animation and sound — moves
later to make room, so everyone still acts in step and no one talks over
anyone. A line you add by hand with **Speak…** leaves the scene as it is.

## Speech recognition

Speech recognition writes down what is said in a sound clip (Audio Studio
→ **Transcribe**), so recordings get subtitles too. It uses
**whisper.cpp** (MIT licence) and runs on this computer: the sound is
never sent anywhere. **Settings → Speech recognition**:

- The table lists the models found, with language, size, memory and
  **licence**. Bigger models hear better but are slower.
- **Model** and **Language** (*Detect* guesses; choosing the language is
  faster and more accurate).
- **Models**: the folder with whisper models (default
  `D:\CartoonForge\Recognition`): ggml `.bin` files, or one folder per
  model holding `model.bin` and optionally `model.json` with its
  `name`, `language` and `licence`.
- **whisper.cpp**: the folder with `whisper.dll` and its ggml DLLs;
  **Automatic** looks in the `whisper` folder next to the application.

Transcribing shows a progress window with **Stop**. The first clip takes a
few seconds longer while the model loads. Always check the words: they
are a first draft.

## Privacy

CartoonForge Studio works completely offline. It collects no usage data and
never uploads your projects, stories or files. Voices, speech recognition
and the AI writer run on this computer too. The only exception is the
optional **Online AI (Gemini)**: when you turn it on and ask it to draw or
choose motions, the words of that one request (a description, a place, a
thing, or verbs and motion names) go to Google. Your pictures and projects
are not sent.

## Where things are stored

- Projects: wherever you created them (default `D:\CartoonForge\Projects`).
- Voice models: `D:\CartoonForge\Voices` (or the folder chosen in Settings).
- Speech recognition models: `D:\CartoonForge\Recognition` (or the folder
  chosen in Settings).
- Language models (AI writer): `D:\CartoonForge\StoryModels` (or the folder
  chosen in Settings).
- Settings: `%APPDATA%\CartoonForge\CartoonForge Studio.ini`.
- Log file (useful when reporting problems):
  `%LOCALAPPDATA%\CartoonForge\CartoonForge Studio\logs\cartoonforge.log`.
