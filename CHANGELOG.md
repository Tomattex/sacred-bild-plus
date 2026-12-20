# Changelog

## Unreleased

### SacredBild

- The picture comes back up to 100 ms sooner after a movie and when the window returns to the front (also in the
  original game): the paused render loops looked for the end of the pause every 100 ms, now every 10 ms.
- The game starts half a second sooner, and a new campaign's intro begins half a second sooner (also in the original
  game): before each movie, the logos at the start too when they are left out, the game paused drawing and waited a
  fixed 500 ms for a frame in progress to end. It waits until the drawing threads have stopped now, a few ms when
  one runs.
- Saving holds the game still for about a second less (also in the original game): the savegame's parts and hero
  files were compressed at zlib's slowest level; zlib's default level takes a fifth of the time, for files about 1 %
  larger, which every version of the game reads.
- New option `[Game] OpenWounds` (off; settings window: Game): an item's "Chance of open wounds" wounds the foe its
  wearer strikes. The game counted the struck creature's own items instead, and a monster wears none, so the hero's
  items never wounded anything (also in the original game); the sets' chance of open wounds always worked.
- Animated objects keep their own pictures however long Windows has been running (also in the original game): a
  banner turned into a corpse for moments, lava cracks ran the other way, waterfalls and signs blinked or showed
  other things. The game picks such an object's frame from the milliseconds since Windows started, cut to a signed
  32-bit number, which is negative from 24.9 days of Windows running on (a shutdown with Fast Startup doesn't start
  the count again) for the next 24.9 days; the frames before the first one are other objects' sprites.
- The game's letter keys work on any keyboard layout (also in the original game): it took them from the letter the
  layout types, so on a Russian, Ukrainian or Greek layout the potions' Q W E R, the collect's A, the pause's P and
  the windows' keys (I, C, M...) did nothing until the input language was English. A letter key now counts as its
  US letter while nobody types; text typed into fields, the console and the chat stays as the layout types it. And
  the game's window has no input method (IME) any more in other languages than Japanese and Chinese, which handle it
  themselves: with the IME that Chinese, Japanese and Korean Windows have on, a key typed went into its composition
  instead of the game, and players lost the keys and the mouse until they switched to English.
- The effects bar looks like the game's HUD: its icons are round as the taskbar's, without the square behind them
  (the poison sign on a dark ball in a ring, as the potion buttons frame their bottles), the times are outlined as
  the art timers', and the name under the cursor is the game's own tooltip. It moves left of the level-up button
  (shown while points are unspent) instead of covering it.
- The settings window has a Game page with the game's own settings that its Options window leaves out (they were
  only in Settings.cfg): the potion buttons over the taskbar, weapon and combat art slots together, item names in the
  color of their kind, heroes' names without Alt, the low life warning's level, screen shake, the message lines over
  the world (how many, how long, half transparent) and new heroes' default skills.
- While a network game's chat line (or the console) is open, the message lines over the world show the latest
  messages again, also the ones that had faded, and the mouse wheel and Page Up / Page Down go back through the last
  200, drawn as the game draws its lines.
- Sets of pedestal heroes: the character screens of LAN and Open Internet games and of a new campaign (its class
  choice and Import) have "< Hero set N >" at the top, which switches between nine sets of the eight pedestals.
  Set 1 is the game's own Save\HeroNN.pax; set N is Save\Sets\N, where every hero file the game reads or writes
  (new heroes, imports, exports, leaving a LAN game) goes while it is chosen, so set 1 stays as it was, also for the
  game without SacredBild. The character export in game shows the set.
- No more freezes of about a quarter second in network games every thousand or so objects made (loot, monsters,
  also in the original game): the game asked the server for more object ids when fewer than 500 were left, and its
  frame waited for the reply while fewer than 500 were left, so every request stopped the game for a round trip to
  the server. They are asked for at 2000 now, and the reply comes while 1500 are left.
