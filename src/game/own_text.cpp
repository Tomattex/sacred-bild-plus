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
        {"US", {L"Taking this out destroys the other items in the sockets!", L"This upgrade is lost when you take it out!",
                   L"An enemy is too close to talk now",
                   L"You have not used this portal yet",
                   L"Cave",
                   L"Your mark on the map",
                   L"An enemy your quest still needs",
                   L"%d steps",
                   L"%d steps to the way out",
                   L"Quests until there is peace around here: %d of %d"}},
        {"DE", {L"Beim Herausnehmen werden die anderen Gegenst\u00E4nde in den Fassungen zerst\u00F6rt!",
                   L"Diese Verbesserung geht beim Herausnehmen verloren!",
                   L"Zum Reden ist ein Feind zu nah",
                   L"Dieses Portal habt Ihr noch nicht benutzt",
                   L"H\u00F6hle",
                   L"Eure Markierung auf der Karte",
                   L"Ein Feind, der f\u00FCr Euren Auftrag noch fehlt",
                   L"%d Schritte",
                   L"%d Schritte bis zum Ausgang",
                   L"Auftr\u00E4ge, bis hier Frieden herrscht: %d von %d"}},
        {"FR", {L"Le retirer d\u00E9truit les autres objets sertis !", L"Cette am\u00E9lioration est perdue si vous la retirez !",
                   L"Un ennemi est trop proche pour parler",
                   L"Vous n'avez pas encore utilis\u00E9 ce portail",
                   L"Grotte",
                   L"Votre marque sur la carte",
                   L"Un ennemi que votre qu\u00EAte r\u00E9clame encore",
                   L"%d pas",
                   L"%d pas jusqu'\u00E0 la sortie",
                   L"Qu\u00EAtes avant la paix dans les environs : %d sur %d"}},
        {"SP", {L"\u00A1Al sacarlo se destruyen los dem\u00E1s objetos engarzados!", L"\u00A1Esta mejora se pierde al sacarla!",
                   L"Hay un enemigo demasiado cerca para hablar",
                   L"Todav\u00EDa no usaste este portal",
                   L"Cueva",
                   L"Tu marca en el mapa",
                   L"Un enemigo que le falta a tu misi\u00F3n",
                   L"%d pasos",
                   L"%d pasos hasta la salida",
                   L"Misiones para que haya paz en esta zona: %d de %d"}},
        {"IT", {L"Rimuoverlo distrugge gli altri oggetti incastonati!", L"Questo potenziamento va perso se lo rimuovi!",
                   L"Un nemico \u00E8 troppo vicino per parlare",
                   L"Non hai ancora usato questo portale",
                   L"Grotta",
                   L"Il tuo segno sulla mappa",
                   L"Un nemico che manca alla tua missione",
                   L"%d passi",
                   L"%d passi fino all'uscita",
                   L"Missioni per la pace in questa zona: %d su %d"}},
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
