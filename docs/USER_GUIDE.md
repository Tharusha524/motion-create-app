# CartoonForge Studio — User Guide

_Version 0.1.0. This early version covers projects, the Asset Library and
Settings. The other studios will arrive in later versions._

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

### Autosave and recovery

While you have unsaved changes, CartoonForge writes a recovery copy every
2 minutes. You can change the interval in Settings. The recovery copy never
replaces your own save.

If the app closes unexpectedly, opening the project again asks:
**Recover** restores the unsaved changes (then press Ctrl+S to keep them),
and **Discard** throws them away.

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
  touched.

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
