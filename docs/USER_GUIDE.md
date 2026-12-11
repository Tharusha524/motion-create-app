# CartoonForge Studio — User Guide

_Version 0.2.0. This version covers projects, the Character Studio, the
Asset Library and Settings. The other studios will arrive in later
versions._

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
work for character edits and project properties. The menu shows what will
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

## Asset Library

Use it to bring your own pictures and sounds into a project.

- **Import Files…**, or drag files from File Explorer onto the page.
  Supported: PNG, JPG, BMP, GIF, SVG, WAV, MP3, OGG, FLAC, MP4, MOV, WEBM
  and MKV.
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
  touched. If characters use the image, you are warned first.

## Settings

- **Theme:** Dark or Light.
- **Interface level:** Beginner hides technical details. Advanced shows
  memory use and file details (hash, paths).
- **Autosave every:** 1–60 minutes, or Off.
- **Default folder** and **New project video** used by New Project.

## Privacy

CartoonForge Studio works completely offline. It collects no usage data and
never uploads your projects, stories or files.

## Where things are stored

- Projects: wherever you created them (default `D:\CartoonForge\Projects`).
- Settings: `%APPDATA%\CartoonForge\CartoonForge Studio.ini`.
- Log file (useful when reporting problems):
  `%LOCALAPPDATA%\CartoonForge\CartoonForge Studio\logs\cartoonforge.log`.
