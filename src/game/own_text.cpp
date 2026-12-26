#include "game/own_text.h"

#include "game/language.h"

#include <cstddef>
#include <iterator>
#include <string_view>

namespace
{
    constexpr size_t kTexts = static_cast<size_t>(OwnText::Id::count);

    struct Texts
    {
        std::string_view language;      // the game's code
        const wchar_t* texts[kTexts];
    };
    // The first is for every other language too.
    constexpr Texts kAll[] = {
        {"US", {L"Taking this out destroys the other items in the sockets!", L"This upgrade is lost when you take it out!"}},
        {"DE", {L"Beim Herausnehmen werden die anderen Gegenst\u00E4nde in den Fassungen zerst\u00F6rt!",
                   L"Diese Verbesserung geht beim Herausnehmen verloren!"}},
        {"FR", {L"Le retirer d\u00E9truit les autres objets sertis !", L"Cette am\u00E9lioration est perdue si vous la retirez !"}},
        {"SP", {L"\u00A1Al sacarlo se destruyen los dem\u00E1s objetos engarzados!", L"\u00A1Esta mejora se pierde al sacarla!"}},
        {"IT", {L"Rimuoverlo distrugge gli altri oggetti incastonati!", L"Questo potenziamento va perso se lo rimuovi!"}},
    };
}

const wchar_t* OwnText::get(Id id)
{
    const std::string_view language = Language::current();
    const Texts* texts = kAll;
    for (const Texts& t : kAll)
    {
        if (t.language == language)
        {
            texts = &t;
        }
    }
    return texts->texts[static_cast<size_t>(id)];
}
