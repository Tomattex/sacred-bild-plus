# SacredBild+

SacredBild+ is my own version of [SacredBild](https://github.com/kirides/sacred-bild), kirides' modern renderer and
patch for Sacred Gold. It keeps the same base, cuts down the "slop" and focuses on what makes the game nicer to play,
like quality-of-life features, bug fixes and better performance.

It's AI-assisted, as you'd expect.

## New features
- Support for more than 60 FPS in the menus.
- Stretched fullscreen mode at native resolution.
- Discord Rich Presence.
- Menus and loading screens fill the whole screen (no 4:3 black bars).
- Option to skip the intro and logo movies.
- Lobby server switcher in the multiplayer menu.
- Active effects next to your portrait and your companions', with their time left and, on hover, what they give; those on the
  enemy you point at over its panel, and the last seconds of the creatures you summoned over their heads.
- Right-click the character name field to add colors and icons.
- Text boxes support selection, copy and paste.
- Reworked launcher, in English and Spanish.
- The launcher checks your install, packs a report for bug reports and tells you about new versions.
- Your own choice of keys for everything the game has fixed keys for.
- A choice of the game's language, with the texts and the voices each in their own. You can add languages from another
  install of Sacred or from a translation.
- Optional classic interface of Sacred 1.8 (pre-Underworld).
- Portals make their sound again when used.
- Cooldown timers (seconds left) on the taskbar's combat arts and spells.
- Optional key or mouse button that casts the selected combat art or spell, like the right mouse button.
- Several game clients can run at once on the same PC.
- Potion counts on the taskbar's potion buttons, and potions that aren't wasted: one for each key press, and the size that fits
  your wound.
- A button to sort the stash, cells in the color of each item's quality, new items highlighted, and the whole description of an
  item before you pick it up.
- Items tell what their bonuses really give your hero, what the rare ones do (hold Alt), and what is in their sockets.
- The character window tells what each attribute does and what one more point gives, and the set's tooltip shows what the missing
  pieces would add.
- A companion's portrait shows their name, their level and what they carry. Summoned creatures have a portrait too, and an arrow
  points to a companion who stayed behind.
- Shift and a click put an item on the blacksmith's table.
- The list of saves shows each hero's class, level, difficulty and region with a sharp picture and the hero in 3D with their
  equipment, and the questions name the save.
- The world map marks the caves you have found, darkens the land you have not explored, tells what its signs mean, moves
  with the arrow keys and keeps your own mark in the savegame.
- The overview map shows the names of towns and how many quests bring peace to the area.
- The compass tells what it points at and how far away it is, the date and hour in the game, and when it is night.
- Damage numbers in the color of each kind of damage, "Miss" for blows that miss, and the life you win back in green. You
  choose what floats over the world and its size.
- The enemy you point at shows its life and resistances in numbers, and how often you hit each other.
- The cursor becomes a casting hand while your spell is ready, and the sword or bow goes dark when it can't reach the enemy.
- Your hero finds the whole way to where you clicked or to the enemy you attack, around walls and through closed doors, which
  he opens.
- Rings on the ground show how far a spell reaches and where a teleport or leap ends, dots on a combo's slot which step runs, and
  the combat master how long a combo takes to regenerate.
- The combat arts show their levels in the inventory and, by the mouse wheel, what they do at higher ones; their descriptions tell
  the damage with your weapon and no longer leave out or misstate what an art does.
- More than a dozen errors of the combat arts are corrected, from the bow's Attack to the Ring of Ice.
- Lines on the screen for a companion's death, your horse's new level and the gold a death cost you.
- Optional music without pauses, at night too.
- Sounds for failed quests, new objectives, counted kills, runes you read and doors that stay shut.
- Up to nine sets of characters (hero sets), switched on the character selection screen.
- Scroll back through the last 200 messages of the network chat and see when each one came.
- Combat art runes show the art's level and regeneration time after reading them.
- The blacksmith warns you when taking an item out of a socket destroys the others.
- A single player game can pause while you use another window.
- The launcher has a Game page with the game settings that the in-game Options menu doesn't show, and a Fights page.
- Works with more Sacred executables, including `SacredClosedNet.exe` (Closed Net on the community lobby servers).

## Optimizations
- Worlds load about 2 seconds faster.
- Entering and leaving network games is a little faster.
- The game starts, and movies begin, half a second sooner; saving pauses the game about a second less.
- No more short freezes in network games when lots of loot or monsters appear.
- Higher FPS in big fights (spell effects and item sparkles are drawn in batches, faster animation math).

## Fixes
- SMAA no longer washes out the image.
- Taking a screenshot no longer makes animations jump.
- The game window no longer shows "Not responding" at startup.
- Damage numbers, gold and picked-up item names no longer go missing in big fights.
- Sound effects no longer drop out with many monsters around.
- Multi-Hit and other area attacks also hit creatures in the neighboring map sector.
- Cancel while connecting to the lobby actually cancels.
- If the lobby server doesn't answer a login (for example, because you're banned), a note says so instead of
  "Connecting..." forever.
- The multiplayer menu warns when `Gameserver.cfg` uses the lobby's port as the game port, which keeps anyone from
  joining your games.
- Network games no longer hang while loading big worlds, and Sort Items no longer freezes them.
- The FPS limiter no longer drops the frame rate below the limit.
- The mouse wheel zooms smoothly again after loading or saving.
- The arrow keys no longer move the camera while typing in the chat.
- The controller, text box editing, mouse wheel zoom and the lobby switcher also work at 1024x768.
- An unknown `Sacred.exe` no longer crashes at the intro; it runs without SacredBild's changes.
- Quest items are added to the quest log again after "The Riddle in the Desert", so the quests after it can be
  finished. Savegames that already lost such an item get it back when loaded.
