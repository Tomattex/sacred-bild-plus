#include "ui/translate.h"

#include <span>

// The settings window in Spanish. The keys are the texts as they stand in the code; tools/check_translations.py finds what
// is missing. The words for things in the game are those of Sacred's own Spanish version.
namespace Ui
{
    std::span<const Translation> spanish()
    {
        static constexpr Translation kSpanish[] = {
            {L"Desktop ({} x {})", L"Escritorio ({} x {})"},
            {L"{} x {} (original)", L"{} x {} (original)"},
            {L"{} % (original)", L"{} % (original)"},
            {L"{} (the game's own)", L"{} (el propio del juego)"},
            {L"That is this game's own folder. Pick another install of Sacred, or the files of a translation.",
                L"Esa es la carpeta de este mismo juego. Elige otra instalaci\u00F3n de Sacred o los archivos de una "
                L"traducci\u00F3n."},
            {L"Add the texts found in\n{}\nas {}?", L"\u00BFAgregar los textos que hay en\n{}\ncomo {}?"},
            {L"Add the voices found in\n{}\nas {}?", L"\u00BFAgregar las voces que hay en\n{}\ncomo {}?"},
            {L"Add the texts and voices found in\n{}\nas {}?",
                L"\u00BFAgregar los textos y las voces que hay en\n{}\ncomo {}?"},
            {L"The files don't say which language they are: they are taken for the one chosen in the list.",
                L"Los archivos no dicen de qu\u00E9 idioma son: se toman por el que est\u00E1 elegido en la lista."},
            {L"The voices take up to 500 MB and a minute.", L"Las voces ocupan hasta 500 MB y tardan un minuto."},
            {L"The folder of another install of Sacred, or of a translation",
                L"La carpeta de otra instalaci\u00F3n de Sacred o de una traducci\u00F3n"},
            {L"Files of a language", L"Archivos de un idioma"},
            {L"All files", L"Todos los archivos"},
            {L"{}: Windows' firewall is off, it blocks nothing.",
                L"{}: el firewall de Windows est\u00E1 apagado, no bloquea nada."},
            {L"{}: Windows' firewall lets others reach it.",
                L"{}: el firewall de Windows deja que otros lleguen a \u00E9l."},
            {L"{}: Windows' firewall BLOCKS it. Others can't join the games you host.",
                L"{}: el firewall de Windows lo BLOQUEA. Otros no pueden entrar en las partidas que creas."},
            {L"{}: Windows' firewall has no rule for it yet. Windows asks when you host the first time: allow it.",
                L"{}: el firewall de Windows todav\u00EDa no tiene una regla para \u00E9l. Windows pregunta la primera "
                L"vez que creas una partida: perm\u00EDtelo."},
            {L"{}: Windows doesn't say what its firewall does.", L"{}: Windows no dice qu\u00E9 hace su firewall."},
            {L"To allow a program: Windows Security, Firewall, Allow an app through the firewall, and check it for "
                 L"private and public networks.",
                L"Para permitir un programa: Seguridad de Windows, Firewall, Permitir una aplicaci\u00F3n a trav\u00E9s "
                L"del firewall, y m\u00E1rcalo para redes privadas y p\u00FAblicas."},
            {L"Another firewall, a router or your provider can still be in the way: those can't be asked.",
                L"Otro firewall, un router o tu proveedor tambi\u00E9n pueden estar en el medio: a esos no se les puede "
                L"preguntar."},
            {L"The report couldn't be written to {}.", L"No se pudo escribir el informe en {}."},
            {L"The report is on your desktop:\n{}\n\nIt was sent to nobody. Have a look into it before you give it to "
                 L"anyone: the account, passwords, CD keys, names and addresses are taken out of the texts, but a crash "
                 L"dump holds a piece of the game's memory.",
                L"El informe est\u00E1 en tu escritorio:\n{}\n\nNo se le envi\u00F3 a nadie. M\u00EDralo antes de "
                L"d\u00E1rselo a alguien: la cuenta, las contrase\u00F1as, las claves de CD, los nombres y las "
                L"direcciones est\u00E1n borrados de los textos, pero un volcado de un cierre contiene un pedazo de la "
                L"memoria del juego."},
            {L"Help", L"Ayuda"},
            {L"This install", L"El juego instalado"},
            {L"Something is wrong", L"Algo anda mal"},
            {L"A report packs the logs, your settings and the newest crash dumps into one file on your desktop, for a "
                 L"bug report. Your account, passwords, CD keys, names and addresses are taken out, and nothing is sent.",
                L"Un informe junta los registros, tus opciones y los \u00FAltimos volcados de cierres en un archivo en tu "
                L"escritorio, para avisar de un error. Se borran tu cuenta, las contrase\u00F1as, las claves de CD, los "
                L"nombres y las direcciones, y no se env\u00EDa nada."},
            {L"Pack a report...", L"Crear un informe..."},
            {L"Known problems...", L"Problemas conocidos..."},
            {L"Opens the page of SacredBild+ in the browser, where you can also report a new one.",
                L"Abre la p\u00E1gina de SacredBild+ en el navegador, donde tambi\u00E9n puedes avisar de uno nuevo."},
            {L"New versions", L"Versiones nuevas"},
            {L"Asks GitHub for the latest release of SacredBild+. Nothing about you or the game is sent.",
                L"Le pregunta a GitHub cu\u00E1l es la \u00FAltima versi\u00F3n de SacredBild+. No se env\u00EDa nada "
                L"sobre ti ni sobre el juego."},
            {L"SacredBild+ {} is out. You have {}.", L"Sali\u00F3 SacredBild+ {}. Tienes la {}."},
            {L"Look for a new version when this window opens:",
                L"Buscar una versi\u00F3n nueva al abrir esta ventana:"},
            {L"No",
                L"No"},
            {L"Yes",
                L"S\u00ED"},
            {L"Yes, test versions too",
                L"S\u00ED, tambi\u00E9n las de prueba"},
            {L"SacredBild+ {} is out, a test version. You have {}.",
                L"Sali\u00F3 SacredBild+ {}, una versi\u00F3n de prueba. Tienes la {}."},
            {L"What is new",
                L"Novedades"},
            {L"Quests and maps",
                L"Misiones y mapas"},
            {L"The farmer Thomas gives you his lost quest in Underworld, and many voices the game never played can be heard.",
                L"El granjero Thomas te da su misi\u00F3n perdida en Underworld, y se oyen muchas voces que el juego nunca reproduc\u00EDa."},
            {L"The maps name towns and caves, and the compass tells what it points at.",
                L"Los mapas nombran pueblos y cuevas, y la br\u00FAjula dice qu\u00E9 se\u00F1ala."},
            {L"The numbers over your enemies have the color of the damage, and their panel shows their life and how often you hit them.",
                L"Los n\u00FAmeros sobre tus enemigos tienen el color del da\u00F1o, y su panel muestra su vida y cada cu\u00E1nto les aciertas."},
            {L"Your hero finds the way around walls and through doors. With low health the view's edges turn red.",
                L"Tu h\u00E9roe encuentra el camino alrededor de los muros y por las puertas. Con poca vida, los bordes de la vista se ponen rojos."},
            {L"The descriptions of the combat arts tell the truth, and their pictures show their level.",
                L"Las descripciones de las artes de combate dicen la verdad, y sus dibujos muestran su nivel."},
            {L"Items and savegames",
                L"Objetos y partidas"},
            {L"The stash can be sorted, new items are highlighted, and sets tell what their parts give.",
                L"El cofre se puede ordenar, los objetos nuevos se resaltan y los conjuntos dicen qu\u00E9 dan sus partes."},
            {L"Each savegame shows its hero and a picture. A damaged one is not loaded.",
                L"Cada partida muestra su h\u00E9roe y una imagen. Una da\u00F1ada no se carga."},
            {L"Rain, snow and storms look new, spells color the ground, and water and lava flow evenly.",
                L"La lluvia, la nieve y las tormentas son nuevas, los hechizos ti\u00F1en el suelo, y el agua y la lava fluyen parejo."},
            {L"Everything that changed...",
                L"Todo lo que cambi\u00F3..."},
            {L"Smooth textures on characters",
                L"Texturas suaves en los personajes"},
            {L"Skin and cloth without the bands of the game's 16 shades a color, and no flickering of their details from far away.",
                L"Piel y ropa sin las franjas de los 16 tonos por color del juego, y sin detalles que titilan de lejos."},
            {L"Spells and weapons light the ground",
                L"Hechizos y armas iluminan el suelo"},
            {L"Fire makes the ground around it orange, poison green; glowing weapons and torches light it too. By day it is faint, "
                L"at night and in dungeons strong.",
                L"El fuego pone naranja el suelo de alrededor, y el veneno, verde; las armas con brillo y las antorchas tambi\u00E9n lo iluminan. "
                L"De d\u00EDa se nota poco; de noche y en las mazmorras, mucho."},
            {L"You have changed settings. Do you want to keep the changes?",
                L"Cambiaste opciones. \u00BFQuieres guardar los cambios?"},
            {L"Crisp picture at a smaller resolution",
                L"Imagen n\u00EDtida con una resoluci\u00F3n menor"},
            {L"Fullscreen windowed at a resolution below the screen's: the picture is enlarged with crisp pixels. Without this Windows does it and blurs them.",
                L"Ventana a pantalla completa con una resoluci\u00F3n menor que la de la pantalla: la imagen se agranda con p\u00EDxeles n\u00EDtidos. Sin esto lo hace Windows y los desenfoca."},
            {L"What is new, and download...", L"Qu\u00E9 trae, y descargarla..."},
            {L"Display", L"Pantalla"},
            {L"Screen", L"Pantalla"},
            {L"Resolution:", L"Resoluci\u00F3n:"},
            {L"The resolution the game renders at. Desktop = the screen's resolution. 1024 x 768 runs the original "
                 L"game without patches.",
                L"La resoluci\u00F3n con la que dibuja el juego. Escritorio = la resoluci\u00F3n de la pantalla. 1024 x "
                L"768 ejecuta el juego original sin cambios."},
            {L"Display mode:", L"Modo de pantalla:"},
            {L"Fullscreen", L"Pantalla completa"},
            {L"Windowed", L"En ventana"},
            {L"Fullscreen windowed: a window without a frame over the whole screen; another resolution than the "
                 L"screen's is stretched to it.\nFullscreen: the screen switches to the chosen resolution (needs the "
                 L"SacredBild (Direct3D 9) renderer).\nWindowed: a window with a title bar, its inside at the chosen "
                 L"resolution.",
                L"Ventana a pantalla completa: una ventana sin marco sobre toda la pantalla; si la resoluci\u00F3n es "
                L"otra que la de la pantalla, se estira.\nPantalla completa: la pantalla cambia a la resoluci\u00F3n "
                L"elegida (necesita el renderizador SacredBild (Direct3D 9)).\nEn ventana: una ventana con barra de "
                L"t\u00EDtulo, con la resoluci\u00F3n elegida por dentro."},
            {L"Resizable window", L"Ventana ajustable"},
            {L"A window with a frame can be resized and maximized. The game keeps its resolution: the picture is "
                 L"stretched to the window, which keeps the picture's proportions.",
                L"Una ventana con marco se puede agrandar y maximizar. El juego mantiene su resoluci\u00F3n: la imagen se "
                L"estira a la ventana, que conserva sus proporciones."},
            {L"Skip the logo movies at the start", L"Saltar los videos de logos del comienzo"},
            {L"Start without the Ascaron and publisher logo movies. The story movies (the intro of a new game, the "
                 L"acts) still play.",
                L"Empieza sin los videos con los logos de Ascaron y de la distribuidora. Los videos de la historia (la "
                L"introducci\u00F3n de una partida nueva y los actos) se ven igual."},
            {L"Frame rate", L"Cuadros por segundo"},
            {L"Frame limit:", L"L\u00EDmite:"},
            {L"60 fps (original, display refresh)", L"60 fps (original, como la pantalla)"},
            {L"60 fps (original)", L"60 fps (original)"},
            {L"{} fps (display refresh)", L"{} fps (como la pantalla)"},
            {L"The frame limit in game and in the menus (the game uses 60), e.g. 144 for a 144 Hz display.",
                L"El l\u00EDmite de cuadros por segundo en la partida y en los men\u00FAs (el juego usa 60), por ejemplo "
                L"144 para una pantalla de 144 Hz."},
            {L"In the background:", L"En segundo plano:"},
            {L"Frame limit while the game is in the background (another window has the focus), in game and in the "
                 L"menus.",
                L"L\u00EDmite de cuadros por segundo mientras el juego est\u00E1 en segundo plano (otra ventana est\u00E1 "
                L"delante), en la partida y en los men\u00FAs."},
            {L"Wait for the display's refresh (VSync)", L"Esperar a la pantalla (VSync)"},
            {L"Show each frame on the display's refresh (no tearing). Off: show frames right away. Needs the "
                 L"SacredBild (Direct3D 9) renderer.",
                L"Muestra cada cuadro cuando la pantalla se actualiza, sin cortes en la imagen. Desactivado: muestra los "
                L"cuadros enseguida. Necesita el renderizador SacredBild (Direct3D 9)."},
            {L"Camera", L"C\u00E1mara"},
            {L"Zoom:", L"Zoom:"},
            {L"Steps", L"Por pasos"},
            {L"Original (3 steps)", L"Original (3 pasos)"},
            {L"Smooth: any zoom between the limits, with a slight easing; numpad + / -, the controller's zoom buttons "
                 L"and the mouse wheel (the right stick) zoom.\nSteps: one step per press, from the list in the ini "
                 L"([Camera] ZoomSteps).\nOriginal: the game's own three steps.",
                L"Suave: cualquier zoom entre los l\u00EDmites, con una transici\u00F3n; lo cambian + y - del teclado "
                L"num\u00E9rico, los botones de zoom del mando y la rueda del rat\u00F3n (el stick derecho).\nPor pasos: "
                L"un paso por pulsaci\u00F3n, de la lista del ini ([Camera] ZoomSteps).\nOriginal: los tres pasos del "
                L"juego."},
            {L"Closest zoom:", L"Zoom m\u00E1s cercano:"},
            {L"How close the camera may come. The original game stops at 50 %; the hero is twice the size there at "
                 L"most. Closer shows fewer tiles at a larger size (it is sharpest at 100 %).",
                L"Hasta d\u00F3nde se puede acercar la c\u00E1mara. El juego original para en 50 %; ah\u00ED el "
                L"h\u00E9roe se ve como mucho el doble de grande. M\u00E1s cerca se ve menos terreno y m\u00E1s grande "
                L"(lo m\u00E1s n\u00EDtido es 100 %)."},
            {L"Farthest zoom:", L"Zoom m\u00E1s lejano:"},
            {L"How far the camera may go back. The original game's limit is 200 %; far views draw many more tiles.",
                L"Hasta d\u00F3nde se puede alejar la c\u00E1mara. El l\u00EDmite del juego original es 200 %; de lejos "
                L"hay mucho m\u00E1s terreno que dibujar."},
            {L"Zoom with the mouse wheel", L"Zoom con la rueda del rat\u00F3n"},
            {L"The mouse wheel (the controller's right stick) zooms while the cursor is over the world, not over a "
                 L"window.",
                L"La rueda del rat\u00F3n (el stick derecho del mando) cambia el zoom mientras el cursor est\u00E1 sobre "
                L"el mundo, no sobre una ventana."},
            {L"Screenshots", L"Capturas de pantalla"},
            {L"Format:", L"Formato:"},
            {L"JPEG (smaller)", L"JPEG (m\u00E1s chico)"},
            {L"Print Screen and Ctrl+B save the whole screen as Capture\\shotNNNN.png (or .jpg) in the game folder.",
                L"Impr Pant y Ctrl+B guardan toda la pantalla como Capture\\shotNNNN.png (o .jpg) en la carpeta del juego."},
            {L"Game", L"Juego"},
            {L"Area attacks reach into the next sector", L"Los ataques de \u00E1rea llegan al sector de al lado"},
            {L"The game's area collector (Multi-Hit, area attacks) searches a neighbouring sector only when the spot "
                 L"is within 80 units of it, so a bigger area missed the creatures next door. On: the eight neighbouring "
                 L"sectors are always searched (each creature is still tested against the area). Off: as the game does.",
                L"El juego busca a qui\u00E9n alcanza un ataque de \u00E1rea (como Ataque m\u00FAltiple) en un sector "
                L"vecino solo si el lugar est\u00E1 a menos de 80 unidades, as\u00ED que un \u00E1rea m\u00E1s grande no "
                L"alcanzaba a las criaturas de al lado. Activado: siempre se buscan los ocho sectores vecinos (y cada "
                L"criatura se sigue comparando con el \u00E1rea). Desactivado: como en el juego."},
            {L"Graphics", L"Gr\u00E1ficos"},
            {L"Renderer", L"Renderizador"},
            {L"Renderer:", L"Renderizador:"},
            {L"Another ddraw.dll (chain-loaded)", L"Otro ddraw.dll (encadenado)"},
            {L"SacredBild (Direct3D 9): SacredBild runs the game's DirectDraw / Direct3D 7 on Direct3D 9 "
                 L"itself.\nAnother ddraw.dll: the one set under DirectDraw (DDrawCompat or another wrapper), else "
                 L"Windows' own.",
                L"SacredBild (Direct3D 9): SacredBild lleva el DirectDraw / Direct3D 7 del juego a Direct3D 9.\nOtro "
                L"ddraw.dll: el que est\u00E9 puesto en DirectDraw (DDrawCompat u otro), o el de Windows."},
            {L"Most of what follows needs the SacredBild renderer; with another one it is grayed out.",
                L"Casi todo lo que sigue necesita el renderizador de SacredBild; con otro queda en gris."},
            {L"Picture", L"Imagen"},
            {L"Antialiasing (SMAA):", L"Suavizado de bordes (SMAA):"},
            {L"Low", L"Bajo"},
            {L"Medium", L"Medio"},
            {L"High", L"Alto"},
            {L"Smooths jagged edges in the game world with SMAA (the interface stays sharp). Higher presets find more "
                 L"edges and cost a little more GPU time. Needs the SacredBild (Direct3D 9) renderer.",
                L"Suaviza los bordes dentados del mundo con SMAA (la interfaz queda n\u00EDtida). Los niveles altos "
                L"encuentran m\u00E1s bordes y cuestan un poco m\u00E1s. Necesita el renderizador SacredBild (Direct3D 9)."},
            {L"Texture filtering:", L"Filtro de texturas:"},
            {L"Sharp (crisp texels, soft edges)", L"N\u00EDtido (solo suaviza los bordes)"},
            {L"Bilinear (smoother when zoomed in)", L"Bilineal (m\u00E1s suave de cerca)"},
            {L"How the game world's textures are sampled. Point is the original look: sharp, blocky when zoomed in. "
                 L"Sharp keeps the texels crisp and softens only the edges between them (SacredBild Direct3D 9 renderer; "
                 L"draws it can't do that way stay point sampled). Bilinear smooths the ground and sprites when zoomed in, "
                 L"but can show faint seams or dark fringes where a texture sheet's neighbouring images or colour-keyed "
                 L"edges blend in. The interface follows 'Smooth UI scaling'.",
                L"C\u00F3mo se dibujan las texturas del mundo. Punto es el aspecto original: n\u00EDtido, y con cuadritos "
                L"al acercarse. N\u00EDtido mantiene los puntos definidos y suaviza solo los bordes entre ellos "
                L"(renderizador SacredBild Direct3D 9; lo que no se puede dibujar as\u00ED queda en punto). Bilineal "
                L"suaviza el terreno y los objetos al acercarse, pero puede mostrar l\u00EDneas tenues o bordes oscuros "
                L"donde se mezcla la imagen vecina. La interfaz sigue la opci\u00F3n \u00ABSuavizar la interfaz "
                L"agrandada\u00BB."},
            {L"Speed", L"Velocidad"},
            {L"Animate characters on the GPU", L"Animar a los personajes en la tarjeta gr\u00E1fica"},
            {L"Animate (skin) characters and their shadows in a vertex shader instead of on the CPU. Needs the "
                 L"SacredBild (Direct3D 9) renderer.",
                L"Anima a los personajes y sus sombras en la tarjeta gr\u00E1fica en lugar del procesador. Necesita el "
                L"renderizador SacredBild (Direct3D 9)."},
            {L"Keep the ground on the GPU", L"Guardar el terreno en la tarjeta gr\u00E1fica"},
            {L"Keep the ground's tiles and their blend layers in vertex buffers, built once as they come into view, "
                 L"and draw them in a few calls per frame instead of rebuilding every tile each frame. Needs the "
                 L"SacredBild (Direct3D 9) renderer.",
                L"Guarda el terreno y sus capas en la tarjeta gr\u00E1fica, armado una sola vez al aparecer, y lo dibuja "
                L"en pocas llamadas por cuadro en lugar de armarlo cada vez. Necesita el renderizador SacredBild "
                L"(Direct3D 9)."},
            {L"Chain ddraw:", L"ddraw encadenado:"},
            {L"Another ddraw.dll renderer: the ddraw.dll to load behind SacredBild, relative to the game folder "
                 L"(DDrawCompat or another wrapper). Empty = Windows' own ddraw.dll.",
                L"Con otro ddraw.dll como renderizador: el ddraw.dll que se carga detr\u00E1s de SacredBild, relativo a "
                L"la carpeta del juego (DDrawCompat u otro). Vac\u00EDo = el ddraw.dll de Windows."},
            {L"SacredBild (Direct3D 9) renderer: the d3d9.dll to use, e.g. DXVK's (relative to the game folder or "
                 L"absolute). Empty: a d3d9.dll next to the game exe if there is one, else Windows' own.",
                L"Renderizador SacredBild (Direct3D 9): el d3d9.dll que se usa, por ejemplo el de DXVK (relativo a la "
                L"carpeta del juego o completo). Vac\u00EDo: un d3d9.dll junto al exe del juego si lo hay, o el de "
                L"Windows."},
            {L"Movies through Media Foundation", L"Videos con Media Foundation"},
            {L"Play the intro and cutscene movies through Media Foundation instead of the game's DirectShow path (the "
                 L"window stays responsive). Always on with the SacredBild (Direct3D 9) renderer.",
                L"Muestra la introducci\u00F3n y los videos con Media Foundation en lugar del DirectShow del juego (la "
                L"ventana sigue respondiendo). Con el renderizador SacredBild (Direct3D 9) siempre es as\u00ED."},
            {L"Interface", L"Interfaz"},
            {L"Size", L"Tama\u00F1o"},
            {L"UI size:", L"Tama\u00F1o:"},
            {L"The game's 1024 x 768 interface is drawn centered and scaled. Fit = as large as fits the screen height; "
                 L"a percentage = a fixed size (100 % = native pixels), capped at what fits.",
                L"La interfaz de 1024 x 768 del juego se dibuja centrada y agrandada. Ajustar = lo m\u00E1s grande que "
                L"entra en el alto de la pantalla; un porcentaje = un tama\u00F1o fijo (100 % = p\u00EDxeles reales), "
                L"hasta lo que entre."},
            {L"Use the UI size in the menus too", L"Usar ese tama\u00F1o tambi\u00E9n en los men\u00FAs"},
            {L"Use the UI size for the menus, the full-screen windows in game (options, save/load, map) and the "
                 L"loading screen too. Off: those are stretched over the whole screen.",
                L"Usa ese tama\u00F1o tambi\u00E9n en los men\u00FAs, en las ventanas a pantalla completa de la partida "
                L"(opciones, guardar y cargar, mapa) y en la pantalla de carga. Desactivado: esas se estiran a toda la "
                L"pantalla."},
            {L"Smooth UI scaling (bilinear filtering)", L"Suavizar la interfaz agrandada (filtro bilineal)"},
            {L"Bilinear filtering for the scaled interface. Off: the game's sharp point sampling.",
                L"Filtro bilineal para la interfaz agrandada. Desactivado: los puntos definidos del juego."},
            {L"Mouse and controller", L"Controles"},
            {L"Keep the mouse inside the game window", L"Mantener el rat\u00F3n dentro de la ventana del juego"},
            {L"Keep the mouse inside the game window while it is in the foreground (multiple monitors, a smaller "
                 L"window on a wide screen). Hold Alt to move the mouse out of the window.",
                L"Mantiene el rat\u00F3n dentro de la ventana del juego mientras est\u00E1 delante (con varios monitores, "
                L"o una ventana m\u00E1s chica en una pantalla ancha). Mant\u00E9n Alt para sacarlo."},
            {L"Play with a controller", L"Jugar con mando"},
            {L"Play with a controller (Xbox, PlayStation, Switch), as in Diablo 2 Resurrected: the left stick walks, "
                 L"the buttons attack the nearest enemy, cast combat arts, drink potions and open windows. Whatever you "
                 L"used last, controller or keyboard and mouse, is in charge. Its buttons and settings are in the game's "
                 L"Options when you open them with the controller (SacredBild (Direct3D 9) renderer).",
                L"Juega con un mando (Xbox, PlayStation, Switch), como en Diablo 2 Resurrected: el stick izquierdo "
                L"camina, y los botones atacan al enemigo m\u00E1s cercano, lanzan artes de combate, beben pociones y "
                L"abren ventanas. Manda lo \u00FAltimo que usaste, el mando o el teclado y el rat\u00F3n. Sus botones y "
                L"ajustes est\u00E1n en las Opciones del juego si las abres con el mando (renderizador SacredBild "
                L"(Direct3D 9))."},
            {L"Look", L"Aspecto"},
            {L"Classic interface (Sacred before Underworld)", L"Interfaz cl\u00E1sica (Sacred antes de Underworld)"},
            {L"Sacred's own interface from before Underworld, which Sacred Gold still contains: the gold HUD with "
                 L"green vines, the windows' gold frames, the old main menu with its stone portal and the blue loading bar.",
                L"La interfaz de Sacred de antes de Underworld, que Sacred Gold todav\u00EDa contiene: los paneles "
                L"dorados con enredaderas, los marcos dorados de las ventanas, el men\u00FA viejo con su portal de piedra "
                L"y la barra de carga azul."},
            {L"Sacred 1.x main menu", L"Men\u00FA principal de Sacred 1.x"},
            {L"The main menu as Sacred 1.x had it: \"New Campaign\" instead of \"Ancaria Campaign\", and no "
                 L"\"Underworld Campaign\" (its campaign can't be started then).",
                L"El men\u00FA principal como era en Sacred 1.x: \"Nueva campa\u00F1a\" en lugar de \"Ancaria Campaign\", "
                L"y sin \"Underworld Campaign\" (esa campa\u00F1a no se puede empezar as\u00ED)."},
            {L"Sacred 1.x folder:", L"Carpeta de Sacred 1.x:"},
            {L"Optional: the folder of a Sacred 1.x install (e.g. C:\\Program Files (x86)\\Sacred). Sacred Gold keeps "
                 L"no copy of two of its interface textures (the frames of the portrait and the dialogs, the small icons) "
                 L"nor of the loading screen's picture; with it they look as in Sacred 1.x too.",
                L"Opcional: la carpeta de una instalaci\u00F3n de Sacred 1.x (por ejemplo C:\\Program Files "
                L"(x86)\\Sacred). Sacred Gold no conserva dos de las texturas de su interfaz (los marcos del retrato y de "
                L"los di\u00E1logos, y los \u00EDconos chicos) ni la imagen de la pantalla de carga; con ella se ven como "
                L"en Sacred 1.x."},
            {L"HUD layout", L"Lugar de los paneles"},
            {L"Show the regeneration time over the combat art slots",
                L"Mostrar la regeneraci\u00F3n sobre las artes de combate"},
            {L"In game, the seconds a combat art, spell or combo on the taskbar still needs to regenerate, over its "
                 L"slot.",
                L"En la partida, los segundos que le faltan a un arte de combate, un hechizo o un combo de la barra para "
                L"regenerarse, sobre su casilla."},
            {L"Show how many potions are left over the potion buttons",
                L"Mostrar cu\u00E1ntas pociones quedan sobre sus botones"},
            {L"In game, the number of potions of each kind in the backpack, over the taskbar's potion buttons (shown "
                 L"with the game's option for them).",
                L"En la partida, cu\u00E1ntas pociones de cada tipo hay en la mochila, sobre los botones de pociones de "
                L"la barra (se ven si la opci\u00F3n del juego para ellos est\u00E1 activada)."},
            {L"Music (SacredBild)", L"M\u00FAsica (SacredBild)"},
            {L"Music without pauses, at night too", L"M\u00FAsica sin pausas, tambi\u00E9n de noche"},
            {L"The land's music plays on. Off: as the game does, three minutes of music, then three of the land's own sounds "
                 L"(wind, birds), and only those at night.",
                L"La m\u00FAsica del lugar no para. Desactivado: como en el juego, tres minutos de m\u00FAsica y tres de los "
                L"sonidos del lugar (viento, p\u00E1jaros), y de noche solo esos sonidos."},
            {L"Show the caves you have found on the world map",
                L"Mostrar en el mapa del mundo las cuevas que encontraste"},
            {L"On the world map, a mark for each cave whose mouth your hero has uncovered. The cursor over it shows what "
                 L"it is.",
                L"En el mapa del mundo, una marca por cada cueva cuya entrada ya descubri\u00F3 tu h\u00E9roe. El cursor "
                L"sobre ella muestra qu\u00E9 es."},
            {L"Darken unexplored land on the world map",
                L"Oscurecer en el mapa del mundo lo que no exploraste"},
            {L"On the world map, the parts of the world where your hero has not been are darker.",
                L"En el mapa del mundo, las zonas donde tu h\u00E9roe todav\u00EDa no estuvo se ven m\u00E1s oscuras."},
            {L"Show the effects on the hero beside the portrait",
                L"Mostrar los efectos sobre el h\u00E9roe junto al retrato"},
            {L"In game, a row of the game's icons left of the hero's portrait: the combat arts and spells working on "
                 L"the hero (its own, the party's, monsters' curses) and poison, each with the time it has left. The "
                 L"cursor over an icon shows what it gives. Also the effects on your companions and on the enemy you "
                 L"point at, and the last seconds of the creatures you summon.",
                L"En la partida, una fila de \u00EDconos del juego a la izquierda del retrato: las artes de combate y los "
                L"hechizos que act\u00FAan sobre el h\u00E9roe (los suyos, los del grupo y las maldiciones de los "
                L"monstruos) y el veneno, cada uno con el tiempo que le queda. El cursor sobre un \u00EDcono muestra lo "
                L"que da. Tambi\u00E9n los efectos sobre tus compa\u00F1eros y sobre el enemigo que se\u00F1al\u00E1s, y los "
                L"\u00FAltimos segundos de las criaturas que invoc\u00E1s."},
            {L"Place the HUD windows at the screen edges", L"Poner los paneles en los bordes de la pantalla"},
            {L"In game, place the taskbar, minimap, inventory and the other HUD windows at the screen edges, at the "
                 L"positions below. Off: the whole interface stays in the centered 1024 x 768 area.",
                L"En la partida, pone la barra, el minimapa, el inventario y los dem\u00E1s paneles en los bordes de la "
                L"pantalla, en las posiciones de abajo. Desactivado: toda la interfaz queda en el centro, en 1024 x 768."},
            {L"Each window keeps its 1024 x 768 layout and moves to its place below; windows at the same place keep "
                 L"their original arrangement.",
                L"Cada panel conserva su dise\u00F1o de 1024 x 768 y se mueve al lugar elegido abajo; los que comparten "
                L"lugar mantienen su orden original."},
            {L"Horizontal", L"Horizontal"},
            {L"Vertical", L"Vertical"},
            {L"Custom ({})", L"Otro ({})"},
            {L"Left", L"Izquierda"},
            {L"Right", L"Derecha"},
            {L"Against the left edge, centered or against the right edge of the room the screen leaves around the 1024 "
                 L"x 768 layout at the current UI size.",
                L"Contra el borde izquierdo, en el centro o contra el borde derecho del lugar que la pantalla deja "
                L"alrededor de los 1024 x 768, con el tama\u00F1o actual."},
            {L"Top", L"Arriba"},
            {L"Bottom", L"Abajo"},
            {L"Against the top edge, centered or against the bottom edge of the room the screen leaves around the 1024 "
                 L"x 768 layout at the current UI size.",
                L"Contra el borde de arriba, en el centro o contra el borde de abajo del lugar que la pantalla deja "
                L"alrededor de los 1024 x 768, con el tama\u00F1o actual."},
            {L"Defaults", L"Como al principio"},
            {L"Back to SacredBild's default positions.", L"Vuelve a las posiciones propias de SacredBild."},
            {L"Show the potion buttons over the taskbar", L"Mostrar los botones de pociones sobre la barra"},
            {L"The potion buttons (Space, Q, W, E, R) in an arc over the taskbar's center, greyed out for potions the "
                 L"hero has none of. Off: nothing shows when the potions run out.",
                L"Los botones de pociones (Espacio, Q, W, E, R) en un arco sobre el centro de la barra, en gris los de "
                L"las pociones que no tienes. Desactivado: nada avisa cuando se acaban."},
            {L"Weapon and combat art slots go together", L"Las casillas de armas y artes de combate van juntas"},
            {L"One key selects the weapon slot and the combat art slot of the same number. Off: each is selected on "
                 L"its own.",
                L"Una tecla elige la casilla de arma y la de arte de combate con el mismo n\u00FAmero. Desactivado: cada "
                L"una se elige por separado."},
            {L"Item names in the color of their kind", L"Nombres de los objetos con el color de su tipo"},
            {L"The names of the items on the ground in the color of their kind (unique, set, ...). Off: all white, "
                 L"except items for the hero's class, in its color.",
                L"Los nombres de los objetos del suelo con el color de su tipo (\u00FAnico, de conjunto...). Desactivado: "
                L"todos en blanco, salvo los de la clase del h\u00E9roe, con su color."},
            {L"Heroes' names without Alt", L"Nombres de los h\u00E9roes sin mantener Alt"},
            {L"In network games, the other heroes' names over them all the time, not only while Alt is held.",
                L"En las partidas en red, los nombres de los otros h\u00E9roes sobre ellos todo el tiempo, no solo "
                L"mientras mantienes Alt."},
            {L"Low life warning at:", L"Aviso de poca vida al:"},
            {L"The screen flashes red once as the hero's life falls below this share of its maximum.",
                L"La pantalla parpadea en rojo una vez cuando la vida del h\u00E9roe baja de esta parte de su m\u00E1ximo."},
            {L"Damage icons on the weapon slots", L"\u00CDconos de da\u00F1o en las casillas de armas"},
            {L"Small icons under the weapon slots of the taskbar for the kinds of damage each does: physical, fire, "
                 L"magic, poison.",
                L"\u00CDconos chicos debajo de las casillas de armas de la barra, uno por cada tipo de da\u00F1o que "
                L"hacen: f\u00EDsico, fuego, magia y veneno."},
            {L"Show who you point at", L"Mostrar a qui\u00E9n se\u00F1alas"},
            {L"The panel with an enemy's name, level and life while the cursor is on it.",
                L"El panel con el nombre, el nivel y la vida de un enemigo mientras el cursor est\u00E1 sobre \u00E9l."},
            {L"Smooth letters", L"Letras suaves"},
            {L"Draw the game's letters with smooth edges. Off: hard ones.",
                L"Dibuja las letras del juego con bordes suaves. Desactivado: con bordes duros."},
            {L"World", L"Mundo"},
            {L"Shake the screen", L"Temblores de pantalla"},
            {L"Let the game shake the screen where it does. Off: it never shakes.",
                L"Deja que el juego sacuda la pantalla donde lo hace. Desactivado: no tiembla nunca."},
            {L"Nights:", L"Noches:"},
            {L"Darker", L"M\u00E1s oscuras"},
            {L"Original", L"Original"},
            {L"Brighter", L"M\u00E1s claras"},
            {L"Brightest", L"Las m\u00E1s claras"},
            {L"How dark the world gets at night.", L"Qu\u00E9 tan oscuro se pone el mundo de noche."},
            {L"Message lines over the world", L"Mensajes sobre el mundo"},
            {L"Lines at once:", L"L\u00EDneas a la vez:"},
            {L"{} (original)", L"{} (original)"},
            {L"How many chat and game message lines show over the world at once.",
                L"Cu\u00E1ntas l\u00EDneas de chat y de mensajes del juego se ven a la vez sobre el mundo."},
            {L"Each line for:", L"Cada l\u00EDnea dura:"},
            {L"{} s (original)", L"{} s (original)"},
            {L"How long a message line stays before it fades out.",
                L"Cu\u00E1nto tiempo queda un mensaje antes de desvanecerse."},
            {L"Half transparent", L"Medio transparentes"},
            {L"Draw the message lines half transparent.", L"Dibuja los mensajes medio transparentes."},
            {L"New heroes", L"H\u00E9roes nuevos"},
            {L"Start with the class's two skills", L"Empezar con las dos habilidades de la clase"},
            {L"A new hero starts with the two skills of its class chosen. Off: it starts with none, and you pick its "
                 L"first ones yourself.",
                L"Un h\u00E9roe nuevo empieza con las dos habilidades de su clase ya elegidas. Desactivado: empieza sin "
                L"ninguna, y las primeras las eliges t\u00FA."},
            {L"These are the game's own settings, which its Options window doesn't show. They are kept in its "
                 L"Settings.cfg.",
                L"Estas son opciones propias del juego que su ventana de Opciones no muestra. Se guardan en su "
                L"Settings.cfg."},
            {L"Single player (SacredBild)", L"Un jugador (SacredBild)"},
            {L"Pause while another window is in front", L"Pausar mientras otra ventana est\u00E1 delante"},
            {L"A single player game waits while you use another program, as the original game did. Off: it goes on in "
                 L"the background. Network games always go on.",
                L"Una partida de un jugador espera mientras usas otro programa, como en el juego original. Desactivado: "
                L"sigue en segundo plano. Las partidas en red siempre siguen."},
            {L"Items' chance of open wounds wounds the foe", L"La probabilidad de heridas abiertas hiere al enemigo"},
            {L"An item's \"Chance of open wounds\" wounds the foe its wearer strikes. The game counted the struck "
                 L"creature's own items instead (a monster wears none), so the hero's items never wounded anything; the "
                 L"sets' chance always worked. Changes the balance. Off: as the game does.",
                L"La \"probabilidad de heridas abiertas\" de un objeto hiere al enemigo al que golpea quien lo lleva. El "
                L"juego contaba los objetos de la criatura golpeada (un monstruo no lleva ninguno), as\u00ED que los del "
                L"h\u00E9roe nunca her\u00EDan a nadie; la de los conjuntos siempre funcion\u00F3. Cambia el equilibrio. "
                L"Desactivado: como en el juego."},
            {L"Language", L"Idioma"},
            {L"The game's language", L"El idioma del juego"},
            {L"Texts:", L"Textos:"},
            {L"The language of everything you read in the game. What a language has no text for stays in the game's "
                 L"own: a translation of the first Sacred has none of Underworld's texts.",
                L"El idioma de todo lo que lees en el juego. Lo que a un idioma le falta queda en el propio del juego: "
                L"una traducci\u00F3n del primer Sacred no tiene los textos de Underworld."},
            {L"Voices:", L"Voces:"},
            {L"The language of everything you hear. It may be another one than the texts'.",
                L"El idioma de todo lo que oyes. Puede ser otro que el de los textos."},
            {L"This window:", L"Esta ventana:"},
            {L"As Windows", L"Como Windows"},
            {L"English", L"Ingl\u00E9s"},
            {L"The language of this window.", L"El idioma de esta ventana."},
            {L"Add a language", L"Agregar un idioma"},
            {L"From another install of Sacred or Sacred Gold, or from a translation you downloaded. SacredBild takes "
                 L"its texts, its voices and the letters it needs, and leaves the other install as it is.",
                L"De otra instalaci\u00F3n de Sacred o Sacred Gold, o de una traducci\u00F3n que descargaste. SacredBild "
                L"toma sus textos, sus voces y las letras que hacen falta, y deja la otra instalaci\u00F3n como est\u00E1."},
            {L"From a folder...", L"De una carpeta..."},
            {L"The folder of the other install, the one with Sacred.exe, or an unpacked translation.",
                L"La carpeta de la otra instalaci\u00F3n, la que tiene Sacred.exe, o una traducci\u00F3n descomprimida."},
            {L"From a file...", L"De un archivo..."},
            {L"A .zip, .7z or .rar with a translation, a global.res (texts) or a sound.pak (voices).",
                L"Un .zip, .7z o .rar con una traducci\u00F3n, un global.res (textos) o un sound.pak (voces)."},
            {L"You can also drop a folder or a file on this window.",
                L"Tambi\u00E9n puedes soltar una carpeta o un archivo sobre esta ventana."},
            {L"Network", L"Red"},
            {L"LAN games", L"Partidas LAN"},
            {L"Announce hosted games on every adapter", L"Anunciar mis partidas en todos los adaptadores de red"},
            {L"Hosting: the gameserver Sacred starts for your game announces it on every network adapter (VPN adapters "
                 L"included) with that adapter's address, and to players who list your PC under Hosts.",
                L"Al crear una partida: el servidor que Sacred abre para ella la anuncia en todos los adaptadores de red "
                L"(tambi\u00E9n los de una VPN) con la direcci\u00F3n de cada uno, y a los jugadores que tienen tu PC en "
                L"su lista de equipos."},
            {L"Send game messages right away", L"Enviar los mensajes del juego enseguida"},
            {L"Send each message to the server right away in both data flow modes. With MODEM/ISDN the game holds "
                 L"small messages back until the previous one is acknowledged (Nagle's algorithm), adding latency. Off = "
                 L"as the game does.",
                L"Env\u00EDa cada mensaje al servidor enseguida, en los dos modos de conexi\u00F3n. Con MODEM/ISDN el "
                L"juego retiene los mensajes cortos hasta que llega la confirmaci\u00F3n del anterior (algoritmo de "
                L"Nagle), y eso agrega demora. Desactivado: como en el juego."},
            {L"UDP port:", L"Puerto UDP:"},
            {L"Hosting: UDP port for players who list the host under Hosts, for the UDP game connection and for the "
                 L"matchmaker (allow it in the firewall on the host).",
                L"Al crear una partida: el puerto UDP para los jugadores que tienen tu PC en su lista de equipos, para la "
                L"conexi\u00F3n por UDP y para el servidor de encuentros (perm\u00EDtelo en el firewall de quien crea la "
                L"partida)."},
            {L"Join timeout (s):", L"Espera al entrar (s):"},
            {L"Hosting: seconds a joining player has to send its first message to the gameserver. The game allows 5, "
                 L"which slow or distant connections can miss (\"connect timed out\"). Minimum 5.",
                L"Al crear una partida: los segundos que tiene un jugador que entra para enviar su primer mensaje. El "
                L"juego da 5, que pueden no alcanzar con conexiones lentas o lejanas (\"connect timed out\"). M\u00EDnimo "
                L"5."},
            {L"Hosts:", L"Equipos:"},
            {L"Joining: PCs whose LAN games should show up although their broadcasts don't reach you (VPNs like "
                 L"WireGuard or Tailscale). Comma-separated IP addresses or names, e.g. 10.8.0.2, 10.8.0.3:2105",
                L"Al entrar: las PC cuyas partidas LAN tienen que aparecer aunque sus anuncios no te lleguen (VPN como "
                L"WireGuard o Tailscale). Direcciones IP o nombres separados por comas, por ejemplo 10.8.0.2, "
                L"10.8.0.3:2105"},
            {L"Check the firewall...", L"Revisar el firewall..."},
            {L"Whether Windows' firewall lets others reach the games you host. Only looks, changes nothing.",
                L"Si el firewall de Windows deja que otros lleguen a las partidas que creas. Solo mira, no cambia nada."},
            {L"Online games", L"Partidas por internet"},
            {L"Game connection over UDP", L"Conexi\u00F3n del juego por UDP"},
            {L"Carry the game connection over UDP instead of TCP when the other side has this on too: lost packets are "
                 L"resent after about one round trip instead of after 300 ms and more, the connection recovers right away "
                 L"after an outage, and survives a change of your address (Wi-Fi to mobile). Joining a host without it "
                 L"connects over TCP as before. Hosting: allow the UDP port in the firewall.",
                L"Lleva la conexi\u00F3n del juego por UDP en lugar de TCP si el otro lado tambi\u00E9n lo tiene "
                L"activado: lo que se pierde se vuelve a enviar enseguida en lugar de esperar 300 ms o m\u00E1s, la "
                L"conexi\u00F3n se recupera sola despu\u00E9s de un corte y aguanta un cambio de tu direcci\u00F3n (de "
                L"Wi-Fi a datos m\u00F3viles). Si el otro no lo tiene, conecta por TCP como antes. Al crear una partida: "
                L"permite el puerto UDP en el firewall."},
            {L"Prefer:", L"Preferir:"},
            {L"Joining a host that has both IPv4 and IPv6 addresses: the UDP connection is tried over this one first, "
                 L"and over the other one as well if there is no answer within a second.",
                L"Al entrar en una partida que tiene direcciones IPv4 e IPv6: la conexi\u00F3n por UDP se intenta primero "
                L"con esta, y tambi\u00E9n con la otra si no hay respuesta en un segundo."},
            {L"Matchmaker:", L"Servidor de encuentros:"},
            {L"A SacredBild matchmaking server (name or address, optionally :port, default 2107). Its games show up in "
                 L"the LAN list, and joining one gets you introduced to the host, so that hosts don't need port forwarding "
                 L"(needs the UDP game connection on both sides). Empty = none.",
                L"Un servidor de encuentros de SacredBild (nombre o direcci\u00F3n, y si quieres :puerto; el normal es "
                L"2107). Sus partidas aparecen en la lista LAN, y al entrar en una te presenta a quien la cre\u00F3, "
                L"as\u00ED que no hace falta abrir puertos (los dos lados necesitan la conexi\u00F3n por UDP). Vac\u00EDo "
                L"= ninguno."},
            {L"Publish hosted games at the matchmaker", L"Publicar mis partidas en el servidor de encuentros"},
            {L"Hosting: list your games at the matchmaker. Its web page shows their name and players, not your "
                 L"address; the SacredBild players it lists them for get the address, as they need it to connect.",
                L"Al crear una partida: la pone en la lista del servidor de encuentros. Su p\u00E1gina web muestra el "
                L"nombre y los jugadores, no tu direcci\u00F3n; los jugadores de SacredBild que ven la lista s\u00ED la "
                L"reciben, porque la necesitan para conectarse."},
            {L"Show what you play in Discord", L"Mostrar en Discord a qu\u00E9 juegas"},
            {L"Discord shows under your name what you do in Sacred: the menus, single player or online, your hero "
                 L"(name, class, level, difficulty) and the region. Needs the Discord app running on this PC.",
                L"Discord muestra debajo de tu nombre qu\u00E9 haces en Sacred: los men\u00FAs, un jugador o en "
                L"l\u00EDnea, tu h\u00E9roe (nombre, clase, nivel y dificultad) y la regi\u00F3n. Necesita la "
                L"aplicaci\u00F3n de Discord abierta en esta PC."},
            {L"Advanced", L"Avanzado"},
            {L"Leave these as they are unless something doesn't work or you are measuring.",
                L"Deja esto como est\u00E1, salvo que algo no funcione o quieras medir."},
            {L"Rendering", L"Dibujo"},
            {L"Frames queued:", L"Cuadros en espera:"},
            {L"Driver default", L"Lo que diga el controlador"},
            {L"1 (lowest latency)", L"1 (la menor demora)"},
            {L"Frames the CPU may prepare ahead of the GPU. 1 = lowest input latency. Needs the SacredBild (Direct3D "
                 L"9) renderer.",
                L"Cu\u00E1ntos cuadros puede preparar el procesador antes que la tarjeta gr\u00E1fica. 1 = la menor "
                L"demora de los controles. Necesita el renderizador SacredBild (Direct3D 9)."},
            {L"Texture memory:", L"Memoria de texturas:"},
            {L"Automatic", L"Autom\u00E1tica"},
            {L"Texture memory the game may keep loaded. A zoomed-out view at a high resolution shows far more "
                 L"different ground textures than the original 1024 x 768. Automatic = the game's own value, at least 256 "
                 L"MB.",
                L"Cu\u00E1nta memoria de texturas puede tener cargada el juego. Desde lejos y con mucha resoluci\u00F3n "
                L"se ven muchas m\u00E1s texturas del terreno que en los 1024 x 768 originales. Autom\u00E1tica = lo que "
                L"usa el juego, y al menos 256 MB."},
            {L"Off-screen poses:", L"Poses fuera de pantalla:"},
            {L"Every frame", L"En cada cuadro"},
            {L"Every 2nd frame", L"Cada 2 cuadros"},
            {L"Every {}th frame", L"Cada {} cuadros"},
            {L"Characters not drawn in the last frames get their skeleton posed this often instead of every frame "
                 L"(most animated characters are off screen). Every frame = as the game does. Needs GPU animation.",
                L"Los personajes que no se vieron en los \u00FAltimos cuadros mueven su esqueleto con esta frecuencia en "
                L"lugar de en cada cuadro (la mayor\u00EDa est\u00E1 fuera de la pantalla). En cada cuadro = como en el "
                L"juego. Necesita la animaci\u00F3n en la tarjeta gr\u00E1fica."},
            {L"Merge draw calls", L"Juntar las llamadas de dibujo"},
            {L"Merge the world view's thousands of small draw calls into few large ones. Off = draw as the game does.",
                L"Junta las miles de llamadas chicas con las que se dibuja el mundo en unas pocas grandes. Desactivado = "
                L"dibuja como el juego."},
            {L"Let the GPU clip merged draws", L"Recortar lo juntado en la tarjeta gr\u00E1fica"},
            {L"Let the GPU clip merged draws instead of Direct3D 7 on the CPU.",
                L"Deja que la tarjeta gr\u00E1fica recorte lo juntado en lugar de Direct3D 7 en el procesador."},
            {L"Vertex buffers for merged draws", L"B\u00FAferes de v\u00E9rtices para lo juntado"},
            {L"Hand merged draws to Direct3D in vertex buffers instead of plain memory.",
                L"Le pasa lo juntado a Direct3D en b\u00FAferes de v\u00E9rtices en lugar de memoria com\u00FAn."},
            {L"Merge 3D models too", L"Juntar tambi\u00E9n los modelos 3D"},
            {L"Send 3D models (characters and their shadows) through the same vertex buffers, merged where they can be.",
                L"Pasa los modelos 3D (los personajes y sus sombras) por los mismos b\u00FAferes, juntos donde se puede."},
            {L"Merge the ground's quads directly", L"Juntar el terreno directamente"},
            {L"Hand the ground's quads to the merging directly instead of through three device calls per quad.",
                L"Pasa el terreno directamente en lugar de con tres llamadas por cada cuadrado."},
            {L"Merge the sprites' quads directly", L"Juntar los objetos directamente"},
            {L"Hand the objects' and water's quads to the merging directly instead of through two device calls each "
                 L"time the texture changes, and the sparkles over items on the ground in one call per texture.",
                L"Pasa los objetos y el agua directamente en lugar de con dos llamadas cada vez que cambia la textura, y "
                L"los destellos sobre los objetos del suelo en una llamada por textura."},
            {L"Texture atlas:", L"Atlas de texturas:"},
            {L"Copy small textures into large shared pages so draws with different textures can be merged too.",
                L"Copia las texturas chicas en p\u00E1ginas grandes compartidas, para poder juntar tambi\u00E9n dibujos "
                L"con texturas distintas."},
            {L"Atlas page size in texels (clamped to what the GPU supports).",
                L"El tama\u00F1o de una p\u00E1gina del atlas en puntos (hasta lo que permita la tarjeta gr\u00E1fica)."},
            {L"1 page", L"1 p\u00E1gina"},
            {L"{} pages", L"{} p\u00E1ginas"},
            {L"Atlas pages per texture format; the least recently used one is reused when full.",
                L"P\u00E1ginas del atlas por formato de textura; cuando se llena, se reutiliza la que hace m\u00E1s que "
                L"no se usa."},
            {L"up to {} px", L"hasta {} px"},
            {L"The largest texture copied into the atlas; larger ones are used directly.",
                L"La textura m\u00E1s grande que se copia al atlas; las mayores se usan directamente."},
            {L"Processor", L"Procesador"},
            {L"Animate on a second thread", L"Animar en un segundo hilo"},
            {L"Advance the 3D animations on a second thread while the frame starts drawing (needs a second CPU core).",
                L"Avanza las animaciones 3D en un segundo hilo mientras empieza a dibujarse el cuadro (necesita un "
                L"segundo n\u00FAcleo)."},
            {L"Animation threads:", L"Hilos de animaci\u00F3n:"},
            {L"1 (Granny's own)", L"1 (el de Granny)"},
            {L"Threads that sample the characters' animations and pose their skeletons each frame, split by character. "
                 L"Automatic = CPU cores - 2, at most 4. 1 = as Granny does it, on one thread.",
                L"Los hilos que calculan las animaciones y las poses de los personajes en cada cuadro, repartidos por "
                L"personaje. Autom\u00E1tica = los n\u00FAcleos menos 2, hasta 4. 1 = como lo hace Granny, en un solo "
                L"hilo."},
            {L"Hash index for the map records", L"\u00CDndice para los registros del mapa"},
            {L"Hash index in front of the game's record caches (looked up for every ground tile and object).",
                L"Un \u00EDndice delante de las memorias del juego, que se consultan por cada pedazo de terreno y cada "
                L"objeto."},
            {L"Light-weight sound lock", L"Bloqueo de sonido liviano"},
            {L"Guard the sound system with a user-mode lock instead of a kernel mutex: the frame takes it several "
                 L"times per object.",
                L"Protege el sistema de sonido con un bloqueo del programa en lugar de uno de Windows: cada cuadro lo "
                L"toma varias veces por objeto."},
            {L"Keep the game's files in memory", L"Tener los archivos del juego en memoria"},
            {L"Read the game's pak files and music once in the background, so that the game's reads while playing come "
                 L"from Windows' file cache instead of the drive (each read from an idle drive was a hitch).",
                L"Lee una vez los archivos pak y la m\u00FAsica en segundo plano, para que mientras juegas salgan de la "
                L"memoria de Windows y no del disco (cada lectura de un disco dormido era un tir\u00F3n)."},
            {L"Read small files from memory", L"Leer los archivos chicos de la memoria"},
            {L"Read the game's smaller files (up to 64 MB, such as the ground's and the objects' paks) from memory "
                 L"instead of a system call per read: entering a world read them 512 bytes at a time, over a million calls.",
                L"Lee los archivos m\u00E1s chicos del juego (hasta 64 MB, como los del terreno y los objetos) de la "
                L"memoria en lugar de una llamada a Windows por lectura: al entrar en un mundo se le\u00EDan de a 512 "
                L"bytes, m\u00E1s de un mill\u00F3n de veces."},
            {L"Faster math helpers", L"C\u00E1lculos m\u00E1s r\u00E1pidos"},
            {L"Replace the game's slow x87 math (float to integer conversion, the teleporter ripple's sine and cosine) "
                 L"with faster code that gives the same results.",
                L"Reemplaza c\u00E1lculos lentos del juego (de decimales a enteros, y el seno y el coseno de las ondas "
                L"del portal) por c\u00F3digo m\u00E1s r\u00E1pido que da los mismos resultados."},
            {L"Faster animation math", L"C\u00E1lculos de animaci\u00F3n m\u00E1s r\u00E1pidos"},
            {L"Replace the hottest x87 code of the animation library (bone name search, bone transforms and skinning "
                 L"matrices) with SSE2 that gives the same results.",
                L"Reemplaza lo m\u00E1s usado de la biblioteca de animaci\u00F3n (buscar huesos, moverlos y sus matrices) "
                L"por c\u00F3digo SSE2 que da los mismos resultados."},
            {L"Diagnostics", L"Pruebas y registros"},
            {L"Crash dumps:", L"Volcados de cierres:"},
            {L"Small", L"Chico"},
            {L"All memory (large)", L"Toda la memoria (grande)"},
            {L"When the game crashes, write SacredBild-crash-<date>-<time>.dmp next to the game exe (please attach it "
                 L"to bug reports). Small = threads and the memory they point to; all memory = hundreds of MB.",
                L"Si el juego se cierra por un error, escribe SacredBild-crash-<fecha>-<hora>.dmp junto al exe del juego "
                L"(adj\u00FAntalo si avisas del error). Chico = los hilos y la memoria que usan; toda la memoria = "
                L"cientos de MB."},
            {L"Frame statistics", L"Estad\u00EDsticas"},
            {L"Log draw-call statistics and frame timings once per second to SacredBild.log.",
                L"Escribe en SacredBild.log una vez por segundo cu\u00E1nto se dibuja y cu\u00E1nto tarda cada cuadro."},
            {L"UI trace", L"Rastro de interfaz"},
            {L"Press Scroll Lock in game to log one frame of UI drawing (what is drawn where, and by which game code) "
                 L"and the tooltips shown during the next 5 seconds to SacredBild.log.",
                L"Bloq Despl en la partida escribe en SacredBild.log c\u00F3mo se dibuja un cuadro de la interfaz "
                L"(qu\u00E9, d\u00F3nde y qu\u00E9 c\u00F3digo del juego) y los textos de ayuda de los 5 segundos "
                L"siguientes."},
            {L"Movie fallback", L"Otro video"},
            {L"Play the movies through the fallback (DirectShow into a system memory surface) even where Media "
                 L"Foundation works, as on systems without it (Windows 7, Windows N editions, Wine).",
                L"Muestra los videos por el camino de reserva (DirectShow en memoria) aunque funcione Media Foundation, "
                L"como en los sistemas que no lo tienen (Windows 7, las ediciones N y Wine)."},
            {L"Skinning check", L"Revisar animaci\u00F3n"},
            {L"Compare Granny's character skinning with SacredBild's own, logged every 10 seconds.",
                L"Compara la animaci\u00F3n de los personajes de Granny con la de SacredBild y lo escribe cada 10 "
                L"segundos."},
            {L"Network trace", L"Rastro de red"},
            {L"Log a timeline of connecting to the lobby or a gameserver: the connections' sends and receives and the "
                 L"game's waits for replies. With frame statistics every hitch is logged too.",
                L"Escribe los pasos de la conexi\u00F3n con un servidor: lo que se env\u00EDa y se recibe, y cu\u00E1nto "
                L"espera el juego las respuestas. Con las estad\u00EDsticas tambi\u00E9n escribe cada tir\u00F3n."},
            {L"Animation threads check", L"Revisar los hilos de animaci\u00F3n"},
            {L"Every 2 seconds, sample the characters' animations and pose their skeletons on one thread and on the "
                 L"animation threads from the same state and compare the results (logged). A difference keeps them on one "
                 L"thread.",
                L"Cada 2 segundos calcula las animaciones y las poses en un hilo y en los hilos de animaci\u00F3n desde "
                L"el mismo punto, y compara los resultados. Si difieren, quedan en un solo hilo."},
            {L"Profiler, every", L"Perfilador, cada"},
            {L"Don't show this window again", L"No mostrar m\u00E1s esta ventana"},
            {L"Start the game right away from now on. To see this window again, hold Shift while the game starts or "
                 L"set HideSettingsWindow=0 in SacredBild.ini.",
                L"Empieza el juego directamente de ahora en adelante. Para volver a ver esta ventana, mant\u00E9n "
                L"May\u00FAs mientras se abre el juego, o pon HideSettingsWindow=0 en SacredBild.ini."},
            {L"Play", L"Jugar"},
            {L"Exit", L"Salir"},
            {L"SacredBild couldn't save the settings to {} (error {}).\n\nThe game starts with the settings saved "
                 L"there before.",
                L"SacredBild no pudo guardar las opciones en {} (error {}).\n\nEl juego empieza con las que estaban "
                L"guardadas."},
            {L"SacredBild couldn't save the game's settings to {}.",
                L"SacredBild no pudo guardar las opciones del juego en {}."},
            {L"SacredBild+ {}, {} is out (Help)", L"SacredBild+ {}, ya est\u00E1 la {} (Ayuda)"},
            {L"SacredBild settings", L"Opciones de SacredBild"},
            {L"Taskbar", L"Barra"},
            {L"Chat", L"Chat"},
            {L"Inventory", L"Inventario"},
            {L"Stats", L"Caracter\u00EDsticas"},
            {L"Equipment", L"Equipo"},
            {L"Minimap", L"Minimapa"},
            {L"Party portraits", L"Retratos del grupo"},
            {L"Party portraits (multiplayer).", L"Los retratos del grupo (varios jugadores)."},
            {L"Shops and chests", L"Tiendas y cofres"},
            {L"Blacksmith, merchant, combat art master, chest, cube and trade windows.",
                L"Las ventanas del herrero, el mercader, el maestro de combate, el cofre, el cubo y el intercambio."},
            {L"Sample the presenting thread at this interval and write SacredBild-profile.txt every 15 seconds.",
                L"Observa el hilo que muestra la imagen con este intervalo y escribe SacredBild-profile.txt cada 15 "
                L"segundos."},
            {L"The game crashed or froze before, the last time on {:04}-{:02}-{:02}. A report takes the newest crash "
                 L"dumps along.",
                L"El juego ya se cerr\u00F3 o se congel\u00F3 antes, la \u00FAltima vez el {:04}-{:02}-{:02}. Un informe "
                L"se lleva los \u00FAltimos volcados."},
            {L"SacredBild doesn't know this version of the game: most of what it does stays off. It knows Sacred Gold "
                 L"2.28 from GOG and Steam, in English and German, and Sacred ReBorn.",
                L"SacredBild no conoce esta versi\u00F3n del juego: casi todo lo que hace queda apagado. Conoce Sacred "
                L"Gold 2.28 de GOG y de Steam, en ingl\u00E9s y alem\u00E1n, y Sacred ReBorn."},
            {L"These files of the game are missing or empty: {}. Steam and GOG can repair the install.",
                L"Estos archivos del juego faltan o est\u00E1n vac\u00EDos: {}. Steam y GOG pueden reparar la "
                L"instalaci\u00F3n."},
            {L"The game's folder can't be written to: settings and savegames may get lost. Give your Windows user the "
                 L"right to change it, or move the game out of Program Files.",
                L"No se puede escribir en la carpeta del juego: podr\u00EDan perderse opciones y partidas guardadas. Dale "
                L"a tu usuario de Windows permiso para modificarla, o saca el juego de Program Files."},
            {L"Windows runs the game in a compatibility mode ({}). SacredBild doesn't need it, and it can make the "
                 L"game crash: turn it off in the properties of the game's exe.",
                L"Windows ejecuta el juego en un modo de compatibilidad ({}). SacredBild no lo necesita y puede hacer que "
                L"el juego se cierre: qu\u00EDtalo en las propiedades del exe del juego."},
            {L"The other ddraw.dll that is set to draw the game is not there: {}.",
                L"El otro ddraw.dll elegido para dibujar el juego no est\u00E1: {}."},
            {L"The Sacred 1.x folder has no textures of Sacred: {}.",
                L"En la carpeta de Sacred 1.x no hay texturas de Sacred: {}."},
            {L"The voices chosen ({}) are not there: the game uses its own.",
                L"Las voces elegidas ({}) no est\u00E1n: el juego usa las suyas."},
            {L"There is a {} in the game's folder, from another mod or a graphics tool such as DXVK or ReShade. If the "
                 L"picture is wrong, try without it.",
                L"Hay un {} en la carpeta del juego, de otro mod o de una herramienta gr\u00E1fica como DXVK o ReShade. "
                L"Si la imagen se ve mal, prueba sin \u00E9l."},
            {L"Everything is in place: the game's version, its files and the right to save.",
                L"Todo est\u00E1 en su lugar: la versi\u00F3n del juego, sus archivos y el permiso para guardar."},
            {L"Copying the voices...", L"Copiando las voces..."},
            {L"{} is not a sound file of Sacred.", L"{} no es un archivo de sonido de Sacred."},
            {L"{} has {} sounds, the game's own has {}: they don't belong together.",
                L"{} tiene {} sonidos y el del juego tiene {}: no son para la misma versi\u00F3n."},
            {L"The sound files end too early.", L"Los archivos de sonido terminan antes de tiempo."},
            {L"The voices need {} MB on the game's drive, and there are {} MB left.",
                L"Las voces necesitan {} MB en el disco del juego, y quedan {} MB."},
            {L"The voices couldn't be written to {}.", L"No se pudieron escribir las voces en {}."},
            {L"{} couldn't be unpacked. Unpack it yourself and pick its folder.",
                L"No se pudo descomprimir {}. Descompr\u00EDmelo t\u00FA y elige su carpeta."},
            {L"There are no texts (global.res) and no voices (sound.pak) of Sacred in {}.",
                L"No hay textos (global.res) ni voces (sound.pak) de Sacred en {}."},
            {L"{} couldn't be replaced. Is the game running?",
                L"No se pudo reemplazar {}. \u00BFEst\u00E1 abierto el juego?"},
            {L"The texts couldn't be written to {}.", L"No se pudieron escribir los textos en {}."},
            {L"German", L"Alem\u00E1n"},
            {L"French", L"Franc\u00E9s"},
            {L"Spanish", L"Espa\u00F1ol"},
            {L"Italian", L"Italiano"},
            {L"Polish", L"Polaco"},
            {L"Hungarian", L"H\u00FAngaro"},
            {L"Czech", L"Checo"},
            {L"Russian", L"Ruso"},
            {L"Japanese", L"Japon\u00E9s"},
            {L"Vietnamese", L"Vietnamita"},
            {L"100 % (native pixels)", L"100 % (p\u00EDxeles reales)"},
            {L"As the texts", L"Como los textos"},
            {L"Center", L"Centro"},
            {L"Darkest", L"Las m\u00E1s oscuras"},
            {L"Fit to the screen height", L"Ajustar al alto de la pantalla"},
            {L"Fullscreen windowed", L"Ventana a pantalla completa"},
            {L"Point (original, sharp)", L"Punto (original, definido)"},
            {L"SacredBild (Direct3D 9)", L"SacredBild (Direct3D 9)"},
            {L"Smooth", L"Suave"},
            {L"The game's own", L"Las del juego"},
            {L"Off", L"No"},
            {L" and {} more", L" y {} m\u00E1s"},
            {L"Keys", L"Teclas"},
            {L"Click a key and press the one you want in its place, or a side button of the mouse. If something "
                 L"else has that key, the two swap. Esc changes nothing, Backspace brings the game's own key back, "
                 L"Delete takes the key away.",
                L"Haz clic en una tecla y pulsa la que quieras en su lugar, o un bot\u00F3n lateral del rat\u00F3n. "
                L"Si otra acci\u00F3n ya la usa, se intercambian. Esc no cambia nada, Retroceso recupera la tecla del "
                L"juego y Supr la deja sin tecla."},
            {L"Fighting", L"Combate"},
            {L"Use the combat art:", L"Usar el arte de combate:"},
            {L"Uses the selected combat art or spell where the cursor is, as the right mouse button does: once for each press.",
                L"Usa el arte de combate o hechizo elegido donde est\u00E1 el cursor, como el bot\u00F3n derecho del "
                L"rat\u00F3n: una vez por cada pulsaci\u00F3n."},
            {L"Attack without moving:", L"Atacar sin moverse:"},
            {L"While it is held. Ctrl goes on doing this too.", L"Mientras la mantienes. Ctrl tambi\u00E9n lo sigue haciendo."},
            {L"Combat arts:", L"Artes de combate:"},
            {L"Weapons:", L"Armas:"},
            {L"Potions", L"Pociones"},
            {L"Healing potion:", L"Poci\u00F3n curativa:"},
            {L"Undead Death:", L"De los no muertos:"},
            {L"Mentor:", L"Del mentor:"},
            {L"Viper's Antidote:", L"Ant\u00EDdoto:"},
            {L"Concentration:", L"De concentraci\u00F3n:"},
            {L"Heal hirelings:", L"Curar a los mercenarios:"},
            {L"Windows", L"Ventanas"},
            {L"Inventory:", L"Inventario:"},
            {L"Combat arts, combos:", L"Artes de combate, combos:"},
            {L"Log book:", L"Diario:"},
            {L"World map:", L"Mapa de Ancaria:"},
            {L"Overview map:", L"Vista general del mapa:"},
            {L"Over the game, while the key is held.", L"Sobre la partida, mientras mantienes la tecla."},
            {L"Party information:", L"Datos del grupo:"},
            {L"Save, options:", L"Guardar, opciones:"},
            {L"Help screen:", L"Pantalla de ayuda:"},
            {L"In the world", L"En el mundo"},
            {L"Names on the ground:", L"Nombres en el suelo:"},
            {L"While it is held. Alt goes on doing this too.", L"Mientras la mantienes. Alt tambi\u00E9n lo sigue haciendo."},
            {L"Collect everything:", L"Recoger todo:"},
            {L"Pause:", L"Pausa:"},
            {L"Quick save, quick load:", L"Guardar y cargar r\u00E1pido:"},
            {L"Zoom in, zoom out:", L"Acercar, alejar:"},
            {L"The game's own keys", L"Las teclas del juego"},
            {L"Every key back to the one it is in the original game.",
                L"Todas las teclas vuelven a ser las del juego original."},
            {L"No key", L"Ninguna"},
            {L"Middle button", L"Rat\u00F3n central"},
            {L"Mouse 4", L"Rat\u00F3n 4"},
            {L"Mouse 5", L"Rat\u00F3n 5"},
            {L"Space", L"Espacio"},
            {L"Press a key...", L"Pulsa una tecla..."},
            {L"Fights", L"Combates"},
            {L"Texts floating over the world", L"Textos que flotan sobre el mundo"},
            {L"The damage", L"El da\u00F1o"},
            {L"The color of each kind of damage", L"El color de cada tipo de da\u00F1o"},
            {L"The blows that miss", L"Los golpes que fallan"},
            {L"The word \"Miss\" over whoever a blow of yours, or a blow at you, does not hit. The game shows nothing.", L"La palabra \"Fallo\" sobre quien esquiva un golpe tuyo o sobre ti cuando un golpe no te acierta. El juego no muestra nada."},
            {L"The life you win back", L"La vida que recuperas"},
            {L"The gold", L"El oro"},
            {L"The gold you pick up.", L"El oro que recoges."},
            {L"The experience", L"La experiencia"},
            {L"The experience you earn.", L"La experiencia que ganas."},
            {L"Their size:", L"Su tama\u00F1o:"},
            {L"Large", L"Grande"},
            {L"The size of all these texts, in the game's own letters.", L"El tama\u00F1o de todos esos textos, con las letras del propio juego."},
            {L"The enemy you point at", L"El enemigo que se\u00F1alas"},
            {L"Your steps", L"Tus pasos"},
            {L"Walk all the way to where you clicked", L"Caminar hasta donde hiciste clic"},
            {L"The game's rules", L"Las reglas del juego"},
            {L"The number over whoever is struck.", L"El n\u00FAmero sobre quien recibe el golpe."},
            {L"The damage you do is yellow if physical, orange if fire, blue if magic and green if poison. A blow of several kinds shows each one's part, like 120+38. Your companions' is paler. Off: all yellow, as in the game.", L"El da\u00F1o que haces es amarillo si es f\u00EDsico, naranja si es de fuego, azul si es m\u00E1gico y verde si es de veneno. Un golpe de varios tipos muestra la parte de cada uno, como 120+38. El de tus compa\u00F1eros es m\u00E1s p\u00E1lido. Desactivado: todo amarillo, como en el juego."},
            {L"In green, what a potion, a spell or a weapon that steals life gives you. Not what comes back by itself.", L"En verde, lo que te dan una poci\u00F3n, un hechizo o un arma que roba vida. No lo que se recupera solo."},
            {L"The hero finds the whole way to where you clicked, around walls and through closed doors, which he opens, also to an enemy he attacks. Off: as in the game, he runs straight at the place and stops at the first wall.", L"El h\u00E9roe busca el camino entero hasta donde hiciste clic, rodeando paredes y pasando por puertas cerradas, que abre, tambi\u00E9n al atacar a un enemigo. Desactivado: como en el juego, corre derecho hacia el lugar y se detiene en la primera pared."},
            {L"Its life and resistances in numbers", L"Su vida y sus resistencias en n\u00FAmeros"},
            {L"The panel with its name also shows its life and its resistances in numbers, and two chances, like 83% / 35%: how often you hit it and how often it hits you. Off: the game's own panel. Needs \"Show who you point at\" on the Game page.", L"El panel con su nombre muestra tambi\u00E9n su vida y sus resistencias en n\u00FAmeros, y dos probabilidades, como 83% / 35%: cu\u00E1nto le aciertas y cu\u00E1nto te acierta. Desactivado: el panel propio del juego. Necesita \"Mostrar a qui\u00E9n se\u00F1alas\" en la p\u00E1gina Juego."},
            {L"Your combat arts", L"Tus artes de combate"},
            {L"Show their levels in the inventory", L"Mostrar sus niveles en el inventario"},
            {L"On the Combat Arts page of the inventory, each art shows its level on its picture.", L"En la p\u00E1gina de artes de combate del inventario, cada arte muestra su nivel sobre su dibujo."},
            {L"Show on the ground where they go", L"Mostrar en el suelo d\u00F3nde caen"},
            {L"While a spell or combat art that goes to a place is ready on the right mouse button, a ring under the cursor shows how far it reaches, or where your hero ends with Phase Shift, Mongoose and Time Control. It is red where it can't be made.", L"Mientras un hechizo o arte de combate que va a un lugar est\u00E1 listo en el bot\u00F3n derecho, un anillo bajo el cursor muestra hasta d\u00F3nde llega, o d\u00F3nde termina tu h\u00E9roe con Phase Shift, Mongoose y Time Control. Es rojo donde no se puede hacer."},
            {L"Items", L"Objetos"},
            {L"In the backpack", L"En la mochila"},
            {L"Color the cells by the items' quality", L"Colorear las casillas seg\u00FAn la calidad"},
            {L"In the backpack, the stash and the shops, the cells under an item are gray, blue for magic items, yellow for rare ones, gold for unique ones and green for the parts of a set. Off: all blue, as in the game. Red still marks what your hero can't use.", L"En la mochila, el ba\u00FAl y las tiendas, las casillas bajo un objeto son grises, azules si es m\u00E1gico, amarillas si es raro, doradas si es \u00FAnico y verdes si es parte de un set. Desactivado: todas azules, como en el juego. El rojo sigue marcando lo que tu h\u00E9roe no puede usar."},
            {L"On the ground", L"En el suelo"},
            {L"Describe the item you point at", L"Describir el objeto que se\u00F1alas"},
            {L"The cursor over an item on the ground shows its whole description, so that you can leave what you don't need. Off: only its name, as in the game.", L"El cursor sobre un objeto del suelo muestra su descripci\u00F3n completa, as\u00ED puedes dejar lo que no necesitas. Desactivado: solo su nombre, como en el juego."},
            {L"Show unique items and sets on the area map", L"Mostrar \u00FAnicos y sets en el mapa de la zona"},
            {L"On the map that Tab opens, a dot for each unique item (orange) and each part of a set (green) that lies on the ground where your hero has been.", L"En el mapa que abre Tab, un punto por cada objeto \u00FAnico (naranja) y cada parte de un set (verde) que haya en el suelo donde tu h\u00E9roe ya estuvo."},
            {L"A sound when one drops", L"Un sonido cuando cae uno"},
            {L"A chime when an enemy drops a unique item or a part of a set, like the one the game has for runes.", L"Un tintineo cuando un enemigo suelta un objeto \u00FAnico o una parte de un set, como el que el juego tiene para las runas."},
            {L"Sacred is already running.\n\nDo you want to start it a second time? If not, the game that runs comes to the front.", L"Sacred ya est\u00E1 abierto.\n\n\u00BFQuieres abrirlo otra vez? Si no, se muestra el juego que ya est\u00E1 abierto."},
            {L"Red edges when your health is low", L"Bordes rojos con poca vida"},
            {L"Below a quarter of your health the edges of the view turn red, the more the less you have left. They don't blink.", L"Con menos de un cuarto de tu vida, los bordes de la vista se ponen rojos, m\u00E1s cuanto menos te queda. No parpadean."},
        };
        return kSpanish;
    }
}