- Quest items go into the log book again after "The Riddle in the Desert" (also in the original game): its vase is
  kept without a key, and from then on the game's check for an item answered yes for any item, so the later ones
  were never added and their quests could not be finished (Whispers in the Wind, The Painting, Where is the
  Blacksmith?, Jacquaire's Revenge, The Book of Wisdom). An item a save already missed doesn't come back by itself.
- Saving no longer crashes late in a long game (also in the original game): the game puts a savegame together in
  memory, in a block of 8 MB that it swaps for a larger one, copying the save over, each time the save outgrows it
  (a usual save does twice), and it never checked that it got the block: with the game's 2 GB of addresses used up
  or in pieces, it wrote to nowhere. The savegame's addresses are set aside when the game starts now, and it grows
  there in place.
- Companions say their lines again when clicked in every language (also in the original game): the game told them
  apart by comparing their names with the German ones, so outside German some were always silent (Prince Valor and the
  novices in English; in Spanish also Shafeera and Baroness Vilya). A German name now also matches the same name in
  the language played.
- The hero's battle cries play from all the places that send them (also in the original game): two of the three named
  no creature, and the sound system looked for a voice on nothing.
- Above 60 frames a second (`[Display] FpsLimit`) the game plays as at 60, where the original stopped: the hero's
  look for the creatures around it, which wakes them, reached farther the faster the frames came (2625 units at 60,
  ~6000 to 8400 at 230 to 320 fps), and the texts floating over the world went in 1.3 to 2.5 s instead of 4.25 s.
  The survival counter (the survival bonus, the drop bonus of a kill) no longer drops each frame's fraction of a
  millisecond: it ran 4 % short at 60 fps (also in the original game) and 12 % at 230.
- A click in the backpack right after a quick move takes the item under the cursor (also in the original game): the
  backpack took a click where the cursor had been before its last move, so one quick move and a click picked from
  the cell the cursor had left; the item carried on the cursor and the cells it lights trailed the cursor by a move.
- The combat master no longer swallows the item on the cursor (also in the original game): a click on a rune slot of
  the rune exchange with an item that is no rune on the cursor put the slot's rune on the cursor and the item was
  gone, and so did a click on the combo page's symbol holding a combo. Such a click now does nothing.
- The demon's vision in "Whispers in the Wind" shows every time (also in the original game): the effect lived only
  where leftover memory said so, which on newer Windows is mostly not, so picking up the goldberries often showed
  nothing (in tests 4 times of 6; now 4 of 4).
- The taskbar's potion buttons show how many potions of their kind the backpack holds, at the button's bottom right
  (the game only greyed a button whose kind was gone). New setting `[UI] PotionCounts` (on; settings window:
  Interface); the buttons themselves are the game's option.
- Effects that follow a creature or a thing go on after loading a savegame (also in the original game): the
  savegame keeps which creature an effect belongs to but not the mark that tells it is still the same one, so the
  load ended such effects at once, a lit torch's flame among them (the torch stayed unlit), and arts' glows and hits
  on the hero. In tests 5 of a save's 92 effects went out at the load; now none.
- An F-key pressed again over its art on the inventory's combat arts page takes the key off for good (also in the
  original game): the label went but the hero kept the binding, so the key did nothing until the page was shown again
  and put the label back.
- A critical hit flashes its target red every time (also in the original game): a creature flashed at its first one
  alone, for the rest of its life, because the end of a flash took the creature's mark off under the wrong effect
  type. One flash still shows at a time; in a test where every hit was critical, 7 of 15 hits on the hero in 90 s
  flashed, where 1 of 24 did.
- Quitting after creatures had died no longer hangs or crashes on the way out (also in the original game): the end
  took Granny, the animation library, down after freeing the models, and the heap broke there. It is left to the
  process's end now. In tests, quitting after twelve ogres and trolls were killed broke 5 times of 12 before (2 hangs,
  3 crashes) and 0 of 9 now.
