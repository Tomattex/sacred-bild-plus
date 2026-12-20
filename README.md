# SacredBild+

An "improved" and my own version of SacredBild with the objective of minimizing the "slop" and inserting QoL features.

And as expected, this is obviously AI assisted.

## New features
- Support for >60FPS in the menu.
- Stretched fullscreen mode at native resolution.
- DiscordRPC support.
- Menus and loading screens fill the whole screen (so no 4:3 bars).
- Skip intro & logo movies.
- Lobby server switcher in the multiplayer menu.
- Active effects next to the portrait, with time left and the name on hover.
- Right click the character name field to add colors and icons.
- Selection, copy and paste support for text boxes.
- Reworked launcher.
- Optional classic interface of Sacred before Underworld (gold HUD with green vines, the old main menu and loading screen).
- Portals make their sound again when used.
- Seconds left to regenerate over the combat arts and spells on the taskbar.
- A key or mouse button that casts the selected combat art or spell, like the right mouse button.
- Several games can run at once on one PC.
- Potion counts on the taskbar's potion buttons.
- Hero sets: switch between nine sets of pedestal heroes on the character screen.
- Network chat history: scroll back through the last 200 messages.
- The game settings the Options window leaves out, in the settings window.

## Optimizations
- Worlds load about 2 seconds faster.
- Entering and leaving network games is a little faster.
- The game starts and movies begin half a second sooner; saving freezes the game a second less.
- No more short freezes in network games when lots of loot or monsters appear.
- More FPS in big fights: spell effects and item sparkles drawn in batches, faster animation math.

## Fixes
- SMAA no longer washes out the image.
- Screenshots no longer make the animations jump.
- The game window no longer hangs as "not responding" at start.
- Damage numbers, gold and picked up item names no longer go missing in big fights.
- Sound effects no longer drop out with many monsters around.
- Multi-Hit and other area attacks also hit the creatures in the next sector.
- Cancel while connecting to the lobby really cancels.
- Network games no longer hang loading big worlds, and Sort Items no longer freezes them.
- The FPS limit no longer slows the game down below the limit.
- The mouse wheel zooms smoothly again after loading or saving.
- The arrow keys no longer move the camera while typing in the chat.
- At 1024x768 the controller, text box editing, the mouse wheel zoom and the lobby switcher work.
- Quest items go into the log book again after "The Riddle in the Desert", so the quests after it can be finished.
- Saving no longer crashes late in long games.
- Companions' click lines in every language, and the battle cries that never played.
- Above 60 fps monsters no longer wake from farther away, the survival bonus no longer runs slow and floating texts no longer fade early.
- A click in the backpack lands where the cursor is drawn, not where it was a move before.
- The combat master no longer swallows an item held on the cursor.
- The demon's vision in "Whispers in the Wind" always shows.
- Quitting after a fight no longer hangs or crashes.
- Loading a savegame keeps corpses down, effects, spell zones and their sounds.
- Two quests that drop from the same monster can both be finished; Whisky Supplier can be finished after Pure Water.
- Script teleports work on horseback, and the regions' kill counts are kept with the savegame.
- Snow stops again, and no rain sound in dungeons.
- Critical hits flash every time.
- Animated objects no longer show wrong pictures after weeks of Windows uptime.
- Hotkeys work on any keyboard layout.
- Sounds that never played now play, and the hero's remarks name the right thing.
- Claws and gloves show their whole damage.
- The volume sliders apply at once, and Cancel undoes them.
- The Collect button no longer stays pressed, and the quest book shows a quest's tenth line.
- Optional: an item's chance of open wounds wounds the enemy, as its text says.

## Install
Extract `SacredBild-v<version>.zip` from the [releases](https://github.com/Tomattex/sacred-bild-plus/releases) into the game folder (and `SacredGear-v<version>.zip` for Gear mods).

With the [Gear Mod Manager](https://github.com/kirides/sacred-mod-manager): add the source `https://raw.githubusercontent.com/Tomattex/sacred-bild-plus/main/mod-index.json` (Sources, Add) and remove `https://github.com/kirides/sacred-bild`, then install **Sacred-Bild+** and **Sacred Gear (Sacred-Bild+)** from the Plugins tab. Both sources offer Sacred Gear and the first one wins, so with kirides' source the mods get kirides' Gear. This Sacred Gear's version is the kirides Gear it is based on plus a revision (0.32.2.1).

## Credits
Big thanks to [kirides](https://github.com/kirides) for the original repo, otherwise this wouldn't have been possible.
