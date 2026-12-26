#pragma once

// The letters of the game's language. Sacred writes everything in two typefaces from its font folder, Carolingia (menus,
// titles) and AntiquaSSK (the rest). Gold's Carolingia has no Spanish, French or Italian accents beyond a few, and neither
// has the Polish, Czech, Hungarian or Cyrillic letters: they came out blank. If the texts use letters a typeface lacks, the
// game gets another one that has them: the language's own (scripts\<code>\font\*.ttf), Gold's CyrillicChancellor or a serif
// of Windows, as high as the one it stands for.
namespace LanguageFonts
{
    void install();
}