- Snow stops again (also in the original game): the game asked the rain's flag whether it snowed, so snow started
  anew at the end of each pause and never stopped. Rain, fog and snow last anywhere from their region's shortest to its
  longest time: the game's formula nearly always gave the shortest and now and then made a weather last for good.
- The rain is no longer heard in dungeons and at the lowest detail level, where none falls (also in the original
  game); a rain that is heard stops on entering a dungeon or turning the detail down.
- The quest book shows a quest's tenth line (also in the original game): the log keeps ten lines for a quest, the
  book's page wrote nine.
- Sounds the game has but never played are heard (also in the original game): the scripts and the code named them
  otherwise than the sounds are named, so the game found nothing to play. The hero's remarks at the places of the map
  (the first nine places of each class, and every one of the Wood Elf's), the companions' remarks there (Baroness
  Vilya, Wilbur, Shareefa, Prince Valor, Glubba; the hero answers once the companion has spoken), 13 quest
  voice-overs, two music cues of the main quest (the giant spider's fight, Khorad Nur) and Wilbur's first line when
  clicked.
- The taskbar's Collect button no longer stays pressed after a click the hero refuses, e.g. while fighting (also in
  the original game): only the hero's taking the order let the button up, so it stayed down and the next click only
  let it up and sent nothing. It comes up after each click now, and each click sends the order.
- The Dark Elf's, the Daemon's and the Vampiress's fixed weapons (their claws and the like) show their whole damage in
  the character window, over a creature under the cursor and in the kill statistics (also in the original game): the
  game showed half, as for two weapons, while their strikes deal it whole (a Dark Elf at her start showed 11-19 and
  struck for 23 to 25). What the strikes deal does not change.
- The options' volume sliders are heard at once (also in the original game): the mouse wheel, Page Up / Page Down and
  Home / End moved a slider and what OK saves, but the volume changed only while the left button was held on a slider,
  or at the next start. Cancel and Esc put back the volumes the window opened with (they kept a volume dragged there),
  and a held "-" or "+" moves at the pace of 60 frames a second (one step a frame before: 750 a second at 750 fps).
- The hero's remarks name the right thing (also in the original game): "my armour" / "my weapon" remarks about magic
  or poison went by the share of fire damage, so they came where fire had hurt and never where magic or poison came
  alone; the Gladiator, entering a land too weak for him, said one time in six that it was too strong (his first "too
  weak" line was never heard); and "this land is at peace" looked up the area, not its region, so it spoke of another
  land's peace or kept silent entering a pacified one.
- Two open quests whose items drop from the same kind of monster can both be finished (also in the original game):
  the game kept one quest drop per kind of monster, so the quest taken later took the drop over, and once its items
  were collected its end took the drop away: the earlier quest's item never dropped again (Stolen Iron Bars and
  Collect Orc Rings, Ornate Staff of Rituals and Books of Faith, Antidote and Special Flavor, A Brother in Need and
  New Potions, The Epidemic and Salvation of the Doomed). Each quest's drop is rolled on its own now. In tests with
  both orc quests open, 21 orcs dropped 13 rings and no iron bars; now 24 dropped 13 rings and 9 bars, and once the
  rings were collected the bars kept dropping (10 of 19 orcs).
- A script's change to a named object that the game has dropped meanwhile (a quest door's unlock) now waits for the
  object to be made again, as it does for one not made yet (also in the original game, the change went to the old
  object's id and was lost). OpenSacred gives this as why the catacomb gate of The Scroll of Mhic'Dar-Mon and the
  dungeon door of The Spider Monster of Moorbrook stay locked when the place was visited before the quest; the tests
  did not bring such a lock about.
- Whisky Supplier can be finished after Pure Water (also in the original game): once a whisky barrel of Pure Water was
  picked up, the scripts counted a whisky barrel lying anywhere as the hero's, so the barman bought one at every talk
  (1000 gold each time) and the quest never came to its end. An item counts now only where the hero holds it.
- Scripts that take the hero somewhere take a hero on horseback too (also in the original game): they moved the horse,
  which carries its rider, and where the horse can't go, into a cave or a dungeon, nothing moved while the script went
  on as if it had: riding onto H'Runga'zz's altar used the ritual up without taking the hero to the god. The hero gets
  off now and goes alone; the horse waits where it stood and stays the hero's.
- The regions' kill counts (the Tab map's "(7500/7500)" after a region's name) are kept with the savegame (also in
  the original game they started over at every start of the game, so a region's boss needed some 6500 kills in one
  sitting): saving writes them to Save\GAMEnn.kills beside the savegame and loading puts them back, with whether the
  boss was announced, so its quest never comes twice. A savegame without that file, or written over by the game
  without SacredBild, loads as before. Single player.
