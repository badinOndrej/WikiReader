#include "i18n.h"
#include "utils.h"

#include <cstring>

namespace
{
struct LangMeta
{
    const char *code;
    const char *name;
};

static const LangMeta UI_LANGS[UI_LANG_COUNT] = {
    {"en", "English"},
    {"cs", "Čeština"},
    {"sk", "Slovenčina"},
    {"de", "Deutsch"},
    {"fr", "Français"},
    {"es", "Español"},
    {"pl", "Polski"}
};

struct TrEntry
{
    const char *s[UI_LANG_COUNT]; // EN, CS, SK, DE, FR, ES, PL
};

static const TrEntry TR_TABLE[] = {
    // Common buttons & navigation
    {{"< Back", "< Zpět", "< Späť", "< Zurück", "< Retour", "< Atrás", "< Wstecz"}},
    {{"Back", "Zpět", "Späť", "Zurück", "Retour", "Atrás", "Wstecz"}},
    {{"Close", "Zavřít", "Zavrieť", "Schließen", "Fermer", "Cerrar", "Zamknij"}},
    {{"Exit", "Konec", "Koniec", "Beenden", "Quitter", "Salir", "Wyjdź"}},
    {{"Home", "Domů", "Domov", "Start", "Accueil", "Inicio", "Start"}},
    {{"Open", "Otevřít", "Otvoriť", "Öffnen", "Ouvrir", "Abrir", "Otwórz"}},
    {{"Read", "Číst", "Čítať", "Lesen", "Lire", "Leer", "Czytaj"}},
    {{"More", "Více", "Viac", "Mehr", "Plus", "Más", "Więcej"}},
    {{"Save", "Uložit", "Uložiť", "Speichern", "Enreg.", "Guardar", "Zapisz"}},
    {{"Saved", "Uloženo", "Uložené", "Gespeich.", "Enreg.", "Guardado", "Zapisano"}},
    {{"Remove", "Smazat", "Odstrániť", "Entfernen", "Suppr.", "Quitar", "Usuń"}},
    {{"Cancel", "Zrušit", "Zrušiť", "Abbrechen", "Annuler", "Cancelar", "Anuluj"}},
    {{"Refresh", "Obnovit", "Obnoviť", "Aktual.", "Actual.", "Actualizar", "Odśwież"}},
    {{"Done", "Hotovo", "Hotovo", "Fertig", "Terminé", "Listo", "Gotowe"}},
    {{"< Prev", "< Předch.", "< Predch.", "< Zurück", "< Préc.", "< Ant.", "< Poprz."}},
    {{"Next >", "Další >", "Ďalšia >", "Weiter >", "Suiv. >", "Sig. >", "Nast. >"}},
    {{"Page %d / %d", "Strana %d / %d", "Strana %d / %d", "Seite %d / %d", "Page %d / %d", "Pág. %d / %d", "Strona %d / %d"}},
    {{"%s  |  Page %d / %d", "%s  |  Strana %d / %d", "%s  |  Strana %d / %d", "%s  |  Seite %d / %d", "%s  |  Page %d / %d", "%s  |  Pág. %d / %d", "%s  |  Strona %d / %d"}},

    // Home screen & tabs
    {{"Lang: ", "Jazyk: ", "Jazyk: ", "Spr.: ", "Lang. : ", "Idioma: ", "Język: "}},
    {{"Tap to search Wikipedia...", "Klepněte pro hledání na Wikipedii...", "Klepnite pre hľadanie na Wikipédii...", "Tippen zum Suchen auf Wikipedia...", "Appuyer pour chercher sur Wikipédia...", "Toca para buscar en Wikipedia...", "Dotknij, aby szukać w Wikipedii..."}},
    {{"Search", "Hledat", "Hľadať", "Suchen", "Chercher", "Buscar", "Szukaj"}},
    {{"Results", "Výsledky", "Výsledky", "Ergebn.", "Résult.", "Result.", "Wyniki"}},
    {{"Saved (%d)", "Uložené (%d)", "Uložené (%d)", "Gespeich. (%d)", "Enreg. (%d)", "Guard. (%d)", "Zapis. (%d)"}},
    {{"History", "Historie", "História", "Verlauf", "Historique", "Historial", "Historia"}},
    {{"Random", "Náhodný", "Náhodný", "Zufall", "Aléatoire", "Aleatorio", "Losowy"}},
    {{"Settings", "Nastavení", "Nastavenia", "Einstell.", "Paramètres", "Ajustes", "Ustawienia"}},
    {{"Did you mean:  ", "Mysleli jste:  ", "Mysleli ste:  ", "Meinten Sie:  ", "Essayez avec :  ", "Quizás quiso decir:  ", "Czy chodziło o:  "}},
    {{"Exact match:  ", "Přesná shoda:  ", "Presná zhoda:  ", "Genauer Treffer:  ", "Correspondance :  ", "Coincidencia exacta:  ", "Dokładne dopasowanie:  "}},
    {{"FEATURED", "VYBRANÝ", "VYBRANÝ", "ARTIKEL", "SÉLECTION", "DESTACADO", "WYBRANY"}},
    {{"POPULAR", "POPULÁRNÍ", "POPULÁRNY", "BELIEBT", "POPULAIRE", "POPULAR", "POPULARNY"}},
    {{"Featured Article", "Článek dne", "Článok dňa", "Artikel des Tages", "Article du jour", "Artículo destacado", "Artykuł na medal"}},
    {{"Popular Today", "Dnes populární", "Dnes populárne", "Heute beliebt", "Populaire aujourd'hui", "Popular hoy", "Popularne dziś"}},
    {{"On This Day", "Tento den v historii", "Tento deň v histórii", "Was geschah am...", "Éphéméride", "Un día como hoy", "Wydarzyło się tego dnia"}},
    {{"In the News", "Aktuality", "Aktuality", "In den Nachrichten", "Actualités", "Actualidad", "Aktualności"}},
    {{"Trending Today", "Trendy dne", "Trendy dňa", "Im Trend heute", "Tendances du jour", "Tendencias de hoy", "Na czasie dziś"}},
    {{"Today on Wikipedia", "Dnes na Wikipedii", "Dnes na Wikipédii", "Heute auf Wikipedia", "Aujourd'hui sur Wikipédia", "Hoy en Wikipedia", "Dziś w Wikipedii"}},
    {{"Load Today's Feed", "Načíst dnešní přehled", "Načítať dnešný prehľad", "Heutigen Feed laden", "Charger le fil du jour", "Cargar resumen de hoy", "Wczytaj dzisiejszy przegląd"}},
    {{"Tap the search bar above to look up any Wikipedia topic,\nor tap Random to explore an article.",
      "Klepněte na vyhledávací pole výše a najděte téma na Wikipedii,\nnebo klepněte na Náhodný pro objevení článku.",
      "Klepnite na vyhľadávacie pole vyššie pre hľadanie témy,\nalebo klepnite na Náhodný pre náhodný článok.",
      "Tippen Sie oben auf die Suchleiste für einen Artikel\noder auf Zufall zum Stöbern.",
      "Appuyez sur la barre de recherche ci-dessus,\nou sur Aléatoire pour découvrir un article.",
      "Toca la barra de búsqueda arriba para buscar un tema\no toca Aleatorio para explorar.",
      "Dotknij paska wyszukiwania powyżej, aby znaleźć temat,\nlub dotknij Losowy, aby odkryć artykuł."}},
    {{"No additional full-text matches.\nTap the suggestion above.",
      "Žádné další fulltextové výsledky.\nKlepněte na návrh výše.",
      "Žiadne ďalšie výsledky.\nKlepnite na návrh vyššie.",
      "Keine weiteren Volltexttreffer.\nTippen Sie auf den Vorschlag oben.",
      "Aucun autre résultat.\nAppuyez sur la suggestion ci-dessus.",
      "Sin más resultados.\nToca la sugerencia de arriba.",
      "Brak dodatkowych wyników.\nDotknij propozycji powyżej."}},
    {{"No saved offline articles yet.\nOpen any article and tap Save to keep it offline.",
      "Zatím nemáte žádné uložené články.\nOtevřete libovolný článek a klepněte na Uložit.",
      "Zatiaľ nemáte žiadne uložené články.\nOtvorte článok a klepnite na Uložiť.",
      "Noch keine Offline-Artikel gespeichert.\nÖffnen Sie einen Artikel und tippen Sie auf Speichern.",
      "Aucun article hors ligne.\nOuvrez un article et appuyez sur Enreg.",
      "Aún no hay artículos guardados.\nAbre un artículo y toca Guardar.",
      "Brak zapisanych artykułów offline.\nOtwórz artykuł i dotknij Zapisz."}},
    {{"Your reading history is empty.",
      "Historie čtení je prázdná.",
      "História čítania je prázdna.",
      "Ihr Leseverlauf ist leer.",
      "Votre historique de lecture est vide.",
      "Tu historial de lectura está vacío.",
      "Twoja historia czytania jest pusta."}},
    {{"(No preview snippet)", "(Bez náhledu)", "(Bez náhľadu)", "(Keine Vorschau)", "(Aucun aperçu)", "(Sin vista previa)", "(Brak podglądu)"}},
    {{"Offline  |  Page %d  |  %s", "Offline  |  Str. %d  |  %s", "Offline  |  Str. %d  |  %s", "Offline  |  S. %d  |  %s", "Hors ligne  |  P. %d  |  %s", "Offline  |  Pág. %d  |  %s", "Offline  |  Str. %d  |  %s"}},

    // Article reader bar & Find bar
    {{"TOC", "Obsah", "Obsah", "Inhalt", "Somm.", "Índice", "Spis"}},
    {{"Lang", "Jazyk", "Jazyk", "Spr.", "Lang.", "Idioma", "Język"}},
    {{"Find", "Najít", "Nájsť", "Finden", "Trouver", "Buscar", "Znajdź"}},
    {{"Find: ", "Najít: ", "Nájsť: ", "Suche: ", "Trouver : ", "Buscar: ", "Znajdź: "}},
    {{"Find in article", "Najít v článku", "Nájsť v článku", "Im Artikel suchen", "Rechercher dans l'article", "Buscar en el artículo", "Znajdź w artykule"}},
    {{"No matches found in this article.",
      "V tomto článku nebyla nalezena žádná shoda.",
      "V tomto článku sa nenašla žiadna zhoda.",
      "Keine Treffer in diesem Artikel gefunden.",
      "Aucune occurrence trouvée dans cet article.",
      "No se encontraron coincidencias en este artículo.",
      "Nie znaleziono dopasowań w tym artykule."}},

    // Footnote & Dictionary popups
    {{"Reference", "Poznámka", "Poznámka", "Fußnote", "Référence", "Referencia", "Przypis"}},
    {{"Open: ", "Otevřít: ", "Otvoriť: ", "Öffnen: ", "Ouvrir : ", "Abrir: ", "Otwórz: "}},
    {{"View in References", "Zobrazit v referencích", "Zobraziť v referenciách", "In Quellen anzeigen", "Voir dans Références", "Ver en Referencias", "Pokaż w przypisach"}},
    {{"Select PocketBook Dictionary", "Vybrat slovník PocketBook", "Vybrať slovník PocketBook", "PocketBook-Wörterbuch wählen", "Choisir un dictionnaire", "Elegir diccionario PocketBook", "Wybierz słownik PocketBook"}},
    {{"Dictionary", "Slovník", "Slovník", "Wörterbuch", "Dictionnaire", "Diccionario", "Słownik"}},
    {{"(similar)", "(podobné)", "(podobné)", "(ähnlich)", "(similaire)", "(similar)", "(podobne)"}},
    {{"< Word", "< Slovo", "< Slovo", "< Wort", "< Mot", "< Pal.", "< Słowo"}},
    {{"Word >", "Slovo >", "Slovo >", "Wort >", "Mot >", "Pal. >", "Słowo >"}},
    {{"Dict", "Slovník", "Slovník", "Wörterb.", "Dico", "Dicc.", "Słownik"}},
    {{"Pg <", "Str. <", "Str. <", "S. <", "P. <", "Pág. <", "Str. <"}},
    {{"Pg >", "Str. >", "Str. >", "S. >", "P. >", "Pág. >", "Str. >"}},
    {{"No PocketBook dictionaries are installed on this device.\nYou can still search this word on Wikipedia below.",
      "V zařízení nejsou nainstalovány žádné slovníky PocketBook.\nSlovo můžete vyhledat níže na Wikipedii.",
      "V zariadení nie sú nainštalované žiadne slovníky PocketBook.\nSlovo môžete vyhľadať nižšie na Wikipédii.",
      "Auf diesem Gerät sind keine PocketBook-Wörterbücher installiert.\nSie können das Wort unten auf Wikipedia suchen.",
      "Aucun dictionnaire PocketBook n'est installé sur cet appareil.\nVous pouvez rechercher ce mot sur Wikipédia ci-dessous.",
      "No hay diccionarios de PocketBook instalados en este dispositivo.\nPuedes buscar esta palabra en Wikipedia abajo.",
      "Na urządzeniu nie zainstalowano słowników PocketBook.\nMożesz wyszukać to słowo w Wikipedii poniżej."}},

    // Overlays: TOC, Languages, Go to Page, Image Viewer
    {{"Table of Contents", "Obsah článku", "Obsah článku", "Inhaltsverzeichnis", "Table des matières", "Índice", "Spis treści"}},
    {{"Introduction", "Úvod", "Úvod", "Einleitung", "Introduction", "Introducción", "Wstęp"}},
    {{"Top of Article (Introduction)", "Začátek článku (Úvod)", "Začiatok článku (Úvod)", "Artikelanfang (Einleitung)", "Début de l'article (Introduction)", "Inicio del artículo (Introducción)", "Początek artykułu (Wstęp)"}},
    {{"Sections", "Sekce", "Sekcie", "Abschnitte", "Sections", "Secciones", "Sekcje"}},
    {{"Select Wikipedia Language", "Vybrat jazyk Wikipedie", "Vybrať jazyk Wikipédie", "Wikipedia-Sprache wählen", "Langue de Wikipédia", "Idioma de Wikipedia", "Wybierz język Wikipedii"}},
    {{"Select UI Language", "Vybrat jazyk rozhraní", "Vybrať jazyk rozhrania", "Oberflächensprache wählen", "Langue de l'interface", "Idioma de la interfaz", "Wybierz język interfejsu"}},
    {{"Read Article In Another Language", "Číst článek v jiném jazyce", "Čítať článok v inom jazyku", "Artikel in anderer Sprache lesen", "Lire dans une autre langue", "Leer en otro idioma", "Czytaj w innym języku"}},
    {{"[Active]", "[Aktivní]", "[Aktívny]", "[Aktiv]", "[Actif]", "[Activo]", "[Aktywny]"}},
    {{"Other language code (e.g. nl, pt, sv)...", "Jiný kód jazyka (např. nl, pt, sv)...", "Iný kód jazyka (napr. nl, pt, sv)...", "Anderer Sprachcode (z. B. nl, pt, sv)...", "Autre code de langue (ex. nl, pt, sv)...", "Otro código de idioma (ej. nl, pt, sv)...", "Inny kod języka (np. nl, pt, sv)..."}},
    {{"Languages", "Jazyky", "Jazyky", "Sprachen", "Langues", "Idiomas", "Języki"}},
    {{"Translations", "Překlady", "Preklady", "Übersetzungen", "Traductions", "Traducciones", "Tłumaczenia"}},
    {{"Go to Page", "Přejít na stranu", "Prejsť na stranu", "Gehe zu Seite", "Aller à la page", "Ir a la página", "Idź do strony"}},
    {{"Section: ", "Sekce: ", "Sekcia: ", "Abschnitt: ", "Section : ", "Sección: ", "Sekcja: "}},
    {{"Type Page #...", "Zadat č. strany...", "Zadať č. strany...", "Seitenzahl...", "Saisir n°...", "Escribir pág....", "Wpisz stronę..."}},
    {{"Go to Page %d", "Přejít na str. %d", "Prejsť na str. %d", "Zu Seite %d", "Aller page %d", "Ir a pág. %d", "Idź do str. %d"}},
    {{"Image Viewer", "Prohlížeč obrázků", "Prehliadač obrázkov", "Bildbetrachter", "Visionneuse", "Visor de imágenes", "Podgląd obrazu"}},
    {{"Fit", "Přizpůsobit", "Prispôsobiť", "Anpassen", "Ajuster", "Ajustar", "Dopasuj"}},
    {{"Zoom 2x", "Lupa 2×", "Lupa 2×", "Zoom 2×", "Zoom 2×", "Zoom 2×", "Powiększ 2×"}},
    {{"Pause", "Pauza", "Pauza", "Pause", "Pause", "Pausa", "Pauza"}},
    {{"Play", "Přehrát", "Prehrať", "Abspielen", "Lire", "Reprod.", "Odtwórz"}},

    // Settings screen
    {{"Reading & App Settings", "Nastavení čtení a aplikace", "Nastavenia čítania a aplikácie", "Lese- & App-Einstellungen", "Paramètres de lecture", "Ajustes de lectura y app", "Ustawienia czytania i aplikacji"}},
    {{"Font Size", "Velikost písma", "Veľkosť písma", "Schriftgröße", "Taille du texte", "Tamaño de fuente", "Rozmiar czcionki"}},
    {{"Small", "Malé", "Malé", "Klein", "Petit", "Pequeña", "Mała"}},
    {{"Medium", "Střední", "Stredné", "Mittel", "Moyen", "Media", "Średnia"}},
    {{"Large", "Velké", "Veľké", "Groß", "Grand", "Grande", "Duża"}},
    {{"Typeface", "Typ písma", "Typ písma", "Schriftart", "Police", "Tipografía", "Krój pisma"}},
    {{"Serif (Book)", "Patkové (Knižní)", "Pätkové (Knižné)", "Serifen (Buch)", "Serif (Livre)", "Serif (Libro)", "Szeryfowa"}},
    {{"Sans-Serif", "Bezpatkové", "Bezpätkové", "Serifenlos", "Sans-Serif", "Sans-Serif", "Bezszeryfowa"}},
    {{"Inline Images", "Obrázky v textu", "Obrázky v texte", "Bilder im Text", "Images intégrées", "Imágenes en texto", "Obrazy w tekście"}},
    {{"Show Images", "Zobrazit obrázky", "Zobraziť obrázky", "Bilder anzeigen", "Afficher images", "Mostrar imágenes", "Pokaż obrazy"}},
    {{"Text Only", "Pouze text", "Iba text", "Nur Text", "Texte seul", "Solo texto", "Tylko tekst"}},
    {{"References & Footnotes", "Reference a poznámky", "Referencie a poznámky", "Quellen & Fußnoten", "Références & notes", "Referencias y notas", "Przypisy i źródła"}},
    {{"Off", "Vyp", "Vyp", "Aus", "Non", "No", "Wył."}},
    {{"On", "Zap", "Zap", "Ein", "Oui", "Sí", "Wł."}},
    {{"Popups", "Okna", "Okná", "Popups", "Bulles", "Ventanas", "Okna"}},
    {{"Full", "Vše", "Všetko", "Voll", "Complet", "Todo", "Pełne"}},
    {{"Display Mode", "Režim zobrazení", "Režim zobrazenia", "Anzeigemodus", "Mode d'affichage", "Modo de pantalla", "Tryb wyświetlania"}},
    {{"Color (RGB)", "Barvy (RGB)", "Farby (RGB)", "Farbe (RGB)", "Couleur (RGB)", "Color (RGB)", "Kolor (RGB)"}},
    {{"Grayscale", "Stupně šedi", "Odtiene sivej", "Graustufen", "Niveaux de gris", "Escala de grises", "Skala szarości"}},
    {{"E-Ink Full Refresh", "Plné překreslení E-Ink", "Plné prekreslenie E-Ink", "E-Ink Vollaktualisierung", "Rafraîchissement complet", "Refresco completo E-Ink", "Pełne odświeżanie E-Ink"}},
    {{"Every", "Každou", "Každú", "Jede", "Chaque", "Cada", "Każda"}},
    {{"3 pg", "3 str.", "3 str.", "3 S.", "3 p.", "3 pág.", "3 str."}},
    {{"5 pg", "5 str.", "5 str.", "5 S.", "5 p.", "5 pág.", "5 str."}},
    {{"10 pg", "10 str.", "10 str.", "10 S.", "10 p.", "10 pág.", "10 str."}},
    {{"Never", "Nikdy", "Nikdy", "Nie", "Jamais", "Nunca", "Nigdy"}},
    {{"Top Status Bar", "Horní stavová lišta", "Horná stavová lišta", "Statusleiste oben", "Barre d'état", "Barra superior", "Górny pasek stanu"}},
    {{"Show", "Zobrazit", "Zobraziť", "Anzeigen", "Afficher", "Mostrar", "Pokaż"}},
    {{"Hide", "Skrýt", "Skryť", "Ausbl.", "Masquer", "Ocultar", "Ukryj"}},
    {{"Home Discovery", "Přehled dne", "Prehľad dňa", "Start-Feed", "Découverte", "Descubrir", "Przegląd dnia"}},
    {{"Default Wikipedia Language", "Výchozí jazyk Wikipedie", "Predvolený jazyk Wikipédie", "Standard-Wikipedia-Sprache", "Langue Wikipédia par défaut", "Idioma de Wikipedia", "Domyślny język Wikipedii"}},
    {{"UI Language", "Jazyk rozhraní", "Jazyk rozhrania", "Sprache der Oberfläche", "Langue de l'interface", "Idioma de la interfaz", "Język interfejsu"}},
    {{"Other...", "Jiný...", "Iný...", "Andere...", "Autre...", "Otro...", "Inny..."}},
    {{"Article & Storage", "Článek a úložiště", "Článok a úložisko", "Artikel & Speicher", "Article & Stockage", "Artículo y memoria", "Artykuł i pamięć"}},
    {{"Reload Current Article from Wikipedia", "Znovu načíst článek z Wikipedie", "Znova načítať článok z Wikipédie", "Aktuellen Artikel neu laden", "Recharger l'article depuis Wikipédia", "Recargar artículo desde Wikipedia", "Odśwież artykuł z Wikipedii"}},
    {{"Clear History", "Smazat historii", "Vymazať históriu", "Verlauf löschen", "Effacer historique", "Borrar historial", "Wyczyść historię"}},
    {{"Clear Unsaved Cache", "Vyčistit mezipaměť", "Vyčistiť vyrovnávaciu pamäť", "Cache leeren", "Vider le cache", "Limpiar caché", "Wyczyść pamięć podr."}},
    {{"Note: Clearing cache keeps Saved Offline articles intact.  (Display: %d-bit)",
      "Pozn.: Vyčištění mezipaměti ponechá uložené offline články.  (Displej: %d-bit)",
      "Pozn.: Vyčistenie pamäte ponechá uložené offline články.  (Displej: %d-bit)",
      "Hinweis: Gespeicherte Offline-Artikel bleiben erhalten.  (Display: %d-Bit)",
      "Note : Vider le cache conserve les articles enregistrés.  (Écran : %d bits)",
      "Nota: Limpiar caché conserva los artículos guardados.  (Pantalla: %d bits)",
      "Uwaga: Czyszczenie pamięci zachowuje zapisane artykuły.  (Ekran: %d-bit)"}},

    // Dialogs, toasts, keyboard prompts & status banners
    {{"Remove saved article", "Odstranit uložený článek", "Odstrániť uložený článok", "Artikel entfernen", "Supprimer l'article", "Quitar artículo", "Usuń zapisany artykuł"}},
    {{"Clear all reading history entries?", "Smazat celou historii čtení?", "Vymazať celú históriu čítania?", "Gesamten Leseverlauf löschen?", "Effacer tout l'historique ?", "¿Borrar todo el historial?", "Wyczyścić całą historię czytania?"}},
    {{"Reading history cleared.", "Historie čtení byla smazána.", "História čítania bola vymazaná.", "Leseverlauf gelöscht.", "Historique effacé.", "Historial borrado.", "Historia czytania wyczyszczona."}},
    {{"Clear Cache", "Vyčistit mezipaměť", "Vyčistiť vyrovnávaciu pamäť", "Cache leeren", "Vider le cache", "Limpiar caché", "Wyczyść pamięć"}},
    {{"Clear cached articles and images? Saved articles will be kept.",
      "Smazat mezipaměť článků a obrázků? Uložené články zůstanou zachovány.",
      "Vymazať mezipamäť článkov a obrázkov? Uložené články zostanú zachované.",
      "Gecachte Artikel und Bilder löschen? Gespeicherte bleiben erhalten.",
      "Vider le cache d'articles et d'images ? Les articles enregistrés restent.",
      "¿Limpiar caché de artículos e imágenes? Los guardados se conservan.",
      "Wyczyścić pamięć podręczną? Zapisane artykuły zostaną zachowane."}},
    {{"Unsaved cache cleared.", "Mezipaměť byla vyčištěna.", "Vyrovnávacia pamäť vyčistená.", "Cache geleert.", "Cache vidé.", "Caché limpiada.", "Pamięć podręczna wyczyszczona."}},
    {{"Removed from Saved", "Odstraněno z uložených", "Odstránené z uložených", "Entfernt", "Supprimé", "Eliminado", "Usunięto z zapisanych"}},
    {{"Article unmarked from Saved list.", "Článek byl odebrán ze seznamu uložených.", "Článok bol odobratý zo zoznamu uložených.", "Artikel aus Gespeichert entfernt.", "Article retiré des enregistrés.", "Artículo quitado de guardados.", "Usunięto artykuł z zapisanych."}},
    {{"Saved offline", "Uloženo offline", "Uložené offline", "Offline gespeichert", "Enregistré hors ligne", "Guardado offline", "Zapisano offline"}},
    {{"Article saved for offline reading.", "Článek uložen pro čtení offline.", "Článok uložený na čítanie offline.", "Artikel offline gespeichert.", "Article enregistré hors ligne.", "Artículo guardado sin conexión.", "Artykuł zapisany do czytania offline."}},
    {{"Search failed", "Vyhledávání selhalo", "Vyhľadávanie zlyhalo", "Suche fehlgeschlagen", "Échec de la recherche", "Error de búsqueda", "Błąd wyszukiwania"}},
    {{"No results", "Žádné výsledky", "Žiadne výsledky", "Keine Ergebnisse", "Aucun résultat", "Sin resultados", "Brak wyników"}},
    {{"No Wikipedia articles matched your query.", "Dotazu neodpovídá žádný článek na Wikipedii.", "Dopytu nezodpovedá žiadny článok.", "Keine Wikipedia-Artikel gefunden.", "Aucun article Wikipédia trouvé.", "No se encontraron artículos en Wikipedia.", "Brak artykułów w Wikipedii dla tego zapytania."}},
    {{"Random article failed", "Načtení náhodného článku selhalo", "Načítanie náhodného článku zlyhalo", "Zufallsartikel fehlgeschlagen", "Échec de l'article aléatoire", "Error al cargar artículo aleatorio", "Nie udało się pobrać losowego artykułu"}},
    {{"Could not load article", "Nepodařilo se načíst článek", "Nepodarilo sa načítať článok", "Artikel konnte nicht geladen werden", "Impossible de charger l'article", "No se pudo cargar el artículo", "Nie można wczytać artykułu"}},
    {{"Offline", "Offline", "Offline", "Offline", "Hors ligne", "Sin conexión", "Offline"}},
    {{"Could not refresh from Wikipedia. Showing cached version.",
      "Nepodařilo se aktualizovat z Wikipedie. Zobrazuje se uložená verze.",
      "Nepodarilo sa aktualizovať z Wikipédie. Zobrazuje sa uložená verzia.",
      "Aktualisierung fehlgeschlagen. Zeige zwischengespeicherte Version.",
      "Impossible d'actualiser. Affichage de la version en cache.",
      "No se pudo actualizar. Mostrando versión en caché.",
      "Nie udało się odświeżyć. Wyświetlanie wersji z pamięci."}},
    {{"Image unavailable", "Obrázek nedostupný", "Obrázok nedostupný", "Bild nicht verfügbar", "Image indisponible", "Imagen no disponible", "Obraz niedostępny"}},
    {{"This image is not cached offline.", "Tento obrázek není uložen offline.", "Tento obrázok nie je uložený offline.", "Dieses Bild ist nicht offline gespeichert.", "Cette image n'est pas en cache hors ligne.", "Esta imagen no está guardada sin conexión.", "Ten obraz nie jest zapisany offline."}},
    {{"Image error", "Chyba obrázku", "Chyba obrázka", "Bildfehler", "Erreur d'image", "Error de imagen", "Błąd obrazu"}},
    {{"Could not decode image.", "Obrázek nelze dekódovat.", "Obrázok sa nepodarilo dekódovať.", "Bild konnte nicht dekodiert werden.", "Impossible de décoder l'image.", "No se pudo decodificar la imagen.", "Nie można zdekodować obrazu."}},
    {{"Language set", "Jazyk nastaven", "Jazyk nastavený", "Sprache eingestellt", "Langue définie", "Idioma establecido", "Ustawiono język"}},
    {{"Discovery feed unavailable", "Přehled dne nedostupný", "Prehľad dňa nedostupný", "Feed nicht verfügbar", "Fil indisponible", "Resumen no disponible", "Przegląd dnia niedostępny"}},
    {{"Search Wikipedia", "Hledat na Wikipedii", "Hľadať na Wikipédii", "Wikipedia durchsuchen", "Chercher sur Wikipédia", "Buscar en Wikipedia", "Szukaj w Wikipedii"}},
    {{"Wikipedia language code (e.g. en, cs, de)", "Kód jazyka Wikipedie (např. en, cs, de)", "Kód jazyka Wikipédie (napr. en, cs, de)", "Wikipedia-Sprachcode (z. B. en, cs, de)", "Code langue Wikipédia (ex. en, cs, de)", "Código de idioma Wikipedia (ej. en, cs, de)", "Kod języka Wikipedii (np. en, cs, de)"}},
    {{"Loading high-resolution image...", "Načítání obrázku ve vysokém rozlišení...", "Načítanie obrázka vo vysokom rozlíšení...", "Lade hochauflösendes Bild...", "Chargement de l'image HD...", "Cargando imagen en alta resolución...", "Wczytywanie obrazu HD..."}},
    {{"Loading image...", "Načítání obrázku...", "Načítanie obrázka...", "Bild wird geladen...", "Chargement de l'image...", "Cargando imagen...", "Wczytywanie obrazu..."}},
    {{"Loading image %d / %d...", "Načítání obrázku %d / %d...", "Načítanie obrázka %d / %d...", "Lade Bild %d / %d...", "Chargement image %d / %d...", "Cargando imagen %d / %d...", "Wczytywanie obrazu %d / %d..."}},
    {{"[Image unavailable]", "[Obrázek nedostupný]", "[Obrázok nedostupný]", "[Bild nicht verfügbar]", "[Image indisponible]", "[Imagen no disponible]", "[Obraz niedostępny]"}}
};

static const size_t TR_TABLE_SIZE = sizeof(TR_TABLE) / sizeof(TR_TABLE[0]);
static int g_active_lang = UI_LANG_EN;
} // namespace