- Saving no longer crashes the game late in long playthroughs.
- Companions say their click lines in every language, and battle cries that never played now play.
- Above 60 FPS, monsters no longer notice you from farther away, the survival bonus no longer runs slow, and floating
  texts no longer fade early.
- Clicks in the inventory land where the cursor is drawn, not where it was one move earlier.
- The Combat Master no longer loses an item held on the cursor.
- The demon's vision in the quest "Whispers in the Wind" always appears.
- The game no longer hangs or crashes when you quit after a fight.
- Loading a savegame keeps corpses on the ground and restores active effects, spell zones and their sounds.
- Two quests whose items drop from the same monster can both be finished; "Whisky Supplier" can be finished after
  "Pure Water".
- Quest teleports work on horseback, and each region's kill count is saved with the savegame.
- Adelina and Anya offer to join you again once their region is at peace, which Underworld broke.
- Doors and chests stay in their proper place after you load and save several times.
- Your hero no longer ignores clicks on an enemy made during a strike, or a quick double click that you hold.
- The cursor stays on the enemy you attack when the game's option for that is on.
- The world no longer shows thin lines at the edges of tiles or shimmers while you walk with the camera zoomed.
- Your hero no longer gets stuck after a Combat Jump or Stomping Jump.
- Six quests no longer get stuck: the dying soldier in the desert, the scroll of Mhic'Dar-Mon, the Spider Monster of
  Moorbrook, Remembrance, the Magical Thistle and Panem et Circenses.
- Quests no longer reward you with runes of another class.
- The quest log tells lost quests from completed ones, and the farmer Thomas in Underworld and Jacquaire in Braverock
  appear, so their quests can be played.
- Two statues of power and two chests that did nothing now work.
- Thieves and brigands no longer turn friendly after the great battles.
- Five or more followers no longer crash the game or silence the low health alarm.
- Items in a blacksmith's sockets are no longer lost when you take another one out.
- The blacksmith fills the socket you choose, not the first free one.
- The blacksmith's prices with Forge Lore and the tooltips of four combat arts tell the right numbers.
- Trees no longer cover your hero in a fight.
- Above 60 FPS, footprints stay for their full time and the ghosts of the Dwarf's War Cry have the right size.
- The world map shows the portals of Underworld that you have visited.
- In a cave, the compass points at the exit instead of through the rock.
- A click on a portal takes your hero into it at every zoom.
- The diary opens on the quest you are following.
- The music goes down while somebody speaks, and every fight and every chapter of the story ends with its fanfare.
- Footsteps match the feet, creatures make their own noises, and spells make them cry out.
- Enemies keep their wounds when you leave, the undead don't vanish, and saving doesn't bring new enemies.
- You aim with your own skills on horseback, and damage paid with your health reaches the enemy.
- Casters no longer tremble on the spot, and riders and flying enemies move as they should.
- The sound of water comes from the right side, and the Wood Elf walks with a woman's footsteps.
- Lava no longer shows colored streaks, and walking over a bridge no longer makes ripples in the water below it.
- The game shows the accented letters of every language.
- The Will-o'-the-Wisps in the Dryad Forest no longer turn invisible.
- The overview map and the world map's preview no longer show gaps, bright lines or a dim diamond where the world ends.
- The Dwarf's and the Daemon's portraits in the log book no longer have hard edges.
- Snow stops again, and rain is no longer heard in dungeons.
- Rain really falls, with rings on the water and thunderstorms, stays outside of houses and is as dense on a large screen.
- Dusk is golden, dawn is rosy, and lamps give a warm, flickering light.
- Items show in the water, light moves on its ground, and footprints show both feet, hooves and sizes.
- Movies follow the volume and wait in the background, and screenshots leave out the cursor.
- Damaged saves are not loaded, a save that fails is told, and Windows gets its settings back after a crash.
- The view's edges turn red when your health is low, and the right button held down repeats your combat art.
- Spells, glowing weapons and torches in a hand light the ground in their color, water and lava flow evenly, and characters have clean textures at any zoom.
- Critical hits flash every time.
- Animated objects no longer show wrong frames after weeks of Windows uptime.
- The glow of a corpse that vanishes shows on the corpse, not on your hero or companions.
- Hotkeys work on any keyboard layout.
- Sounds that never played now play, and the hero's remarks about armor, weapons and regions are correct.
- Dozens of recorded voices that the game never used can be heard, among them the Dwarf's and the Daemon's comments on
  places, hired companions, taverns, bosses and the last fights.
- Misspelt names and words in the English texts are corrected.
- Claws and gloves show their full damage.
- Volume sliders apply immediately, and Cancel reverts them.
- The Collect button no longer stays pressed, and the quest log shows a quest's tenth line.
- An optional setting makes "Chance of open wounds" on an item actually cause open wounds, as its description says.

## Install
Extract `SacredBild-v<version>.zip` from the [releases](https://github.com/Tomattex/sacred-bild-plus/releases) into
the game folder. For Gear mods, also extract `SacredGear-v<version>.zip`.

To install through the [Gear Mod Manager](https://github.com/kirides/sacred-mod-manager), add the source
`https://raw.githubusercontent.com/Tomattex/sacred-bild-plus/main/mod-index.json` (Sources, Add) and remove
`https://github.com/kirides/sacred-bild`, then install **Sacred-Bild+** and **Sacred Gear (Sacred-Bild+)** from the
Plugins tab. Both sources offer Sacred Gear and the manager takes it from the first one, so while kirides' source is
listed, the mods get kirides' Gear. This Sacred Gear's version is the kirides Gear version it is based on plus a
revision number (for example 0.32.2.1).

## Credits
Big thanks to [kirides](https://github.com/kirides) for the original repo, otherwise this wouldn't have been possible.