- Corpses lie on after loading a savegame as they lay before (also in the original game): the load played every
  corpse's dying clip again, so it stood up and fell once more, and a body vanishes 20 s after its death by the
  computer's clock, which the savegame didn't keep, so a load more than 20 s after the deaths (or after restarting
  the computer) made every body vanish at once. Savegames keep how long each body has lain now, and it lies the rest
  of its time (in tests wolves saved 6 s after their deaths vanished 14 s after a load half an hour later). Such a
  savegame loaded without SacredBild has its bodies vanish at once, as before.
- After loading a savegame, the moves under way when it was saved (a strike, a cast, a creature's fall) play at
  their own speed again (also in the original game): the load played each again too fast, 1.25 times for most, the
  game's speed and the move's own factor counted twice.
- The spells' zones on the ground last through a savegame (also in the original game): the Battle Mage's banishing
  circle, the ring of frost and the Dark Elf's fog trap act on the creatures stepping in through a list of zones that
  savegames didn't keep, so after a load their runes, icebergs or fog stood over a ground that did nothing. The
  zones and their seconds left go into a small file next to the savegame (Save\GAMEnn.PAK.zones) and come back with
  it.
- A spell's zone on the ground no longer loses 0.3 s each time a zone cast after it ends first (also in the original
  game: the countdown started over after removing a zone and took its step again off the zones it had already
  counted).
- Effects with a sound of their own sound again after loading a savegame (also in the original game): the load gave
  back a lit torch's flame, the holy light, a twister and the like, but only an effect's start plays its looping
  sound, which a load doesn't run, so they went on in silence. 23 kinds of effects play their loop once the load
  lets the sounds go again (the fire circle and one other kind can't tell whether they had one and stay silent).

### Sacred Gear

- A companion Seraphim's energy bolts start at the companion, not at the hero you play (upstream a7073e3).
- Mod screens (the Mods screen, F11) fit their frames in the main menu and over the options and the other screens
  the game stretches over a wide screen: their contents were drawn narrower and to the left, and jumped between that
  and the right size while the mouse moved over them, so clicks could land beside what was shown. Needs the
  SacredBild of the same release.
- Mod screens cover SacredBild's own additions to the game's screens (the lobby choice in the network menu, the hero
  sets, the effects bar, the version label), which were drawn over them. Needs the SacredBild of the same release.

## 0.5.0

### SacredBild

- New setting `[UI] Classic` (off by default; settings window: Interface): the interface of Sacred before
  Underworld, which Sacred Gold still contains behind a check that is always off: the gold HUD with green vines, the
  windows' gold frames, the old main menu with its stone portal and the old character and options backgrounds. Also
  what Underworld changed outside that check: the character screen's warm lights (Underworld's are blue), the save
  and load screen's throne room, the options screen's statue hall and the blue loading bar. With
  `[UI] ClassicFolder` set to a Sacred 1.x install, also the two interface textures Sacred Gold keeps no copy of (the
  frames of the portrait and the dialogs, the small icons) and the loading screen's picture, the emblem on stone
  (Sacred Gold's Settings.cfg names a picture the Steam version doesn't have, so its loading screen is black).
- Entering and leaving a network game ends sooner: the game checked every 100 ms whether the world was ready (or the
  connection gone), now every 10 ms (in a LAN test entering took ~215 ms instead of 302).
