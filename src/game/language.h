#pragma once
#include <string>
#include <string_view>

// Text and speech in the game's language (settings.cfg LANGUAGE, or the code in lower case on the command line).
// The GOG builds ignore it for both: their text is built into the exe and the speech is always PAK\sound.pak.
// SacredBild loads scripts\<code>\global.res and PAK\sound.<code>.pak instead when they are there. Texts the file lacks
// (one of Sacred 1.x has none of Underworld's) are the exe's own. [Language] Speech takes another language's voices.
namespace Language
{
    // Hooks the text and sound file loading; call inside a Patch transaction.
    void install();

    // The game's text for a key ("UI_CFG_AUTOSAVE"), as the game looks it up (0x672740): the id is a hash of the key
    // in upper case. Empty before the text is loaded or for an unknown key.
    std::wstring text(const char* key);
    // The game's language code ("US", "DE", "SP", ...), empty before it is known.
    std::string_view current();
    // The letters beyond ASCII that the language's text file uses, once it is loaded; empty with the exe's own text.
    std::wstring letters();
    // The text of an id of global.res.
    std::wstring text(uint32_t id);
}
