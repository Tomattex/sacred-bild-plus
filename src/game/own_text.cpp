#include "game/own_text.h"

#include "game/language.h"

#include <algorithm>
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
                   L"Quests until there is peace around here: %d of %d",
                   L"Miss",
                   L"On guard: your defense and your\nresistances are doubled",
                   L"A far stronger enemy struck you down and you lived.\nIt can happen once more. Unhurt in a town,\nyou get both chances back",
                   L"Twice a far stronger enemy struck you down and you lived.\nThe next deadly blow kills you. Unhurt in a town,\nyou get both chances back",
                   L"%s has died",
                   L"Your horse has reached level %d",
                   L"You lost %d gold",
                   L"You lost %d gold. You wake up in %s",
                   L"Works on enemies up to level",
                   L"Works on enemies up to level (no bosses)",
                   L"By day in the open, health every 4s",
                   L"Cures poison",
                   L"Ends when you change your form",
                   L"Magic damage",
                   L"Mouse wheel: see other levels",
                   L"Statue of power"}},
        {"DE", {L"Beim Herausnehmen werden die anderen Gegenst\u00E4nde in den Fassungen zerst\u00F6rt!",
                   L"Diese Verbesserung geht beim Herausnehmen verloren!",
                   L"Zum Reden ist ein Feind zu nah",
                   L"Dieses Portal habt Ihr noch nicht benutzt",
                   L"H\u00F6hle",
                   L"Eure Markierung auf der Karte",
                   L"Ein Feind, der f\u00FCr Euren Auftrag noch fehlt",
                   L"%d Schritte",
                   L"%d Schritte bis zum Ausgang",
                   L"Auftr\u00E4ge, bis hier Frieden herrscht: %d von %d",
                   L"Daneben",
                   L"In Deckung: Eure Verteidigung und Eure\nWiderst\u00E4nde sind verdoppelt",
                   L"Ein viel st\u00E4rkerer Feind hat Euch niedergestreckt, und Ihr lebt.\nDas geht noch einmal gut. Unverletzt in einem Ort\nbekommt Ihr beide Chancen zur\u00FCck",
                   L"Zweimal hat Euch ein viel st\u00E4rkerer Feind niedergestreckt, und Ihr lebt.\nDer n\u00E4chste t\u00F6dliche Schlag t\u00F6tet Euch. Unverletzt in einem Ort\nbekommt Ihr beide Chancen zur\u00FCck",
                   L"%s ist gestorben",
                   L"Euer Pferd hat Stufe %d erreicht",
                   L"Ihr habt %d Gold verloren",
                   L"Ihr habt %d Gold verloren. Ihr erwacht in %s",
                   L"Wirkt auf Feinde bis Stufe",
                   L"Wirkt auf Feinde bis Stufe (keine Bosse)",
                   L"Am Tag im Freien, Gesundheit alle 4s",
                   L"Heilt Vergiftungen",
                   L"Endet, wenn Ihr Eure Gestalt wechselt",
                   L"Magieschaden",
                   L"Mausrad: andere Stufen ansehen",
                   L"Statue der Macht"}},
        {"FR", {L"Le retirer d\u00E9truit les autres objets sertis !", L"Cette am\u00E9lioration est perdue si vous la retirez !",
                   L"Un ennemi est trop proche pour parler",
                   L"Vous n'avez pas encore utilis\u00E9 ce portail",
                   L"Grotte",
                   L"Votre marque sur la carte",
                   L"Un ennemi que votre qu\u00EAte r\u00E9clame encore",
                   L"%d pas",
                   L"%d pas jusqu'\u00E0 la sortie",
                   L"Qu\u00EAtes avant la paix dans les environs : %d sur %d",
                   L"Rat\u00E9",
                   L"En garde : votre d\u00E9fense et vos\nr\u00E9sistances sont doubl\u00E9es",
                   L"Un ennemi bien plus fort vous a terrass\u00E9 et vous avez surv\u00E9cu.\nCela peut arriver encore une fois. Indemne dans un village,\nvous retrouvez vos deux chances",
                   L"Un ennemi bien plus fort vous a terrass\u00E9 deux fois et vous avez surv\u00E9cu.\nLe prochain coup mortel vous tuera. Indemne dans un village,\nvous retrouvez vos deux chances",
                   L"%s est mort",
                   L"Votre cheval a atteint le niveau %d",
                   L"Vous avez perdu %d pi\u00E8ces d'or",
                   L"Vous avez perdu %d pi\u00E8ces d'or. Vous vous r\u00E9veillez \u00E0 %s",
                   L"Agit sur les ennemis jusqu'au niveau",
                   L"Agit sur les ennemis jusqu'au niveau (sauf les boss)",
                   L"De jour en plein air, vie toutes les 4s",
                   L"Gu\u00E9rit le poison",
                   L"Prend fin quand vous changez de forme",
                   L"D\u00E9g\u00E2ts magiques",
                   L"Molette : voir d'autres niveaux",
                   L"Statue de puissance"}},
        {"SP", {L"\u00A1Al sacarlo se destruyen los dem\u00E1s objetos engarzados!", L"\u00A1Esta mejora se pierde al sacarla!",
                   L"Hay un enemigo demasiado cerca para hablar",
                   L"Todav\u00EDa no usaste este portal",
                   L"Cueva",
                   L"Tu marca en el mapa",
                   L"Un enemigo que le falta a tu misi\u00F3n",
                   L"%d pasos",
                   L"%d pasos hasta la salida",
                   L"Misiones para que haya paz en esta zona: %d de %d",
                   L"Fallo",
                   L"En guardia: tu defensa y tus\nresistencias valen el doble",
                   L"Un enemigo mucho m\u00E1s fuerte te derrib\u00F3 y sobreviviste.\nPuede pasar una vez m\u00E1s. Sin heridas y en un pueblo\nrecuperas las dos oportunidades",
                   L"Dos veces te derrib\u00F3 un enemigo mucho m\u00E1s fuerte y sobreviviste.\nEl pr\u00F3ximo golpe mortal te mata. Sin heridas y en un pueblo\nrecuperas las dos oportunidades",
                   L"%s ha muerto",
                   L"Tu caballo lleg\u00F3 al nivel %d",
                   L"Perdiste %d de oro",
                   L"Perdiste %d de oro. Despiertas en %s",
                   L"Afecta a enemigos hasta el nivel",
                   L"Afecta a enemigos hasta el nivel (jefes no)",
                   L"De d\u00EDa al aire libre, vida cada 4s",
                   L"Cura el veneno",
                   L"Termina al cambiar de forma",
                   L"Da\u00F1o m\u00E1gico",
                   L"Rueda del rat\u00F3n: ver otros niveles",
                   L"Estatua de poder"}},
        {"IT", {L"Rimuoverlo distrugge gli altri oggetti incastonati!", L"Questo potenziamento va perso se lo rimuovi!",
                   L"Un nemico \u00E8 troppo vicino per parlare",
                   L"Non hai ancora usato questo portale",
                   L"Grotta",
                   L"Il tuo segno sulla mappa",
                   L"Un nemico che manca alla tua missione",
                   L"%d passi",
                   L"%d passi fino all'uscita",
                   L"Missioni per la pace in questa zona: %d su %d",
                   L"Mancato",
                   L"In guardia: la tua difesa e le tue\nresistenze sono raddoppiate",
                   L"Un nemico molto pi\u00F9 forte ti ha abbattuto e sei sopravvissuto.\nPu\u00F2 succedere ancora una volta. Illeso in un villaggio\nriottieni entrambe le possibilit\u00E0",
                   L"Un nemico molto pi\u00F9 forte ti ha abbattuto due volte e sei sopravvissuto.\nIl prossimo colpo mortale ti uccide. Illeso in un villaggio\nriottieni entrambe le possibilit\u00E0",
                   L"%s \u00E8 morto",
                   L"Il tuo cavallo ha raggiunto il livello %d",
                   L"Hai perso %d monete d'oro",
                   L"Hai perso %d monete d'oro. Ti risvegli a %s",
                   L"Agisce sui nemici fino al livello",
                   L"Agisce sui nemici fino al livello (non sui boss)",
                   L"Di giorno all'aperto, salute ogni 4s",
                   L"Cura il veleno",
                   L"Finisce quando cambi forma",
                   L"Danno magico",
                   L"Rotellina: vedi altri livelli",
                   L"Statua del potere"}},
    };

    struct Item
    {
        OwnText::Id id;
        const wchar_t* texts[5];
    };
    constexpr std::string_view kItemLanguages[] = {"US", "DE", "FR", "SP", "IT"};
    constexpr Item kItems[] = {
#include "game/own_text_items.inc"
    };
}

const wchar_t* OwnText::get(Id id)
{
    const std::string_view language = Language::current();
    if (id > Id::itemsBefore)
    {
        const auto found = std::find(std::begin(kItemLanguages), std::end(kItemLanguages), language);
        const size_t index = found == std::end(kItemLanguages) ? 0 : static_cast<size_t>(found - std::begin(kItemLanguages));
        const size_t row = static_cast<size_t>(id) - static_cast<size_t>(Id::itemsBefore) - 1;
        return row < std::size(kItems) ? kItems[row].texts[index] : L"";
    }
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