void i18n_set_lang(const std::string &code)
{
    std::string c = to_lower_ascii(trim_whitespace(code));
    for (int i = 0; i < UI_LANG_COUNT; i++)
    {
        if (c == UI_LANGS[i].code)
        {
            g_active_lang = i;
            return;
        }
    }
    g_active_lang = UI_LANG_EN;
}

std::string i18n_get_lang_code()
{
    return UI_LANGS[g_active_lang].code;
}

int i18n_get_lang_index()
{
    return g_active_lang;
}

int i18n_lang_count()
{
    return UI_LANG_COUNT;
}

const char *i18n_lang_code(int idx)
{
    if (idx < 0 || idx >= UI_LANG_COUNT) return "en";
    return UI_LANGS[idx].code;
}

const char *i18n_lang_name(int idx)
{
    if (idx < 0 || idx >= UI_LANG_COUNT) return "English";
    return UI_LANGS[idx].name;
}

const char *tr(const char *en_key)
{
    if (!en_key || !en_key[0]) return "";
    if (g_active_lang == UI_LANG_EN) return en_key;
    for (size_t i = 0; i < TR_TABLE_SIZE; i++)
    {
        if (strcmp(TR_TABLE[i].s[UI_LANG_EN], en_key) == 0)
        {
            const char *val = TR_TABLE[i].s[g_active_lang];
            return (val && val[0]) ? val : en_key;
        }
    }
    return en_key;
}