- New setting `[UI] ClassicMenu` (off by default; settings window: Interface, with the classic interface): the main
  menu as Sacred 1.x had it: "New Campaign" (the game's own text, in its language) instead of "Ancaria Campaign", no
  "Underworld Campaign", the rows where Sacred had them.
- Using a portal plays its sound again, as in Sacred before Underworld: Sacred Gold's portal handler logs a debug line
  where Sacred's told the sound system, so portals were silent.
- The arrow keys no longer move the view while the chat line or a text field has the keyboard (also in the original
  game): moving the caret in the chat sent the camera off. In a network game's chat line they move the caret too.
- Several games can run at once (more than one client on a PC): the game's "Sacred is already running" check lets a
  second one start. Its log is `SacredBild.2.log`.
- New setting `[UI] ArtTimers` (on by default; settings window: Interface): the seconds a combat art, spell or combo
  on the taskbar still needs to regenerate, over its slot (the game only greys the icon).
- At the game's own 1024x768 the controller, the text fields' editing (arrows, Home, End, Delete, the clipboard
  keys), the mouse wheel zoom, the lobby selector and the cast key work: SacredBild never took the game window there.
- The settings window comes to the front when it opens (it asked while still hidden, so it could open behind other
  windows); if Windows refuses, its task bar button flashes.
- New setting `[Game] CastKey` (none by default; settings window: Display, Game): a key or mouse button (a letter, a
  digit, F1..F12, Space, Tab, the middle or a side mouse button) that uses the selected combat art or spell where the
  cursor is, as the right mouse button does; held, it goes on. In game the key then does only this.

### Sacred Gear 0.10.0

- Sacred Gear is upstream's (kirides/sacred-bild) as of 2026-12-15, its 0.32: mods get custom NPCs with dialogs
  (`gear.npc`), merchants' stock (`gear.shop`), item sets (`gear.sets`), mod item types (`gear.inv.define_type`),
  ground zones and sentries (`gear.zones`), particle emitters and item effects (`gear.pfx.emitter`, `item_effect`),
  the game's script variables, quests and script calls (`gear.script`), their own game files merged into the game's
  (world objects and sectors, quests, scripts, `Creature.pak`, `Balance.bin`, add-on paks), creature effects, flags,
  gait and level, map markers, a game clock, an on-screen keyboard, DDS images, more of it in network games, and
  per-mod profiling (`SACREDGEAR_PROF`). The Mods screen types text settings with the on-screen keyboard.
- With SacredBild also pets (`creature:set_pet`: drawn larger, not targetable), model tints and textures
  (`set_tint`, `set_texture`), item type textures for the inventory icon (`gear.inv.set_type_texture`), and mod UI
  rectangles drawn in one call per batch.
- The MDK is no longer kept in the repository: `python tools/gen_gear_mdk.py` writes it to `out/mdk`.
- Sacred Gear runs in the game under any file name (a copy patched for large addresses, an HD launcher's copy such
  as pureHD's), not only `sacred.exe`; it refuses to load into third-party builds whose makers don't want it
  (SacredClosedNet.exe), told apart by their code, not their name.
- `gear.input` key remaps stay off while a network game's chat line is open (they only knew the console), so typing
  in the chat no longer presses remapped game keys.
- Mods cost less per frame: `gear.mp.active()` and `gear.ui.window(name)` no longer build every player or window,
  creature values are read without a table, events and key polls no longer copy their handler lists, and RmlUi
  windows answer their mouse regions in one table.

## 0.4.0

### SacredBild

- Loading a world (single player, or joining a network game) takes ~2 s less, and the game starts up to ~1 s faster:
  the game read its ground and object paks 512 bytes at a time with a seek before each read, over a million system
  calls per world; files up to 64 MB are now read from memory (new setting `[Render] MappedFiles`, on by default).
- `[Debug] NetTrace` logs a timeline of connecting to the lobby or a gameserver: each connection's sends and
  receives, the messages the game handles and the game's waits for replies; in game the floating texts over the
  world other than damage numbers.
- The floating texts over the world (damage numbers, gold, experience, the name of an item picked up) no longer
  go missing in big fights (also in the original game): the game has 32 of them, each shown for about 4 s, and
  dropped a new one while all were in use, which many hits a second on a group did within seconds (in a test 859
  of 1145 were dropped). A new one now takes the place of the oldest, which has mostly faded by then.
- The lobby server picked in the multiplayer menu is the one connected to: after one server was used, the next pick
  was ignored once, because the game's own note of the used server in Settings.cfg looked like a change made
  outside SacredBild and brought the previous server back.
- The mouse wheel zooms smoothly again after loading or saving: the game left the keyboard focus on the savegame
  window's name box, which counted as typing, so the wheel went to the game's own zoom (one jump per notch).
- Zoomed, no thin line of the ground (the snow under a cliff) shows past the edge of a building or cliff any more:
  the ground took only the whole units of the zoomed view's offset, while the game places those pieces with its
  fraction.
- New setting `[Render] GrannySimd` (on by default; settings window: Advanced): SSE2 versions of the animation
  library's hottest code (bone name search, bone transforms, skinning matrices), which is x87 only in granny.dll: each
  1.5 to 2.3 times as fast, with the same results (checked against the game's granny.dll: identical at the game's
  precision).
- GPU skinning does less work per character: each piece's bounds come from a packed list, its pending entry is
  looked up once, and a character notes its skeleton as drawn once per frame (upstream measured 16.6 -> 15.9 ms per
  frame with 300 creatures in town).
- The effects bar also shows the Potion of the Mentor and the Potion of Undead Death with the time they have left
  (the icons of the taskbar's potion buttons; the cursor over one shows its name).
- Cancel while connecting to the lobby (logging on, or back to it after leaving a game) cancels: the game showed
  "connection aborted" but went on logging in and opened the lobby anyway, to be left again with Back.
- Discord shows what you play under your name (new setting `[Discord] RichPresence`, on by default): the menu
  screen, or in game the hero's name, class and level, single player or the kind of network game with its players,
  the difficulty and the region, with the time since.

### Sacred Gear 0.9.0

- `gear.ui.texture_names()` lists the textures of the game's Texture.pak (the names `gear.ui.texture_image` takes).
- `creature:set_temporary()` and `gear.world.spawn(..., {temporary = true})`: creatures a mod makes for the moment are
  left out of savegames, with what they carry, so saves do not grow with them.
- `creature:set_model(type)` gives a creature (a companion too) another creature type's body and clips while it keeps
  its own stats, class and abilities; it walks and fights with clips its body has, shows only what it holds in its
  hands, and the portraits follow the model. `creature:model()` reads it back.

## 0.3.1

### SacredBild

- With `[Render] GpuSkinning` the sheen of buffs and spells on characters (stone skin, light shield and the other
  overlays) covers the whole model again, as in the original game, instead of showing in patches.
- Rain, fog and snow cover the whole screen when the window got its final size after the game started (a resized
  window, Wine).
- With `[UI] LinearFilter` the overview map (Tab) no longer shows thin lines along the edges of its squares at a
  scaled UI (e.g. 1080x1080).
- Sound effects no longer drop out with many monsters around: the game has 22 voices for them and threw a new
  effect away when all were busy (in a big fight up to half of them in a second); it now takes the voice that ends
  soonest.
  Looping sounds keep theirs.
- `[Display] FpsLimit` no longer slows the game down when it runs below the limit: every frame that took longer
  than the limit waited another whole frame period (at 240 a 15 ms frame ran at 52 instead of 67 fps, a 6 ms one
  at 98 instead of 166).
- Spell and hit effects and the sparkles of items on the ground are drawn in a few batches instead of one call per
  effect: in a fight with many effects or with loot around ~20-27 % more frames per second.
- `[Render] AnimationThreads` also poses the skeletons on several threads: with loot on the ground (every item has
  one) the frame no longer waits ~0.6 ms for the animation update, ~10 % more frames per second.
- The blue and red backgrounds of items in the inventory, chests and shops no longer vanish now and then (also in
  the original game: a draw before them could leave the alpha test on, which threw them away).
- The game no longer slows down after a few minutes of play near villages: once the ground tile cache was full, every
  newly visible tile searched all 32768 entries for the oldest one (~0.25 ms each); the oldest eighth now goes at once.
- Network games no longer hang loading a world with tens of thousands of objects (a savegame full of spawned
  creatures, a hero with many items): the client now reads the server's reply when it runs out of object ids.
- Zoomed out inside a building, the map's placeholder objects (white squares, e.g. five where Shaddar's Tower's roof
  is) show the building piece they stand for.
- Multi-Hit and other area attacks also hit the creatures in the next sector: the game searched a neighbouring
  sector only when the spot was within 80 units of it (new setting `[Game] AreaSectors`, on by default).
- Sacred ReBorn keeps the menu's 20 ms pause per frame: without it the menu crashed at about 40 % of the starts.
- SacredBild keeps its game hooks when Sacred Gear loads first (`SacredGear.asi` through a loader): it finds the
  zoom and text lookup functions, which Gear detours, through calls to them.
- A game build without the text loader that the game's language (`settings.cfg` LANGUAGE) is hooked at keeps every
  other game hook; only the text stays the exe's own there.
- `[Debug] Profiler` no longer crashes the game when a stack word points into an unmapped part of a module.
- Sort Items no longer freezes a network game for 5 s (or longer, clicking on): the game slept on every second
  click within 2 s, which a full backpack invites (nothing moves); such a click is now ignored.
- With loot on the ground, the sparkles over the items go to the batcher in one call per texture instead of ~40
  calls per item: ~4 % more frames per second with ~250 items.

### Sacred Gear 0.8.1

- A companion the player controls no longer fights back and flees on its own.
- Savegame pictures show the world, not a black, old or hero-select frame.
- A mod window that is hidden or no longer drawn lets go of the keyboard.
- The Paste button shows only over a text box that takes typing in an open window.
- `gear.version` and the log show the DLL's real version instead of 0.1.0.
- Realms work again next to SacredBild's lobby selector (Gear did not find the network menu's functions).
- A hit is no longer cut to 65,534 damage (also with no mod loaded); the limit is now 20,000,000, and a `damage`
  handler may return up to that.
- With Sacred ReBorn, the arrows and the buy button on the combo master's Runen page no longer crash the game.
- A mod loading a savegame from the menu after leaving a game is no longer refused as 'a save or load is pending'.
- `gear.game.load` and `gear.game.delete_save` report their real error instead of the slot number message.
- Mods never save or load a single player savegame in a network game (a LAN game counted as single player, a load
  from the menus was not checked); `gear.game.saves` marks network savegames (`network`), `load` refuses them.
- The Paste button no longer shows over a mod's screen (a modal one, a mod window on the box, a replaced window).
- An art or spell a mod teaches (`creature:learn`) is filed in its own cooldown group (arts and spells were
  swapped); heroes saved that way are put right when they load.
- Buttons inside a CSS-scaled box (`transform: scale`) take their clicks, and the pad's, where they are drawn.
- The lookup picker (`gear.lookup.pick`) stays inside its tooltip frame and no longer hides the frame's sides.
- Mod documents no longer lose their text for a frame when another document's font atlas is rebuilt (a released
  picture stays drawable for a few frames).
