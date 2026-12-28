# Display, UI and input

What SacredBild changes about how Sacred looks and behaves on a modern system. The settings named here are in
[`SacredBild.ini`](Configuration.md).

## Any resolution

Default: the desktop resolution, instead of the hard-coded 1024x768.

- Back buffer at the target size, shown as `[Display] Mode` says:
  - `Borderless` (fullscreen windowed): a frameless window over the whole monitor; a target size other than the
    monitor's is stretched to it (DWM scales the presented frame, the cursor is converted as for a
    [resized window](#resizable-window)).
  - `Fullscreen`: exclusive; the display switches to the target size at the highest refresh rate it has. Direct3D
    manages the window (Alt+Tab minimizes it and brings the desktop's mode back). A size that is no display mode,
    or the chained ddraw, falls back to `Borderless`.
  - `Windowed`: a frame (caption and system menu: it can be moved and minimized) around a client area of the target
    size. Its close button is disabled so a stray click doesn't end the game (Alt+F4 still quits); it can be
    resized (`[Display] Resizable`, [see below](#resizable-window)).
- Automation runs (`-gear-auto`) always use a framed 1600x900 window at the work area's bottom-right, whatever the
  settings say; `-gear-window=WxH[+X+Y]` overrides ([Gear](Gear.md#automation)).
- World view: orthographic projection (including its depth range), visible area, culling and overhead-label layout
  scaled so the world keeps its original pixel density and simply shows more (including the 0.5x-2.0x zoom).
- World view centered on the screen (the game assumed a 512/384 screen center in 17 places).
- UI: the game's 1024x768 UI (menus, HUD, cursor) is drawn into a canvas: in game centered and scaled to fit the
  screen height (`[UI] Scale`, `LinearFilter`); the menus, the full-screen windows in game and the loading screen
  stretched over the whole screen, without black bars (`[UI] ScaleMode=Full`: the in-game canvas instead). The
  mouse is mapped into that canvas for the UI while world picking keeps physical screen coordinates.
- In game, the HUD windows are placed on the screen (`[UI] Anchor`, positions in `[UI.Layout]`); by default at the
  edges they had in the 1024x768 layout: taskbar and chat at the bottom, inventory bottom-left, minimap, character
  stats and equipment top-right, party portraits and the shop / chest / cube / trade windows top-left. Each keeps
  its own layout and runs in a shifted copy of the 1024x768 space (drawing, cursor, clicks, tooltips), so the
  game's code for it is unchanged; menus and full-screen windows (map, options, save) fill the screen. Tooltips and
  the item on the cursor use the whole screen, the help screen's texts (H key) stay next to the windows they
  explain, and the escape menu and message boxes dim the whole screen.
- Loading screen (GDI) drawn into a 1024x768 surface and stretched like the menus, splash centered; savegame
  thumbnails taken from the screen center.
- The cinematic letterbox bars run across the whole screen.
- Always a 32-bit display mode (`GFX32 : 0` in `Settings.cfg` is ignored).

## Resizable window

A window with a frame (not the borderless one) has a sizing border and a maximize button. The game keeps its
resolution and its back buffer: changing those while the game runs would mean releasing and recreating every
Direct3D 9 resource of the game, which its two presenting threads don't survive. So Windows stretches the presented
frame to the client area (the flip model's compositor, or Direct3D 9's own stretch with `VSync=0`), and SacredBild
only keeps that from distorting the picture and the mouse from missing it:

- The window keeps the aspect ratio of the game's resolution: dragging an edge or corner, snapping and
  programs' `SetWindowPos` calls all end at a client area of that ratio (within a pixel). The smallest window is a
  quarter of the resolution.
- "Maximize" (the button, a double click on the title bar, Alt+Space, dragging to the top edge) makes the largest
  such window that fits the monitor's work area, centered; maximizing again restores the size before. It is not
  Windows' maximized state, which would stretch the frame over the whole work area.
- The game reads and sets the cursor in screen pixels (`GetCursorPos`, `SetCursorPos`, also to keep it on its
  world spot while the view scrolls): both are converted between the window and the game's frame, so the UI, the
  world pick and the controller's cursor see the pixels of the frame. SacredBild's own code and the window itself
  keep the real coordinates (`ClipCursor`, the settings screens, whose ImGui is drawn in the back buffer and
  stretched with the frame).
- The back buffer, the UI canvas and anchors, SMAA and the texture filter work in the game's resolution and are
  not touched: to see more of the world, set `Width` / `Height`.

No game function is replaced for this: `GetCursorPos` is the game's import (wrapped the way Sacred Gear's
automation wraps it), `SetCursorPos` the one `Focus` already wraps, and the rest is the window procedure of the
main window that SacredBild already subclasses.

## Screenshots

Print Screen and Ctrl+B save the whole screen as `Capture\shotNNNN.png` (or `.jpg`, `[Screenshot] Format`), on a
worker thread; the game's own wrote the top-left 1024x768 as TGA + JPEG, sheared at other widths, and switched its
clocks to its video capture mode for that frame, which made the game time jump.

## Text fields

The game's text fields (savegame and character names, the chat line, the network screens) only appended: a typed
character went to the end and Backspace took the last one. They now edit like any text box:

- The caret moves with Left / Right, Home / End and a click; Ctrl+Left / Right jump by words.
- Shift with those keys, Ctrl+A, Shift+click and dragging the mouse select; the selection is highlighted.
- Delete and Backspace delete the selection or one character (Ctrl: a word); typing replaces the selection.
- Ctrl+C / Ctrl+X / Ctrl+V copy, cut and paste through the Windows clipboard (line breaks paste as spaces). Password
  fields don't copy.

The game's font has codes: `\cAARRGGBB` colours the text after it (hex ARGB), `\r` goes back to the field's colour,
`\gFFFFFFFFIIIIIIII` draws sprite `IIIIIIII` (hex) of the UI's sprite table in the line. A code is edited as one
character: the arrows step over it, Backspace and Delete take it whole. A right click into the character name field
(the character menu) opens a palette under it: twelve colours, the field's own colour (A) and sixteen of the game's
sprites (skulls, stars, gems, a crown...). A colour replaces colours instead of adding up: without a selection it
colours the whole name, with one it colours the selection (which stays selected, to try another) and the colour
after it comes back; A takes colours out the same way. A sprite goes in at the caret. The palette shows how much of
the field the name takes (amber once a sprite no longer fits) and dims what doesn't fit; it stays open for more, and
Esc, another right click or a click elsewhere closes it.

The field's own rules stay: its length limit, upper case, no dots or slashes in file names. The keys the game never
gave a text field (arrows, Home, End, Delete) reach it as characters of the Unicode private use area, so they arrive
in the same order as the typing and the controller's on-screen keyboard and Sacred Gear's Paste button type at the
caret too. The field's text is drawn by SacredBild while it has the focus (the part that fits, the selection, the
caret); the rest of the field is the game's.

## Effects bar

In game, a row of icons left of the hero's portrait shows what works on the hero: the combat arts and spells (its
own, a party member's, a monster's curse) and poison. Each has the game's own icon (an art's or spell's coloured
icon from the skill slots, the poison sign the game shows over its people) and the time it has left under it (`12s`,
`1:05`; none for a lasting one); the cursor over an icon shows its name and what it changes in a box under the row. A ninth effect starts
a second row. When a window opens where the row is (stats, a merchant, the network game's portraits), the row moves
to its left or below it, and it is hidden while there is no room or a full-screen window or the escape menu is open.
It is drawn in the minimap window's frame, so it follows `[UI] Scale` and `[UI.Layout] Minimap`. `[UI] EffectsBar=0`
(settings window: Interface, Show the effects on the hero beside the portrait) turns it off.

Two signs in the same frame tell what the game says nowhere. The shield shows while the hero is on guard, with Shift held in
a fight: his defense and his resistances are doubled (his clip, creature +0x64, is 0x35 to 0x41 then; ENG 0056B96A and
0056C6CF). The skull shows once a deadly blow of a far stronger enemy only struck him down: that happens twice (the bits 0x80
and 0x100 of +0x2B7; ENG 0056E3D5), the skull's eyes are red after the second time, and both chances come back while he is
unhurt in a settlement (00548071).

What harms the hero has a red rim and stands first, beside the portrait. Statues of power show the sign of the damage they
raise, and the zones on the ground (Circle of Fear, Ring of Ice, the Dark Elf's fog; the list at ENG 00AD2530) their art's icon
and seconds. Battle Rage and the vampire's thirst (the float +0x584 of the creature) and Call of Death (the value of effect 0x2E)
write what they have gathered on their icon.

The rows are drawn right before the game's popups (ENG 00758DC0, called at 00759540), so its tooltips lie over them.

The same option draws a smaller row beside each follower's portrait, as high as the hero's, one over the panel of the enemy under the cursor, and the
last ten seconds of the effects 0x1D (a raised body's or a spider's life) and 0x0E (turned to another side) over the creature.

The game keeps a creature's timed effects in a list (stats block +0x11A; 0x20-byte entries: kind, value, seconds
left, and the art or spell that gave them; its effect function ENG 00582D50 adds them). An art or spell adds one
entry per value it changes, all with its id and time, so the bar shows one icon per art or spell with the longest
time; poison (kinds 0x17 and 0x1E, the creature's poisoned flag) has no art behind it and gets the poison sign
(`SIM_POISON.TGA`) and the game's text "Poison". Four kinds use the source for a number that changes all the time and passes
through the ids of arts and spells, so it is not read for them: 0x16 (the vampire's form: milliseconds up to 2000), 0x1E and
0x26 (poison and burning: hundredths of the next point of damage) and 0x1F. The list is copied once per frame; the engine's own entries that
belong to neither (the rest of an art's effects, hit reactions) are left out.

## Input only in the foreground

The game polls keys and mouse buttons whether or not it has the focus, moves the cursor, and its low-level keyboard
hook swallowed the Windows keys, Alt+Tab and Alt+Esc system-wide. All of that now only happens while the game is in
the foreground (its cursor still follows the mouse over the window, so you see where a click will land), so typing
in another window doesn't move your character, and Alt+Tab / Alt+Esc work in game too (the Windows keys and
Ctrl+Esc stay blocked while it has the focus).

The mouse is confined to the game window while it is in the foreground (`[Display] ClipCursor`), e.g. a window on
one side of a 32:9 screen or a borderless game next to a second monitor; it is let go while the window is moved
(Alt+Space, Move) or a menu of it is open, and while Alt is held; it is only taken once the cursor is over the
window, so a click on the title bar still drags.

## Frames in the background and the frame limiter

The game stopped drawing when it lost the focus, which often left the main menu black. It now keeps drawing at
`[Display] FpsLimitInactive` frames per second.

The game's limiter (60 fps in game and in the menus) spun on `Sleep(0)` for the rest of every frame. SacredBild
sleeps on a high-resolution timer instead, at `[Display] FpsLimit` in game and in the menus alike.
