# Configuration (`SacredBild.ini`)

Before the game starts, a settings window offers the settings below with tooltips, on nine pages: Display
(resolution, display mode, frame rate, camera, screenshots), Graphics (renderer, antialiasing, texture filtering, GPU
work, the DirectDraw files), Interface (UI size, mouse and controller, HUD layout `[UI.Layout]`), Game, Keys, Language, Network,
Help and Advanced (tuning and diagnostics; the controller's buttons are set in game). Game has the game's own settings that its
Options window leaves out, which live in its `Settings.cfg`: the potion buttons (`SHOWPOTIONS`), weapon and combat art
slots together (`COMBINE_SLOTS`), item names in their kind's color (`UNIQUE_COLOR`), heroes' names without Alt
(`SHOW_HEROINFO`), the low life warning (`WARNING_LEVEL`), screen shake (`SCREEN_QUAKE`), the message lines over the
world (`CHAT_LINES`, `CHAT_DELAY`, `CHAT_ALPHA`), new heroes' default skills (`DEFAULT_SKILLS`), the nights
(`NIGHT_DARKNESS`: 0 to 100, higher is brighter), the damage icons on the weapon slots (`TASKBAR_ICONS`), the panel of the
enemy under the cursor (`SHOW_ENEMYINFO`) and smooth letters (`FONTAA`). It is drawn like the game's menus, with the game's
own logo (`readme\Gold.jpg`) and typefaces (`font\CAROLING.TTF`, `font\ANTQS__.TTF`, used for the window only;
the title in type and Palatino Linotype where they are missing). Play saves the changed ones to `SacredBild.ini`
(the Game page's to `Settings.cfg`);
Exit quits. "Don't show this window again" sets `[Launcher] HideSettingsWindow=1`; holding Shift as the game starts
shows it anyway.

The Help page says what is wrong with the install (missing files, no right to write, Windows' compatibility mode, other DLLs
in the folder) and packs a report: the logs, the settings and the two newest dumps in a zip on the desktop, without the
network settings of `Settings.cfg`, and with the account, passwords, CD keys, the names of the Windows user and the PC,
`Hosts`, `Matchmaker` and IP addresses replaced (passwords and keys also in the dumps). The Network page's firewall button
reads the rules of Windows' firewall for `gameserver.exe` and the game; it changes none.

The Keys page changes the keys the game has fixed ones for (`[Keys]`). A click on a key waits for the new one, a key or the
mouse's middle or side buttons; if another action has it, the two swap. Esc leaves the old key, Backspace takes the game's
own, Delete none.

A controller works the window too: the D-pad or left stick moves between the settings (left and right change a list's
value; right from a page name goes into its page, left from a page's first column back to its name), A ticks a box,
presses a button, shows a page or opens a list, B closes an open list without changing it, LB and RB switch pages,
Start is Play. Text fields need the keyboard.

| Section | Key | Default | Meaning |
|---|---|---|---|
| Launcher | HideSettingsWindow | 0 | 1 = no settings window before the game starts; holding Shift as the game starts shows it anyway. |
| Launcher | Language | | The settings window's language: `EN`, `ES`, or empty for the one Windows is in. |
| Launcher | CheckUpdates | 1 | While the settings window shows, ask GitHub for the latest release of SacredBild+ and say so if it is newer: 0 = no, 1 = yes, 2 = test versions too. Nothing about you or the game is sent. |
| Launcher | LastVersion | | The version that ran last, written by SacredBild: the settings window opens on what is new when it is another one. |
| Display | Width, Height | 0 | Render resolution; 0 = desktop. 1024x768 = unpatched game. |
| Display | Mode | Borderless | `Borderless` = a frameless window over the whole monitor; a `Width` x `Height` other than the monitor's is stretched to it. `Fullscreen` = exclusive: the display switches to `Width` x `Height` (Direct3D 9 backend; a size that is no display mode falls back to `Borderless`). `Windowed` = a framed window whose client area is `Width` x `Height`. |
| Display | Resizable | 1 | A window with a frame can be resized and "maximized" (the largest window of the picture's proportions in the work area). The game keeps its resolution; the picture is stretched to the window. See [Display](Display.md#resizable-window). Only with `Mode=Windowed`, not in automation runs. |
| Display | SharpScaling | 1 | `Borderless` with a resolution below the monitor's: SacredBild enlarges the picture itself with crisp pixels (each a whole number of times, then down to the monitor's size). 0 = Windows does it and blurs them. `Backend=d3d9` only. |
| Display | (automation) | | With `-gear-auto` the `Width`, `Height` and `Mode` above are ignored: a framed 1600x900 window in the work area's bottom-right corner, `-gear-window=WxH[+X+Y]` changes it (see [Gear](Gear.md#automation)); `-gear-ui-scale=N` overrides `[UI] Scale` the same way. |
| Display | ClipCursor | 1 | Confine the mouse to the game window while it is in the foreground; hold Alt to move it out. |
| Display | SkipIntro | 1 | Don't play the logo movies at the start (`ASCARON.WMV`, `OEM.WMV`); the story movies still play. |
| Display | FpsLimit | 60 | Frame limit in game and in the menus; 0 = off. |
| Display | FpsLimitInactive | 20 | Frame limit while the game is in the background, in game and in the menus; 0 = off. |
| Display | VSync | 1 | Direct3D 9 backend: present on the display's refresh (flip model); 0 = right away, not limited by the refresh rate (blit model). |
| Display | MaxFrameLatency | 1 | Direct3D 9 backend: frames the CPU may queue ahead of the GPU. |
| Camera | Zoom | Smooth | `Smooth`: any zoom between `ZoomMin` and `ZoomMax`, easing slightly into the target (numpad + / -, the controller's zoom buttons, the mouse wheel and the right stick). `Steps`: one step of `ZoomSteps` per press or wheel notch. `Original`: the game's own three steps (0.5, 1, 2). |
| Camera | ZoomMin | 0.5 | Closest zoom (0.2 to 1); the view is this fraction of the screen, so 0.35 shows the hero 1.4 times larger than the original's closest. |
| Camera | ZoomMax | 2 | Farthest zoom (1 to 2.5); far views draw many more tiles. |
| Camera | ZoomSteps | 0.5, 0.75, 1, 1.5, 2 | The zooms of `Zoom=Steps`, separated by commas. |
| Camera | ZoomSpeed | 100 | Percent: how fast a held zoom key and a wheel notch change the zoom. |
| Camera | ZoomWheel | 1 | The mouse wheel (and the controller's right stick) zooms while the cursor is over the world, not over a window. |
| UI | Scale | 0 | UI scale; 0 = as large as fits the screen height, otherwise a factor (1 = native pixels), capped at that. |
| UI | ScaleMode | InGame | Where `Scale` applies: `InGame` = the in-game UI only; the menus, the full-screen windows in game (options, save/load, character export, map) and the loading screen are stretched over the whole screen (no black bars). `Full` = a fixed `Scale` applies to those too. |
| UI | LinearFilter | 1 | Bilinear filtering for the scaled UI instead of the game's point sampling. |
| UI | ArtTimers | 1 | In game, the seconds a combat art, spell or combo on the taskbar still needs to regenerate, over its slot (the game only greys the icon). |
| UI | ArtLevels | 1 | The level of each combat art on its picture in the inventory's Combat Arts page. |
| UI | LowHealthEdges | 1 | The edges of the view turn red while your health is below a quarter, the more the less is left. |
| UI | AimMarks | 1 | While a combat art or spell that goes to a place is ready on the right mouse button, a ring on the ground as wide as what it strikes, or where the hero ends (Phase Shift, Mongoose, Time Control). Red where the game would refuse it. |
| UI | PotionCounts | 1 | In game, how many potions of each kind the backpack holds, over the taskbar's potion buttons (shown with the game's option for them, `SHOWPOTIONS`; the game only greys a button whose kind is missing). |
| UI | EffectsBar | 1 | In game, the effects on the hero (combat arts and spells, also a party member's or a monster's, and poison) as the game's icons left of the portrait, with the time each has left and, under the cursor, its name and what it gives; also the effects on the companions beside their portraits, those on the enemy under the cursor over its panel, and the last ten seconds of summoned creatures over their heads (see [Display](Display.md#effects-bar)). |
| UI | QualityCells | 1 | The cells under an item in the backpack, the stash and the shops have the color of its quality: gray, blue (magic), yellow (rare), gold (unique), green (a set's). What the hero can't use stays red. 0 = all blue, as in the game. |
| UI | GroundItems | 1 | The cursor over an item on the ground shows its whole description. 0 = its name only, as in the game. |
| UI | MapValuables | 1 | The area map (Tab) marks the unique items (orange) and the parts of sets (green) on the ground, where the hero has been. |
| UI | MapCaves | 1 | The world map marks the caves whose mouth the hero has uncovered. |
| UI | MapUnexplored | 1 | The world map darkens the parts of the world where the hero has not been. |
| UI | FloatingDamage, FloatingMisses, FloatingHealing, FloatingGold, FloatingExperience | 1 | What floats up over the world: the damage numbers, "Miss" where a blow of the hero's or at him misses, the life he wins back (a potion, a spell, life leech; small gains together, once a second), the gold and the experience. 0 = not shown. |
| UI | FloatingSize | Normal | The letters of those texts: `Small`, `Normal` (the game's) or `Large`. |
| UI | DamageColors | 1 | The damage numbers over the enemies have the color of the damage's kind: yellow for physical, orange for fire, blue for magic, green for poison. A blow of several kinds shows each one's part in its color (`120+38`); a set's own damage has its number beside it, as in the game. Paler where the blow isn't the hero's (a companion's, another player's). 0 = all yellow, as in the game. |
| UI | EnemyDetails | 1 | The panel of the enemy under the cursor also shows its life and its resistances in numbers, and how often the hero hits it and it hits the hero (`83% / 35%`). 0 = the game's own. Needs the game's option for the panel, `SHOW_ENEMYINFO`. |
| UI | Classic | 0 | Sacred's own interface from before Underworld, which Sacred Gold still contains behind a check that is always off: the gold HUD with green vines, the windows' gold frames, the old main menu, character and options backgrounds, and the blue loading bar (Sacred's bitmaps, still in the exe). Sacred Gold's own switch takes a draft of Underworld's taskbar (`GUI_main_01..03_OLD`); SacredBild gives those images Sacred's (`_OLD2`) and the round frame of `GUI_main_10_OLD`, and undoes what Underworld changed outside the switch: the character screen's lights are Sacred's warm white and pale blue again (Underworld's are blue), its eight characters stand on the rocks of Sacred's cave (Underworld placed them on the stones of its own background) and the class choice's water no longer shows the painted reflection of the six old ones (`UI_UW_CHAR_REF` instead of `UI_CHAR_REF`), the save and load screen shows Sacred's throne room (`GUI_Option_2_*`) and the options screen its statue hall (`GUI_Option_bg1024`, a single 1024 x 1024 picture that Underworld's 12 tiles each show a part of). |
| UI | ClassicFolder | | With `Classic=1`: the folder of a Sacred 1.x install. Sacred Gold keeps no copy of two of its interface textures, `GUI_MAIN_15` (frames of the portrait and the dialogs) and `GUI_MAIN_ICONS` (small icons); SacredBild writes them to `SacredBild\Classic\` at start (with the pieces Gold added where Sacred's have none) and the game loads them there instead of from Texture.pak. Also the loading screen's picture: Sacred's `PAK\LOADING0.BMP` (the emblem on stone) and the others of the same name there; Gold's `Settings.cfg` names `LoadingUW00/01.BMP`, which the Steam version lacks, so its loading screen is black. Empty = Gold's. |
| UI | Anchor | 1 | In game, HUD windows placed by `[UI.Layout]`; 0 = all of the UI in the centered canvas. |
| UI.Layout | Taskbar, Chat | 2048,4096 | Where a window's 1024x768 layout goes: X,Y in 0..4096 of the room the screen leaves around it (0 = left/top edge, 2048 = centered, 4096 = right/bottom edge). |
| UI.Layout | Inventory | 0,4096 | |
| UI.Layout | Stats, Equipment, Minimap | 4096,0 | |
| UI.Layout | Portraits, Shops | 0,0 | Party portraits; blacksmith, merchant, combat art master, chest, cube and trade. |
| Render | TextureBudgetMB | 0 | Texture memory the game may keep loaded; 0 = the game's value, at least 256. |
| Render | Batch | 1 | Merge the world view's draw calls. |
| Render | BatchNoClip | 1 | Merged draws skip Direct3D 7's software clipping; the GPU clips. |
| Render | BatchVertexBuffer | 1 | Merged draws go through vertex buffers instead of user memory. |
| Render | BatchModels | 1 | 3D model draws go through the batcher too (vertex buffers, merged where possible). |
| Render | GpuSkinning | 1 | Characters and their shadows skinned (animated) in a vertex shader instead of by Granny on the CPU; `Backend=d3d9` only. |
| Render | ModelTextures | 1 | Characters and other 3D models drawn with textures of 32 bits a pixel, the steps between the game's 16 shades a color evened out, and with smaller sizes of them for models far away. A thread makes them while the model shows the game's own. `Backend=d3d9` only. |
| Render | SpellLights | 1 | The ground takes the color of the spells, glowing weapons and torches that shine on it, faint by day, strong at night and in dungeons. |
| Render | OffscreenPoses | 4 | Skeletons of characters not drawn in the last frames are posed every Nth frame (staggered) instead of every frame; one drawn after all is posed before it is drawn. 1 = every frame. Needs `GpuSkinning`. |
| Render | SMAA | Off | Antialiasing of the world view with [SMAA](https://github.com/iryoku/smaa) 1x before the interface is drawn (the interface stays sharp): `Off`, `Low`, `Medium`, `High` (SMAA's presets: more edges found, a little more GPU time). The game itself has no antialiasing; its `FSAA_FILTER` option only keeps sprite edges from bleeding and works as before. `Backend=d3d9` only, needs shader model 3. |
| Render | TextureFilter | Point | Texture filtering of the game world: `Point` is the game's own sampling (sharp, blocky when zoomed in), `Sharp` keeps the texels crisp and blends only across the edge between two texels, over about one screen pixel ("sharp bilinear", good for pixel-art-like sprites and tiles at high resolutions; `Backend=d3d9` with shader support, draws it cannot reproduce stay point sampled, see the log), `Bilinear` is smoother when zoomed in but can show faint seams or dark fringes where neighbouring images of a texture sheet or colour-keyed edges blend in. With `Sharp` or `Bilinear` SacredBild switches the game's `FSAA_FILTER` (sprite texture coordinates pulled in by a fraction of a texel) on, whatever `Settings.cfg` says, so sprite pieces don't show a grid of thin lines. The interface follows `[UI] LinearFilter`. |
| Render | GroundMesh | 1 | The ground's tiles and blend layers kept in vertex buffers per sector, built once as they come into view, and drawn by a vertex shader in a few draws per frame; the game no longer rebuilds and draws every tile each frame. `Backend=d3d9` only. |
| Render | BatchGround | 1 | The ground's quad batcher hands its textures and quads to the batcher in one call instead of three device calls per quad. |
| Render | BatchSprites | 1 | The sprite batcher (water tiles, objects) hands its texture and quads to the batcher in one call instead of two device calls per flush (nearly every sprite). The sparkles over items on the ground go to it in one call per texture instead of ~40 device calls per item. |
| Render | RecordIndex | 1 | Hash index (gtl::flat_hash_map) in front of the game's tile/object record caches. |
| Render | WarmFileCache | 1 | Read `PAK`, `World` and `mp3` once at startup in the background (low I/O priority, at most a quarter of the free memory, sound paks first), so the game's synchronous reads while playing come from Windows' file cache; a read from the idle SSD took ~8 ms on the render thread. |
| Render | MappedFiles | 1 | Files up to 64 MB that the game opens to read (`tiles.pak`, `mixed.pak`, `Items.pak`, ...) are mapped into memory, and its reads and seeks on them are answered from there instead of a system call each. Entering a world read `tiles.pak` and `mixed.pak` 512 bytes at a time with a seek before each read, over a million calls (~2 s with the files in Windows' cache). The texture, model and sound paks are larger and keep going to Windows. |
| Render | FastMath | 1 | Faster replacements for the game's x87 math helpers with the same results: `__ftol` (float to integer) with SSE3's `fisttp`; the teleporter's ripple without x87 `fsin`/`fcos`. |
| Render | GrannySimd | 1 | SSE2 versions of the hottest code in `granny.dll` (bone name search, bone transforms, skinning matrices), which is x87 only. Same results; helps with many animated creatures on screen. |
| Render | SoundLock | 1 | The sound system's lock as a user-mode lock (SRW lock) instead of a kernel mutex; the render thread takes it for every sound command, several per object and frame. |
| Render | AsyncAnimation | 1 | Advance Granny animations on a worker thread, overlapping the start of the frame. |
| Render | AnimationThreads | 0 | Threads that sample Granny's animation controls and pose its skeletons in the advance, split by skeleton; 0 = automatic (CPU cores - 2, at most 4), 1 = Granny's own walks on one thread. |
| Render | Atlas | 1 | Copy small textures into shared pages so more draws merge. |
| Render | AtlasPageSize | 8192 | Atlas page size in texels (clamped to the GPU limit, halved if the GPU refuses it). |
| Render | AtlasPages | 2 | Pages per texture format; the least recently used one is reused when full. |
| Render | AtlasMaxTextureSize | 512 | Larger textures are used directly. |
| Screenshot | Format | png | Print Screen and Ctrl+B save `Capture\shotNNNN.png`; `jpg` = JPEG (quality 95) instead. |
| Game | CastKey | | A key or mouse button that uses the selected combat art or spell at the cursor, as the right mouse button does (once for each press), by its name as in `[Keys]`. In game, while nobody types and no menu is open, the key does only this; elsewhere it is an ordinary key. Empty = none. |
| Game | HeroSet | 1 | The set of pedestal heroes (`Save\HeroNN.pax`, the heroes of LAN and Open Internet games, of a new campaign's Import and of the character export), chosen with the arrows on the character screens of those games and of a new campaign (where Import is enabled while the set has a hero). 1 = the game's own files; 2..9 = `Save\Sets\N`, where every hero file the game reads or writes goes instead while that set is chosen, so set 1 stays as it was. The character export in game shows the set but can't switch it (leaving a LAN game exports the hero again, into the set chosen then). Written by the game, not the settings window. |
| Game | OpenWounds | 0 | An item's "Chance of open wounds" wounds the foe its wearer strikes. The game sums the struck creature's own items' chance instead (a monster wears none), so the hero's items never wounded anything (also in the original game); the sets' chance of open wounds always counted the striker's pieces. Changes the balance: off by default. |
| Game | PauseInBackground | 1 | A single player game waits (the pause of the key P) while another window has the focus. The original game stopped drawing then and so stood still; SacredBild draws on in the background, and the world went on with it. 0 = it goes on. |
| Game | ValuableDrops | 1 | A chime as an enemy drops a unique item or a part of a set (the sound the game has for runes, higher and lower). |
| Game | SteadyMusic | 0 | 1 = the land's music plays on, at night too. 0 = as the game does: three minutes of music, then three of the land's own sounds (wind, birds), and only those at night. |
| Game | WalkOn | 1 | The hero finds the whole way to where the player clicked, up to 60 cells around him, by the game's own test of a step: around walls, up stairs and through closed doors, which he opens as a click on them does (not a locked or barred one; a rider opens none). With the button held too, where the straight way to the cursor is not clear. The same goes for somebody he attacks, by an art or a spell too, or talks to and for what he picks up. With no way there he goes to the nearest place he can reach. 0 = as the game does: it looks about 25 cells far, and where it finds no way the hero runs straight at the place and stops at the first wall. |
| Keys | *action* | the game's own | Another key for something the game has a fixed one for, e.g. `Inventory=Tab`. Actions: `Art1`..`Art5` (6 to 0), `Weapon1`..`Weapon5` (1 to 5), `Heal` (Space), `UndeadDeath` (Q), `Mentor` (W), `Antidote` (E), `Concentration` (R), `HealHirelings` (B), `StandStill` (Ctrl), `ShowItems` (Alt), `PickUpAll` (A), `Inventory` (I), `CombatArts` (F), `Combos` (C), `LogBook` (L), `WorldMap` (M), `Minimap` (Tab), `Options` (O), `SaveMenu` (S), `Help` (H), `Network` (N), `QuickSave` (F9), `QuickLoad` (F8), `Pause` (P), `ZoomIn` (NumAdd), `ZoomOut` (NumSubtract). Keys: a letter, a digit, `F1`..`F24`, `Space`, `Tab`, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`, `Left`, `Right`, `Up`, `Down`, `CapsLock`, `Num0`..`Num9`, `NumAdd`, `NumSubtract`, `NumMultiply`, `NumDivide`, `NumDecimal`, `MouseMiddle`, `Mouse4`, `Mouse5`, any other by its virtual key number (`0xBA`), or `None`. The game's own key then does nothing unless another action has it; Ctrl and Alt go on working. Only in game: menus and text fields keep the ordinary keys. The game's texts that name a key (`Inventory [I]`) name the new one. |
| Game | AreaSectors | 1 | The game's area collector (Multi-Hit, area attacks) always searches the eight neighbour sectors; the game only does when the spot is within 80 units of them, so areas next to a sector border missed creatures next door. |
| Language | Speech | | The voices: empty = the language of the texts (`LANGUAGE` in `Settings.cfg`), `own` = the game's own `PAK\sound.pak`, or a code (`US DE FR SP IT PL HU CZ RU JP VC`) for `PAK\sound.<code>.pak`. See [Languages](Languages.md). |
| Net | Relay | 1 | Hosted games: the gameserver announces on every adapter and answers `Hosts` subscriptions. |
| Net | Port | 2105 | Host side: UDP port of the relay, the UDP game connection and the matchmaker. |
| Net | Hosts | | Hosts whose games are listed even without broadcasts: IPv4 addresses or names, comma-separated, optional `:port`. |
| Net | NoDelay | 1 | Game connection without Nagle's algorithm in both data flow modes (the game: LAN only). |
| Net | JoinTimeout | 30 | Seconds a joining player has to send its first message to a gameserver Sacred started (the game: 5). |
| Net | Udp | 0 | Game connection over UDP when the other side has it on too (hosting: accept it); otherwise TCP. |
| Net | Prefer | IPv6 | Joining over UDP a host with IPv4 and IPv6 addresses: `IPv6` or `IPv4` is tried first, the other one as well after a second without an answer. |
| Net | Matchmaker | | Matchmaking server, name or address with optional `:port` (default 2107); empty = none. |
| Net | Publish | 1 | Hosting with a `Matchmaker`: the game is listed there. |
| Discord | RichPresence | 1 | Discord shows what the player does (menus, single player or online, hero name, class, level and difficulty, region); needs the Discord app on the same PC. |
| DDraw | Backend | d3d9 | `d3d9` = SacredBild's own Direct3D 9Ex backend; `chain` = the ddraw below. |
| DDraw | Chain | `SacredBild\DDrawCompat.dll` | `Backend=chain`: ddraw loaded behind SacredBild; empty = system ddraw. |
| DDraw | D3D9 | | `Backend=d3d9`: `d3d9.dll` to use (e.g. DXVK), relative to the game folder or absolute. Empty or not loadable: a `d3d9.dll` next to the exe, then Windows' own. |
| DDraw | MediaFoundation | 1 | Movies through Media Foundation; always on with `Backend=d3d9`, 0 = the game's own player with `Backend=chain`. |
| Debug | D3DStats | 0 | Frame statistics, hitches and texture memory in `SacredBild.log`, and the world view's time by pass (`passes:` lines). |
| Debug | Profiler | 0 | Sampling profiler; writes `SacredBild-profile.txt` every 15 s. |
| Debug | ProfilerIntervalUs | 500 | Sampling interval. |
| Debug | NetTrace | 0 | A timeline of connecting to the lobby or a gameserver in `SacredBild.log` (`NetTrace:` lines): each connection's connect, sends and receives (size, TinCat's message header) and close, for a minute after each connect the messages the game handles (type, size) and the flags it starts a joined game on, and the game's loops that wait 100 ms or more (Sleep). With `D3DStats` every hitch is logged, not only the first five. |
| Debug | UiTrace | 0 | Scroll Lock logs one UI frame's draws (`UiTrace:` lines: position, UI frame, calling game code) and popups set during the next 5 s. |
| Debug | CrashDump | 1 | Minidump next to the exe on a crash, and a small one (`SacredBild-freeze-*.dmp`) when no frame came for 30 seconds or the window answered nothing for 60: 0 = off, 1 = stacks and the memory they point to (small), 2 = all memory (for the game's globals; hundreds of MB). |
| Debug | SkinCheck | 0 | Compares Granny's CPU skinning of characters with per-vertex bone weights rebuilt from its meshes (`Skin check:` lines every 10 s): groundwork for skinning on the GPU. |
| Debug | AnimationCheck | 0 | With `AnimationThreads`: every 2 s the controls are sampled and the skeletons posed on one thread and on the threads from the same state and compared (`Animation threads:` lines); a difference keeps that walk on one thread. |
| Debug | MovieFallback | 0 | Movies always through the fallback (DirectShow into a system memory surface), as without the Media Engine. |

The controller's settings and bindings (`[Controller]`, `[Controller.Bindings]`) are in [Controller](Controller.md#settings).