- Icon buttons (`ibtn`, `kit.ibtn`) sit centred in a flex row.
- `kit.page` gives the body the full width: a kit window without a width sizes itself instead of shrinking away.
- A controlled companion's pickups land in its backpack after control changed with the inventory window open (they
  vanished into the cursor's hand).
- Companions come back after loading a savegame written while a companion was played.
- Party heroes share the played hero's respawn point: a fallen party no longer comes back where a companion joined.
- Party companions' kills (and their minions') count for the region boss and the kill statistics and fire
  `kill.recorded`.
- A Soul Catcher no longer takes the corpses of party members, so a fallen companion can still be revived.
- A party Daemon that is not the played hero flies with Soaring Daemon (it stood and walked on the ground).
- Only the main hero's death resets the Survival Bonus, not a companion's.
- A fallen companion stays at 0 health until it is revived (a level gained while dying made it look alive, and the
  game removed it with all it carried).
- Companions (and the main hero while a companion is played) keep their gear when a heavy blow knocks them down.

## 0.3.0

### SacredBild

- The multiplayer menu shows the lobby server for Closed and Open Internet and switches between servers (arrows, or a
  list to pick, add `host[:port]` and remove); the list is kept in `SacredBild-lobbies.txt`, first filled from
  `Settings.cfg` and a `servers.json` in the game folder, and the game saves the choice in `Settings.cfg`.
