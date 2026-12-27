# Languages

The GOG builds ignore the game's `LANGUAGE` for text and speech (the text is built into the exe, the speech is
always `PAK\sound.pak`). SacredBild loads the language's own files when they are there, so one install runs every
language you have the files for.

Sacred takes its language from `LANGUAGE` in `settings.cfg`, one of `US DE FR SP IT PL HU JP VC RU CZ` in upper
case (anything else quietly means `DE`), or from the code in lower case on the command line (`sacred.exe de`).
Both GOG installs ship with `LANGUAGE : US`, whatever their language. SacredBild uses the language's files if they
are there, and otherwise what the build ships with:

- text: `scripts\<code>\global.res`, else the text built into the exe;
- speech: `PAK\sound.<code>.pak`, else `PAK\sound.pak`.

The settings window's **Language** page sets both: the texts (`LANGUAGE`) and the voices (`[Language] Speech` in
`SacredBild.ini`: empty = the texts' language, `own` = the game's own, or a code).

## Adding a language

On the Language page, pick the folder of another install (Sacred, Sacred Plus or Sacred Gold), or a translation you
downloaded: a folder, a `.zip`, `.7z` or `.rar`, a `global.res` or a `sound.pak`. Dropping it onto the window does the same.
SacredBild takes from it

- the texts, from `scripts\<code>\global.res` or the exe (BINARY resource 107), as `scripts\<code>\global.res`;
- the voices, from `PAK\sound.pak`, as `PAK\sound.<code>.pak`. The sounds they lack are added from the game's own, so that
  the first Sacred's 5,193 sounds become Gold's 6,598;
- the fonts that differ from the game's, as `scripts\<code>\font\*.ttf`.

It tells the language from the texts, not from the folder's name, as translations often come as `us` to replace the
English ones. A text file that was there before is kept as `global.res.sacredbild-backup`.

`import-language.ps1` does the same for two GOG installs from the command line, without the fonts and without filling up
the voices.

## What the game makes of it

- Texts the file lacks are the exe's own: the first Sacred has 20,480 of Gold's 23,123, the rest is mostly Underworld's.
  So are the few whose `%` arguments differ from the game's, which the game would print with the wrong values, and those the
  file marks as not written yet (`+++EMPTY+++`, 1,795 that Gold does have in the Spanish Sacred 1.8).
- The game writes in two typefaces, Carolingia (titles) and AntiquaSSK. If the texts often use letters one of them has no
  picture for, it is replaced (`src/game/language_fonts.cpp`) by the first that has them all: the language's own font, Gold's
  CyrillicChancellor for the titles, Palatino Linotype, Georgia or Times New Roman, in a size with lines as high.
- `SacredBild.log` names the files and fonts in use (lines with `Language:`).

The code also changes a few things in the game: keyboard input for `PL`, IME and line breaking for `JP` and `VC`,
no status text on the loading screen for `SP`. Savegames store it; loading one saved under another code only logs
the difference.

## The settings window

The settings window has its own texts: English in the code, and a table per language next to them (`src/ui/spanish.cpp`,
looked up by `Ui::tr` and `Ui::trf`). It takes Windows' language, or the one set on its Language page (`[Launcher] Language`),
which it takes and saves at once: the form is declared anew and goes on with the old one's values (`Ui::Form::restart`).

To add one: copy `spanish.cpp`, name its function and code in `src/ui/translate.cpp`, add it to `CMakeLists.txt`, to the list
on the Language page and to `LANGUAGES` in `tools/check_translations.py`. That script lists what is missing (`--missing`
prints it as entries to fill in), what the code no longer uses and entries whose `{}` differ.

The titles are drawn in the game's Carolingia, which lacks í, ó, ú and most letters beyond Western Europe's. If a title
needs one of those, all titles take the face of the other texts, so the Spanish titles do without them.