- In game, a row of icons left of the hero's portrait shows the effects on the hero: combat arts and spells (also a
  party member's or a monster's) and poison, each with the game's icon and the time it has left; the cursor over an
  icon shows its name. It moves aside when a window opens there; `[UI] EffectsBar=0` turns it off.
- The settings window before the game starts looks like the game's menus: dark stone, the page names in a column in
  the game's uncial (the shown one over the portal's red glow), the page in a steel frame, buttons as plaques with
  glowing orbs, under the Sacred Gold logo. Logo and typefaces come from the game's own files (`readme\Gold.jpg`,
  `font\CAROLING.TTF`, `font\ANTQS__.TTF`). Its settings are regrouped on five pages: Display, Graphics, Interface,
  Network, Advanced; the HUD layout is on the Interface page.
- The menus use the same frame limit as the game (`[Display] FpsLimit`). `FpsLimitMenu` is removed; an old ini's
  value is ignored.
- The menus, the full-screen windows in game (options, save/load, map) and the loading screen are stretched to the
  full resolution instead of a centered 4:3 area with black bars. `[UI] ScaleMode=Full` with a fixed `Scale` keeps
  the in-game UI size for them.
- `[Display] Mode` (settings window: Display mode) replaces `Borderless`: `Borderless` (fullscreen windowed, the
  default) covers the whole monitor and stretches a lower resolution to it, `Fullscreen` switches the display to the
  chosen resolution (exclusive), `Windowed` is a window with a title bar. The old `Borderless` key is ignored.
- The water in the main menu and the character selection moves at the same speed at any frame rate (it sped up
  with the frame limit).
- A screenshot (Print Screen, Ctrl+B) no longer makes the animations and effects jump: the game switched its clocks
  to its video capture mode for the captured frame.
- `[Render] SMAA` no longer washes out the whole picture: after its first frame in game everything, the menus
  included, was drawn too bright (an sRGB state it set stayed on).
- Text fields (savegame and character names, chat, network screens) edit like a normal text box: a movable caret
  (arrows, Home / End, click, Ctrl for words), selection (Shift, Ctrl+A, mouse drag), Delete, and Ctrl+C / X / V
  with the Windows clipboard.
- The menus show "SacredBild+" under the game's version in the bottom right corner, in a gold gradient that runs
  across it.
- The character name field has a palette on right click: colours and some of the game's sprites go into the name as
  the font's codes (`\c` colour, `\g` sprite). A colour replaces the name's colour (or the selection's) instead of
  adding codes; the palette shows the length used and dims what no longer fits. Text fields edit these codes as one
  character.
- `[Display] SkipIntro` (on by default; settings window: Display): the Ascaron and publisher logo movies at the
  start are not played. The story movies still are.
- The game window no longer stays "not responding" for good when it starts behind another window (without the logo
  movies, whose skipping click brought it to the front, it mostly did): the game waited for the foreground without
  end and answered nothing meanwhile. It now tries for half a second and goes on; a click brings it to the front.
