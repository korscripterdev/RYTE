# Erste Schritte

RYTE ist ein nativer Code-Editor. Alles ist eingebaut – es gibt keine Erweiterungen zu installieren.

- **Ordner öffnen**: Datei › Ordner öffnen… (Strg+K Strg+O), einen Ordner auf das Fenster ziehen oder unter *Zuletzt verwendet* auf der Willkommensseite wählen. Der Ordner wird zum Arbeitsbereich: Explorer, Suche, Git, Sprachserver, Build-Werkzeuge und Terminal arbeiten darin.
- **Datei öffnen**: im Explorer anklicken, Schnell öffnen (Strg+P), Datei › Datei öffnen… (Strg+O) oder auf das Fenster ziehen.
- **Befehle finden**: Die Befehlspalette (Strg+Umschalt+P) listet alle Befehle mit Tastenkürzel. Ein paar Buchstaben filtern die Liste.
- **Alles anpassen**: Einstellungen (Strg+,) enthält jede Option; das Theme Studio ändert das Aussehen.
- RYTE merkt sich Ordner, Dateien, Layout und Fenstergröße und stellt sie beim nächsten Start wieder her (*Einstellungen › Workbench › Sitzung wiederherstellen*).

## Dateien öffnen

| Was Sie öffnen | Wo es geöffnet wird |
|---|---|
| Quellcode und Text | Der Code-Editor mit Hervorhebung für über 350 Sprachen |
| Bilder (png, jpg, gif, bmp, webp, ico, icns, tiff, tga…) | Die Bildanzeige |
| SVG | Du wählst: Bildbetrachter oder Code-Editor (*Dateien › SVG-Dateien öffnen*). Per Rechtsklick wechselst du mit **Als Code öffnen** / **Als Bild öffnen** |
| PDF | Der PDF-Betrachter |
| Schriftarten (ttf, otf, ttc, woff, woff2) | Die Schriftartenanzeige |
| Audio (mp3, wav, ogg, opus, flac, aac, m4a, wma, aiff…) | Der Audioplayer |
| Video (mp4, mkv, webm, avi, mov, wmv, flv, mpg…) | Der Videoplayer |
| Binäre oder unlesbare Dateien | Eine Hinweisseite mit **Trotzdem öffnen** |

Dateien, die größer als *Dateien › Größte zu öffnende Datei* sind, werden nicht als Text geöffnet.

# Workbench und Layout

Das Fenster besteht aus abgerundeten Panels:

- **Aktivitätsleiste** (ganz links): Explorer, Suche, Quellcodeverwaltung, Projekt, Ausführen und Debuggen, unten Theme Studio und Einstellungen. Ein erneuter Klick auf das aktive Symbol blendet die Seitenleiste aus.
- **Primäre Seitenleiste**: zeigt die in der Aktivitätsleiste gewählte Ansicht.
- **Editorbereich**: Tabs der geöffneten Dateien. Mit Strg+\ teilen, um Dateien nebeneinander zu sehen; jeder Teil ist eine *Editorgruppe*.
- **Sekundäre Seitenleiste**: die Gliederung der aktuellen Datei.
- **Panel**: Terminal, Ausgabe, Probleme, Verweise und Debugkonsole.
- **Statusleiste**: Git-Branch, Probleme, Cursorposition, Einrückung, Codierung, Sprache, Python-Interpreter, Sprachserverstatus und Design. Ein Klick auf einen Eintrag öffnet die passende Aktion.

## Layout-Schaltflächen

Die vier Schaltflächen oben rechts blenden die primäre Seitenleiste (Strg+B), das Panel (Strg+J) und die sekundäre Seitenleiste (Strg+Alt+B) ein und aus. Die erste öffnet **Layout anpassen**: jeden Teil ein- oder ausblenden, Seitenleiste links oder rechts, Panel unten, links oder rechts, Zen-Modus (Strg+K Z) und Vollbild (F11).

## Tabs

Tabs lassen sich per Ziehen umsortieren. Rechtsklick: Schließen, Andere schließen, Rechts teilen, Pfad kopieren und Im Explorer anzeigen. Ein Punkt (●) markiert ungespeicherte Änderungen. Strg+Tab und Strg+Umschalt+Tab wechseln, Strg+W schließt.

Ctrl+K Ctrl+W schließt alle Editoren, Ctrl+K U die gespeicherten. **Ctrl+Shift+T** öffnet den zuletzt geschlossenen Editor erneut. **Ctrl+R** (Zuletzt geöffnet) listet zuletzt verwendete Ordner und Dateien; Datei › Neues Fenster (Ctrl+Shift+N) öffnet ein weiteres Fenster.

## Befehlspalette und Schnell öffnen

- **Strg+P** — Datei nach Namen finden. `:` und eine Zahl springen zu einer Zeile.
- **Strg+Umschalt+P** — beliebigen Befehl ausführen.
- **Strg+Umschalt+O** — zu einem Symbol (Funktion, Klasse…) der aktuellen Datei springen.
- **Strg+G** — zu einer Zeile gehen.

Das Suchfeld oben im Fenster (*Befehlscenter*) öffnet ebenfalls Schnell öffnen.

# Explorer

- Ein Klick auf einen Ordner öffnet ihn – sein Pfeil dreht sich nach unten –, ein weiterer Klick schließt ihn.
- Ein Klick öffnet eine Datei (oder Doppelklick, siehe *Explorer › Mit einem Klick öffnen*).
- Rechtsklick: Neue Datei, Neuer Ordner, Umbenennen, In den Papierkorb verschieben, Pfad kopieren, Relativen Pfad kopieren, Im Datei-Explorer/Finder anzeigen und Im Terminal öffnen.
- Dateien und Ordner per Ziehen verschieben (mit abschaltbarer Bestätigung).
- Dateinamen zeigen ihren Zustand wie in VS Code: **rot** bei Fehlern, **gelb** bei Warnungen, sonst die Git-Farbe. Ein Badge hinter dem Namen zeigt die Anzahl der Probleme und den Git-Buchstaben — **M** geändert, **U** nicht verfolgt, **A** hinzugefügt, **D** gelöscht, **R** umbenannt, **!** Konflikt (z. B. `2, M`). Ordner erhalten einen Punkt und die Farbe ihres Inhalts. Geöffnete Editoren und Editor-Tabs verwenden dieselben Farben (*Explorer › Dekorations-Badges*, *Probleme › Probleme an Dateinamen*, *Workbench › Dekorationsfarben / -Badges für Tabs*).
- Versteckte Dateien, ausgeschlossene Namen (*Dateien › Ausschließen*, Platzhalter erlaubt), Sortierung, Symbole, Einrückung und Zeilenabstand: Einstellungen › Explorer.

- **GEÖFFNETE EDITOREN** (über dem Ordner) listet die geöffneten Dateien nach Editorgruppe; ● kennzeichnet ungespeicherte, × schließt sie.
- **ZEITACHSE** (unter dem Ordner) zeigt den lokalen Verlauf und die Git-Commits der aktiven Datei. Klicke auf einen Eintrag, um ihn mit der aktuellen Datei zu vergleichen; Rechtsklick stellt ihn wieder her.
- Rechtsklick auf eine Datei › **Für Vergleich auswählen**, dann Rechtsklick auf eine andere › **Mit '…' vergleichen** öffnet beide im Diff-Editor.

**Multi-Root-Arbeitsbereiche**: *Datei › Ordner zum Arbeitsbereich hinzufügen…* bringt mehrere Ordner in ein Fenster (oder öffnen Sie mehrere Ordner auf einmal bzw. eine VS-Code-`.code-workspace`-Datei mit *Arbeitsbereich aus Datei öffnen…*). Jeder Ordner bekommt einen eigenen Baum mit Kopfzeile; ein Rechtsklick darauf fügt Ordner hinzu oder entfernt sie, sucht im Ordner oder öffnet ein Terminal. *Arbeitsbereich speichern unter…* schreibt eine `.code-workspace`-Datei; Suche, Schnellöffnen und Such-Editor umfassen alle Ordner.

# Code bearbeiten

## Grundlagen

Rückgängig Strg+Z, Wiederholen Strg+Y, Ausschneiden/Kopieren/Einfügen Strg+X/C/V. Ohne Auswahl betreffen Ausschneiden und Kopieren die ganze Zeile. Tab und Umschalt+Tab rücken markierte Zeilen ein und aus.

- **Zeile verschieben**: Alt+Oben / Alt+Unten. **Zeile kopieren**: Umschalt+Alt+Unten. **Zeile löschen**: Strg+Umschalt+K.
- **Kommentieren**: Strg+/ schaltet Zeilenkommentare um, Umschalt+Alt+A einen Blockkommentar – im Stil der Sprache.
- **Automatisches Schließen**: Klammern und Anführungszeichen schließen sich selbst; das schließende Zeichen wird übersprungen; Rücktaste zwischen einem Paar löscht beide; eine Klammer mit Auswahl umschließt diese.
- **Automatisches Einrücken**: Eingabe behält die Einrückung bei und rückt nach `{` oder `:` ein; `}` rückt sich selbst aus.
- Die **Einrückung** wird beim Öffnen erkannt (Tabs oder Leerzeichen und deren Breite).
- **Umwandeln**: Menü Bearbeiten › Großbuchstaben, Kleinbuchstaben, Anfangsbuchstaben groß, Zeilen sortieren.
- **Dokument formatieren** (Umschalt+Alt+F) nutzt den Sprachserver; *Beim Speichern formatieren* tut dies bei jedem Speichern.

## Mehrere Cursor und Auswahlen

- Alt+Klick fügt einen Cursor hinzu (oder Strg+Klick, siehe *Mehrfachcursor-Zusatztaste*).
- Strg+Alt+Oben / Unten fügt einen Cursor in der Zeile darüber oder darunter hinzu.
- Strg+D wählt das nächste Vorkommen aus; Strg+Umschalt+L wählt alle aus.
- **Alt+Umschalt+Ziehen** erstellt eine rechteckige (Spalten-)Auswahl.
- Eingaben wirken an jedem Cursor. Esc kehrt zu einem Cursor zurück.

## Suchen und Ersetzen

Strg+F öffnet die Suchleiste, Strg+H fügt Ersetzen hinzu. *Groß-/Kleinschreibung beachten* (Aa) und *Regulärer Ausdruck* (.*) lassen sich umschalten. Eingabe springt zum nächsten, Umschalt+Eingabe zum vorherigen Treffer. Alle Treffer werden hervorgehoben und gezählt. Im ganzen Arbeitsbereich sucht Strg+Umschalt+F.

## Falten, Minimap und Hilfslinien

- Pfeile am Rand anklicken oder Strg+Umschalt+[ und Strg+Umschalt+] zum Ein- und Ausklappen; Strg+K Strg+0 klappt alles ein, Strg+K Strg+J alles aus.
- Die Minimap rechts zeigt die ganze Datei; klicken oder ziehen zum Scrollen.
- Einrückungshilfslinien, Lineale, sichtbarer Leerraum, Zeilennummern (normal, relativ, alle 10 Zeilen) und die Hervorhebung der aktuellen Zeile: Einstellungen › Editor.

## Zoom

Strg+= und Strg+- ändern die Schriftgröße des Editors, Strg+0 setzt sie zurück. Strg+Mausrad tut dasselbe. Alt+Mausrad scrollt schneller.

## Auswahl, Zeilen und Klammern

- **Auswahl erweitern / verkleinern** (Shift+Alt+Right / Left) vergrößert die Auswahl auf Wort, Zeichenfolge, Klammern, Zeile und Block. **Zeile auswählen** ist Ctrl+L.
- **Zeile nach oben / unten kopieren** (Shift+Alt+Up / Down), **Zeile unterhalb / oberhalb einfügen** (Ctrl+Enter / Ctrl+Shift+Enter), **Zeilen verknüpfen**, **Auswahl duplizieren**.
- Bearbeiten › **Zeilen**: auf- oder absteigend sortieren, umkehren, Duplikate löschen, nachgestellte Leerzeichen entfernen, Einzug in Leerzeichen oder Tabstopps konvertieren.
- Bearbeiten › **Umwandeln**: GROSS, klein, Titel, snake_case, camelCase, PascalCase und kebab-case.
- **Gehe zu Klammer** (Ctrl+Shift+\) springt zur passenden Klammer; *Bis zur Klammer auswählen* markiert ihren Inhalt. *Spaltenauswahlmodus umschalten* macht Maus- und Umschalt+Pfeil-Auswahlen rechteckig.

## Emmet

Tippe in HTML-, CSS- und ähnlichen Dateien eine Abkürzung und drücke **Tab**: `ul>li.item$*3` wird zu einer Liste mit drei Einträgen, `!` zu einer HTML-Seite, `.box` zu einem div, `m10` zu `margin: 10px;`. Unterstützt `>`, `+`, `^`, `*N`, `$`-Nummerierung, `#id`, `.class`, `[attr]`, `{text}`, Gruppen und `lorem`. Abschalten mit *Emmet: Mit Tab erweitern*.

## Fixierter Bildlauf und Klammerfarben

Beim Scrollen bleiben die Zeilen, die die aktuelle Klasse, Funktion und Blöcke öffnen, oben im Editor stehen; ein Klick springt dorthin (*Fixierter Bildlauf*). Klammern werden nach Verschachtelungstiefe gefärbt, schließende Klammern ohne Gegenstück als Fehler angezeigt (*Farbgebung für Klammerpaare*).

## Codierungen, Zeilenenden und EditorConfig

- Klicke in der Statusleiste auf die Codierung für **Mit Codierung erneut öffnen** oder **Mit Codierung speichern**: UTF-8, UTF-8 mit BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 und mehr. Mit *Codierung erraten* werden Dateien, die kein gültiges UTF-8 sind, mit der Systemcodierung geöffnet.
- Klicke auf LF/CRLF, um die Zeilenenden zu ändern, und auf den Einzug, um zwischen Tabstopps und Leerzeichen zu wechseln, die Größe zu ändern oder ihn neu zu erkennen.
- **.editorconfig**-Dateien werden befolgt: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` und `insert_final_newline` (*Dateien › EditorConfig*).

# Menü Werkzeuge

Das Menü **Werkzeuge** bündelt mehr als 200 Hilfsfunktionen. Die meisten arbeiten mit der Auswahl; ohne Auswahl verwenden sie je nach Werkzeug das Wort, die Zeile oder das ganze Dokument. Jedes Werkzeug steht auch in der Befehlspalette (Ctrl+Umschalt+P) und kann unter Tastenkombinationen eine Taste bekommen.

- **Groß-/Kleinschreibung**: CONSTANT_CASE, dot.case, path/case, Train-Case, flatcase, Satzschreibweise, tauschen, ersten Buchstaben groß oder klein (die gängigen stehen unter Bearbeiten › Umwandeln).
- **Kodieren / Dekodieren**: Base64, URL, HTML-Entitäten, JSON-Zeichenfolgen, `\uXXXX`, Hexadezimal, ROT13, Maskieren regulärer Ausdrücke und JWT-Dekodierung.
- **Hash**: MD5, SHA-1, SHA-256, SHA-512, SHA3-256 und CRC32 der Auswahl.
- **Einfügen**: UUID, Datum und Uhrzeit, Unix-Zeitstempel, Zufallszahlen, -zeichenfolgen und Passwörter, Lorem Ipsum, laufende Nummern (eine pro Cursor), Dateiname oder -pfad, Kommentarbanner; Umwandlung Zeitstempel ↔ Datum.
- **Zeilen**: sortieren (ohne Groß-/Kleinschreibung, natürlich mit Zahlen, nach Länge), mischen, Leerzeilen entfernen, nummerieren, Präfix oder Suffix hinzufügen, mit Trennzeichen verbinden oder teilen, Zeilen mit einem Text behalten oder löschen, Debug-Anweisungen (`console.log`, `print`…) löschen, Duplikate zählen, an `=` oder beliebigem Text ausrichten, umkehren, Wörter sortieren, Absätze am Lineal umbrechen oder zusammenführen.
- **Leerzeichen und Unicode**: kürzen, Leerzeichen zusammenfassen, NFC-Normalisierung, Akzente oder unsichtbare Zeichen entfernen, Vollbreite ↔ Halbbreite, gerade Anführungszeichen, Zeichencodes und Auswahlstatistik.
- **JSON / CSV / XML**: JSON formatieren, minimieren oder sortieren (beim Formatieren bleibt die Reihenfolge der Schlüssel), JSON → YAML, CSV ↔ JSON, CSV → Markdown-Tabelle, TSV ↔ CSV, XML und CSS formatieren oder minimieren, SQL-Schlüsselwörter großschreiben, Abfragezeichenfolge → JSON.
- **Zahlen und Einheiten**: Ausdruck berechnen (`2*(3+4)` oder `sqrt(2)`), Summe und Durchschnitt, Dezimal ↔ Hexadezimal / Binär / Oktal, px ↔ rem, Hex-Farbe ↔ rgb().
- **Markdown**: Fett, Kursiv, Durchgestrichen und Code umschalten, Links, Bilder, Überschriften, Listen, Aufgabenlisten, Zitate, Tabellen (einfügen und formatieren) und ein Inhaltsverzeichnis.
- **Bearbeitung**: Zahl am Cursor erhöhen oder verringern (Ctrl+Alt+= / Ctrl+Alt+-), Cursor an Zeilenenden (Umschalt+Alt+I), Cursor rückgängig (Ctrl+U), Wort oder Absatz auswählen, alles links oder rechts löschen, Zeichen vertauschen, Dokumentationskommentar für die Funktion darunter einfügen (Ctrl+Alt+D), Farbe wählen, **aus dem Zwischenablageverlauf einfügen** (Ctrl+Alt+V), als JSON-Zeichenfolge einfügen und Symbole einfügen.
- **Lesezeichen**: umschalten (Ctrl+Alt+K), nächstes (Ctrl+Alt+L), vorheriges (Ctrl+Alt+J), alle auflisten und löschen. Lesezeichen erscheinen als Band am Rand und wandern mit dem Text.
- **HTML und Emmet**: die Auswahl mit einer Abkürzung umschließen (`ul>li*` umschließt jede Zeile), einen Tag entfernen, zum passenden Tag springen und ein Tag-Paar umbenennen. `>` schließt den Tag, und beim Umbenennen eines öffnenden Tags wird der schließende beim Tippen mit umbenannt.
- **Navigation**: Zurück / Vorwärts (Alt+Links / Alt+Rechts) zu den Stellen, an die du gesprungen bist, zur letzten Bearbeitungsposition (Ctrl+K Ctrl+Q), nächstes oder vorheriges Vorkommen der Auswahl suchen (Ctrl+F3 / Ctrl+Umschalt+F3), Pfad oder Link am Cursor öffnen und TODO / FIXME-Kommentare suchen.
- **Editor-Tabs**: Editoren rechts oder links schließen, einen Tab anheften (er bleibt, wenn andere geschlossen werden), Tabs verschieben, den Editor maximieren.
- **Dateien**: aktive Datei duplizieren, umbenennen oder löschen, neue Datei aus der Auswahl oder mit einer Sprache, ohne Formatierung speichern (Ctrl+K S), Dateinamen, einen Zeilenverweis (`Pfad:Zeile`) oder einen Markdown-Codeblock kopieren, Dateistatistik.
- **Git**: Branch-Namen kopieren, die URL der Datei auf GitHub / GitLab kopieren oder öffnen, alles stagen, unstagen oder verwerfen, den letzten Commit rückgängig machen oder ergänzen, synchronisieren, Fetch und Prune, Tags erstellen, löschen und pushen, Branches mergen, rebasen, löschen oder umbenennen, zu `.gitignore` hinzufügen, Commit-Graph und Dateiverlauf.
- **Umschalter**: schnell Leerzeichen, Zeilennummern, Inlay-Hinweise, automatisches Speichern, fixierten Bildlauf, Klammerfarben, Inline-Vorschläge, CodeLens, semantische Hervorhebung, Einzugsführungslinien, Farbdekoratoren, Hervorhebung nachgestellter Leerzeichen und TODOs, Schreibmaschinen-Bildlauf, Formatieren beim Speichern, automatisches Schließen von Tags, verknüpfte Tag-Bearbeitung, Wortanzahl und Schreibschutz umschalten.

**Dekorationen** (Einstellungen › Editor): `#hex`- und `rgb()`-Farben werden in ihrer Farbe unterstrichen, TODO / FIXME / NOTE in Kommentaren hervorgehoben, nachgestellte Leerzeichen können schattiert, Einzugsführungslinien regenbogenfarben werden, und der Schreibmaschinen-Bildlauf hält die Cursorzeile in der Mitte.

# Dateien vergleichen

Der Diff-Editor zeigt zwei Versionen nebeneinander und hebt geänderte Zeilen und Zeichen hervor; F7 und Umschalt+F7 springen zur nächsten und vorherigen Änderung. Die rechte Seite ist bearbeitbar, wenn sie eine Datei ist. Öffnen über:

- Datei › **Vergleichen**: die aktive Datei mit ihrer gespeicherten Version (Ctrl+K D), mit der Zwischenablage (Ctrl+K C) oder mit einer anderen Datei.
- Quellcodeverwaltung: Klick auf eine geänderte Datei (Arbeitsstruktur oder gestaged).
- Explorer: *Für Vergleich auswählen* und *Mit '…' vergleichen*; Einträge der Zeitachse.

*Diff-Editor › Führende/nachgestellte Leerzeichen ignorieren* blendet reine Leerzeichenänderungen aus.

# Tastenkombinationen

**Ctrl+K Ctrl+S** öffnet den Editor für Tastenkombinationen. Suche nach Befehlsname oder Taste, oder klicke auf **Tasten aufzeichnen** und drücke eine Kombination, um zu sehen, was sie verwendet. Doppelklicke auf einen Befehl (oder Rechtsklick › Tastenzuordnung ändern) und drücke bis zu zwei Akkorde wie Ctrl+K Ctrl+X; Konflikte werden vor dem Bestätigen angezeigt. Per Rechtsklick kannst du Zuordnungen hinzufügen, entfernen, zurücksetzen oder die Befehls-ID kopieren. Deine Zuordnungen werden in `keybindings.json` gespeichert (*Tastenkombinationen öffnen (JSON)*), im selben Format wie VS Code; ein `-` vor dem Befehl entfernt eine eingebaute Taste.

# Lokaler Verlauf

Bei jedem Speichern behält RYTE eine Kopie der Datei. Der Abschnitt ZEITACHSE im Explorer listet diese Kopien zusammen mit den Git-Commits der Datei: Klick vergleicht, Rechtsklick stellt wieder her oder löscht den Verlauf. Anzahl der Kopien und maximale Dateigröße findest du unter Einstellungen › Dateien (*Lokaler Verlauf*).

# Code-Intelligenz

RYTE startet für bekannte Sprachen einen Sprachserver und lädt ihn beim ersten Bedarf herunter:

| Sprache | Server |
|---|---|
| C, C++, Objective-C | clangd |
| Python | basedpyright |
| C# | csharp-ls |
| Java | Eclipse JDT LS (benötigt ein JDK) |
| Kotlin | Kotlin Language Server |

Mit laufendem Server erhalten Sie:

- **Vervollständigung** beim Tippen und mit Strg+Leertaste, inklusive Snippets.
- **Signaturhilfe** beim Eingeben von Argumenten.
- **Hover-Informationen**, wenn die Maus auf Code ruht.
- **Diagnosen**: Fehler und Warnungen werden unterstrichen, am Rand markiert und im Problems-Panel (Strg+Umschalt+M) aufgelistet. F8 springt zum nächsten.
- **Gehe zu Definition** (F12 oder Strg+Klick), **Alle Verweise suchen** (Umschalt+F12), **Symbol umbenennen** (F2) und **Schnellkorrektur** (Strg+.).
- **Gliederung** und **Breadcrumbs**.

Die Statusleiste zeigt den Zustand jedes Servers. *Ausführen › Sprachserver neu starten* startet ihn neu. Unter Einstellungen › Sprachserver lassen sich Server abschalten, eigene Programme angeben oder Argumente übergeben. Ohne Server schlägt RYTE trotzdem Wörter aus dem Dokument und Schlüsselwörter vor.

- **Gehe zu Deklaration**, **Gehe zu Typdefinition** und **Gehe zu Implementierungen** (Ctrl+F12) stehen im Menü Gehe zu und im Kontextmenü des Editors.

**Semantische Hervorhebung, Inlay-Hinweise und CodeLens**: Mit einem Sprachserver werden Namen nach ihrer Art gefärbt (Typen, Funktionen, Makros, veraltete Symbole durchgestrichen), Parameternamen und abgeleitete Typen erscheinen als kleine graue Hinweise im Code, und CodeLens (Verweise, Implementierungen, Ausführen) erscheinen nach Deklarationen – ein Klick führt sie aus. **Aufruf- und Typhierarchie**: *Gehe zu › Aufrufhierarchie anzeigen* (Umschalt+Alt+H) listet die Aufrufer der Funktion unter dem Cursor im Bereich *Hierarchie*; die Schaltfläche wechselt zu den Aufrufen, die sie selbst macht. *Typhierarchie anzeigen* zeigt Ober- und Untertypen. *Zu Symbol im Arbeitsbereich wechseln…* (Strg+T) durchsucht alle Symbole, die der Sprachserver kennt. Alles lässt sich unter Einstellungen › Editor abschalten.

## IntelliSense

Die Vorschlagsliste öffnet sich beim Tippen (oder mit Ctrl+Leertaste) und **passt unscharf**: Tippe die Buchstaben eines Namens in der richtigen Reihenfolge — `gEBI` findet `getElementById`, `calT` findet `calculateTotal`. Passende Buchstaben werden hervorgehoben, der beste Treffer steht oben.

- Ein Symbol zeigt, was ein Vorschlag ist: **m** Methode, **f** Funktion, **v** Variable, **C** Klasse, **I** Schnittstelle, **k** Schlüsselwort, **s** Snippet, **p** Eigenschaft usw.
- Das Feld neben der Liste zeigt Signatur und Dokumentation des ausgewählten Eintrags; Ctrl+Leertaste blendet es ein oder aus.
- **Tab** oder **Enter** fügt die Auswahl ein; Escape schließt die Liste. Vom Sprachserver genannte Zeichen (wie `.` oder `(`) fügen sie ebenfalls ein und werden danach getippt.
- Vorschläge, die einen Import brauchen, fügen die Importzeile gleich mit ein (Auto-Import).
- Der Rest des ausgewählten Vorschlags wird grau im Editor angezeigt (*Vorschlagsvorschau*); *Vorschlagsauswahl* kann den zuletzt verwendeten wählen.
- In einer Zeichenfolge, die wie ein Pfad aussieht (`"./"`, `"../src/"`), werden die Dateien und Ordner dort vorgeschlagen.
- Ohne Sprachserver schlägt RYTE Namen aus den geöffneten Dateien derselben Sprache vor und schätzt, ob es Funktionen, Klassen, Variablen oder Eigenschaften sind; nach `.` kommen Member zuerst.

Jetzt gibt es Sprachserver für JavaScript und TypeScript (typescript-language-server), HTML, CSS / SCSS und JSON (vscode-langservers-extracted), Bash, YAML, PHP (Intelephense) und Dockerfile — sie brauchen Node.js — sowie für Go (gopls, braucht Go), Rust (rust-analyzer), Lua (lua-language-server) und Swift, Dart und Zig, wenn deren Werkzeuge installiert sind. Wie die anderen werden sie im PATH gesucht oder bei der ersten Verwendung heruntergeladen.

**Definition einsehen** (Alt+F12) zeigt die Definition in einem Feld unter der Zeile, ohne die Datei zu verlassen; Enter öffnet sie, Escape schließt das Feld. **Auswahl formatieren** (Ctrl+K Ctrl+F) und **Importe organisieren** (Umschalt+Alt+O) nutzen den Sprachserver.

## Inline-Vorschläge

Beim Tippen zeigt RYTE, was wahrscheinlich als Nächstes kommt, als **grauen Geistertext** hinter dem Cursor:

- **Tab** übernimmt ihn, **Ctrl+Rechts** übernimmt das nächste Wort, **Escape** blendet ihn aus.
- **Alt+]** und **Alt+[** wechseln zwischen mehreren Vorschlägen (angezeigt als 1/3); **Alt+\\** fordert sofort einen an.
- Wer dieselben Zeichen tippt, behält den Rest des Vorschlags.

Die Vorschläge stammen aus dem Code selbst — ohne Internet: eine Zeile, die ein nahes Muster mit geänderten Namen wiederholt (mit `user.age = 4;` darüber schlägt `user.email =` ` 4;` vor), ganze Blöcke, die sich wiederholen, und ein kleines Modell, das aus den geöffneten Dateien lernt. Sprachserver mit Inline-Vervollständigung werden ebenfalls gefragt.

**KI-Vorschläge (optional)**: Wähle unter Einstellungen › KI **Claude** (Anthropic-API-Schlüssel eingeben; der Code um den Cursor wird an Anthropic gesendet) oder **Ollama** (ein Code-Modell auf deinem Computer; nichts verlässt ihn). KI-Vorschläge erscheinen nach einer kurzen Pause und stehen an erster Stelle.

## Sprachen und Snippets

Die Hervorhebung umfasst über 350 Sprachen. Die Sprache der aktuellen Datei ändern Sie mit Strg+K M oder per Klick auf die Sprache in der Statusleiste. Snippets erscheinen in der Vorschlagsliste und werden mit Tab erweitert.

Nach dem Einfügen eines Snippets wechseln **Tab** und **Umschalt+Tab** zwischen seinen Platzhaltern (`$1`, `$2` … `$0`), **Escape** verlässt es; ein mehrfach verwendeter Platzhalter ändert sich überall gleichzeitig, und Auswahlen `${1|a,b|}` öffnen eine Liste. Snippets können Variablen wie `$TM_FILENAME`, `$TM_SELECTED_TEXT`, `$CLIPBOARD`, `$CURRENT_YEAR` und `$UUID` verwenden.

**Tab-Vervollständigung**: Ist keine Vorschlagsliste offen, fügt Tab nach einem Wort den besten Treffer ein — ein exaktes Snippet-Präfix, sonst einen Vorschlag des Sprachservers, ein nahes Wort aus der Datei oder ein Schlüsselwort (*Editor › Tab-Vervollständigung*: bester Treffer / nur Snippets / aus).

**Eigene Snippets**: Legen Sie VS-Code-Snippet-Dateien in den Ordner `snippets` neben `settings.json` — `<Sprache>.json` oder `*.code-snippets` mit optionalem `"scope": "cpp,python"` — oder in den Ordner `.vscode` des Projekts. Änderungen werden innerhalb weniger Sekunden übernommen. *Datei › Benutzer-Snippets konfigurieren* öffnet oder erstellt diese Dateien: eine pro Sprache, eine globale `.code-snippets`-Datei oder eine für das Projekt.

RYTE bringt rund 470 Snippets für etwa 40 Sprachen mit: C, C++, C#, Java, Kotlin, Python, JavaScript, TypeScript, React (JSX / TSX), Go, Rust, Swift, Dart, Lua, Ruby, PHP, Shell, PowerShell, HTML, CSS, SCSS, SQL, Markdown, Dockerfile, CMake, YAML, Vue und mehr. Häufige Präfixe: `for`, `forr`, `while`, `if`, `ifelse`, `switch`, `try`, `fn` / `def` / `func`, `class`, `main`, `import`, `log` / `print`, `test`. Präfix tippen, Tab drücken und mit Tab durch die Platzhalter gehen.

# Ausführen und Erstellen

- **F5** startet das Debuggen (oder setzt fort). **Strg+F5** führt ohne Debuggen aus. **Strg+Umschalt+B** erstellt das Projekt.
- RYTE erkennt das Build-System des Ordners: CMake (mit Ninja, falls vorhanden), Gradle (Groovy und Kotlin DSL), Maven, .NET und Python. Die Ansicht **Projekt** zeigt erkannte Werkzeuge und Gradle-Tasks.
- **Aktuelle Datei ausführen** kompiliert und startet eine einzelne Datei: C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust und mehr.
- Die Ausgabe erscheint im Terminal. Build-Typ, Build-Ordner, zusätzliche CMake-/Gradle-Argumente, der C++-Standard und Compiler-Flags: Einstellungen › Ausführen und Erstellen.

- **Aufgaben**: Terminal › Aufgabe ausführen… führt eine Aufgabe aus `.vscode/tasks.json` aus (VS-Code-Format: `command`, `args`, `options.cwd`, `env`, Einstellungen je Betriebssystem, Variablen wie `${workspaceFolder}` und `dependsOn`). Die Standard-Buildaufgabe läuft mit Ctrl+Shift+B, die Standard-Testaufgabe mit *Testaufgabe ausführen*. *Aufgaben konfigurieren…* legt die Datei an. Der `problemMatcher` einer Aufgabe (`$gcc`, `$msCompile`, `$tsc`, `$eslint-stylish`, `$rustc`, `$python`, `$javac`, `$kotlinc`, `$go`, `$cmake` oder eigene `pattern`-Regexps, mehrzeilig mit `loop`) macht aus ihrer Ausgabe Probleme: Sie erscheinen im Problembereich, als Wellenlinien im Editor und als rote / gelbe Dateinamen. Ohne Matcher wird die Ausgabe von Ausführen, Builds und Aufgaben trotzdem auf übliche Compilerfehler geprüft (*Probleme › Probleme aus der Ausgabe*).

# Debuggen

1. Klicken Sie in den linken Rand einer Zeile oder drücken Sie F9, um einen **Haltepunkt** zu setzen. Per Rechtsklick fügen Sie eine Bedingung hinzu.
2. Drücken Sie **F5**. RYTE erstellt bei Bedarf und startet den Debugger der Sprache: lldb-dap oder GDB für C/C++, debugpy für Python, netcoredbg für C#, java-debug für Java und kotlin-debug-adapter für Kotlin. Fehlende Debugger werden nach Möglichkeit heruntergeladen.
3. Hält die Ausführung an, wird die Zeile hervorgehoben. Nutzen Sie die schwebende Leiste oder die Tasten: Fortsetzen F5, Anhalten F6, Prozedurschritt F10, Einzelschritt F11, Ausführen bis Rücksprung Umschalt+F11, Neu starten Strg+Umschalt+F5, Beenden Umschalt+F5.
4. Die Ansicht **Ausführen und Debuggen** (Strg+Umschalt+D) zeigt Aufrufliste, Variablen und überwachte Ausdrücke. Fahren Sie über eine Variable, um ihren Wert zu sehen. Die **Debugkonsole** (Strg+Umschalt+Y) wertet Ausdrücke während der Pause aus.

# Python

- **Python: Interpreter auswählen** (oder Klick auf die Python-Version in der Statusleiste) listet die virtuellen Umgebungen im Ordner (`.venv`, `venv`, `env`…), Conda-Umgebungen, pyenv-Versionen, beim `py`-Launcher registrierte Installationen und Python im PATH. Die Wahl wird pro Ordner gespeichert.
- Der gewählte Interpreter wird überall verwendet: Ausführen, Debuggen, Sprachserver (basedpyright) und Terminal, wo seine Umgebung zuerst im PATH steht, sodass `python` und `pip` sie verwenden.
- **Python: Umgebung erstellen** legt `.venv` an, installiert `requirements.txt`, falls vorhanden, und wählt sie aus.
- **Python: REPL starten** öffnet interaktives Python im Terminal.
- **Umschalt+Eingabe** in einer Python-Datei führt die Auswahl in der REPL aus. Ohne Auswahl wird die aktuelle Zeile gesendet – bzw. der ganze Block, wenn die Zeile auf `:` endet – und der Cursor geht zur nächsten Zeile.
- Strenge der Typprüfung, Diagnoseumfang, zusätzliche Pfade und Inlay-Hinweise: Einstellungen › Sprachserver.

# Terminal

Das Terminal (Strg+`) ist ein echtes Terminal: eine Pseudokonsole (ConPTY) unter Windows und ein Pseudoterminal unter macOS, in dem Ihre Shell läuft — standardmäßig PowerShell unter Windows und Ihre Login-Shell (zsh) unter macOS, oder jede in *Terminal › Shell* eingestellte Shell. Vollbildprogramme (vim, htop, less), Farben, Maus, IME-Eingabe und breite Zeichen funktionieren wie in einem normalen Terminal. Markieren zum Kopieren (Strg+Umschalt+C / ⌘C), Einfügen mit Strg+Umschalt+V / ⌘V, und Strg/⌘+Klick auf einen Dateipfad (`src/main.cpp:12:5`) oder eine Webadresse öffnet sie. Mit Shell-Integration (zsh, bash, PowerShell) folgt RYTE dem aktuellen Ordner und weiß, wann Befehle enden. *Terminal › Terminaltyp* schaltet zurück zum einfachen Befehlsausführer.

Öffne mehrere Terminals mit **Ctrl+Shift+`** (Neues Terminal) und teile eines mit **Ctrl+Shift+5**. Die Liste rechts wechselt zwischen Terminals; Rechtsklick zum Umbenennen oder Beenden. Ausführen, Builds und Aufgaben tippen nie in Ihre Shell: Jede läuft in einem eigenen Terminal, zeigt am Ende den Exit-Code, und dieses Terminal wird beim nächsten Lauf wiederverwendet (eine Taste darin öffnet stattdessen eine Shell).

# Quellcodeverwaltung (Git)

Die Ansicht Quellcodeverwaltung (Strg+Umschalt+G) zeigt gestagte Änderungen und Änderungen:

- Klick auf eine Datei zeigt den Diff. Rechtsklick zum Stagen, Unstagen oder Verwerfen.
- Nachricht eingeben und Strg+Eingabe oder **Commit**. Ist nichts gestagt, staged *Alles committen* zuerst alles (intelligenter Commit).
- Das Branch-Menü wechselt oder erstellt Branches. Pull, Push und Fetch stehen oben; Remotes lassen sich hinzufügen oder ändern.
- Repository klonen mit Datei › Git-Repository klonen…
- Geänderte Zeilen werden am Rand markiert: hinzugefügt, geändert und gelöscht.

Automatisches Fetch, Pull mit Rebase, Warnung zur Länge der Commit-Nachricht und mehr: Einstellungen › Git.

- **Blame**: Hinter der Cursorzeile steht, wer sie zuletzt geändert hat, wann und die Commit-Nachricht (*Git › Blame-Anmerkungen*, umschaltbar mit *Git: Blame-Anmerkungen umschalten*).
- **Stash**: Git-Menü › Stash, Stash (einschließlich nicht nachverfolgter Dateien), Letzten Stash anwenden und löschen sowie Stash anwenden / anwenden und löschen / verwerfen… zur Auswahl. *Git: Auschecken an…* wechselt zu einem Branch oder erstellt einen neuen.
- **Mergekonflikte**: Konfliktblöcke werden hervorgehoben, darüber stehen *Aktuelle Änderung akzeptieren | Eingehende Änderung akzeptieren | Beide Änderungen akzeptieren | Änderungen vergleichen*. Im Git-Menü lässt sich auch eine Seite komplett akzeptieren und zum nächsten oder vorherigen Konflikt springen.
- Klicke auf eine geänderte Datei, um sie im Diff-Editor zu öffnen.

# Suche

Suchen (Strg+Umschalt+F) durchsucht alle Dateien im Ordner. Groß-/Kleinschreibung und reguläre Ausdrücke lassen sich umschalten, Dateien mit `*.cpp, *.h` einschränken. Treffer werden nach Datei gruppiert; ein Klick öffnet die Zeile. Ausgeschlossene Ordner, maximale Ergebnisse und größte Datei: Einstellungen › Suchen.

Klicke auf den Pfeil links neben dem Suchfeld (oder drücke Ctrl+Shift+H), um **in Dateien zu ersetzen**. Reguläre Ausdrücke können Gruppen wie `$1` verwenden. Ersetze einen Treffer, alle in einer Datei oder alles; geöffnete Dateien werden im Editor geändert (ein Rückgängig-Schritt), und ungespeicherter Text wird mit durchsucht. *Nur ganzes Wort suchen* und das Feld *auszuschließende Dateien* grenzen die Suche ein.

**Such-Editor**: *Im Editor öffnen* (die Schaltfläche neben dem Titel SUCHEN) oder *Ansicht › Neuer Such-Editor* (Strg+Umschalt+J) zeigt die Ergebnisse in einem Editor-Tab mit Kontextzeilen um jeden Treffer. Ändern Sie dort Suchbegriff, einzuschließende Dateien und Kontext und drücken Sie Enter für eine neue Suche; Doppelklick, Enter oder F12 auf einer Zeile öffnet sie. Speichern Sie den Tab als `.code-search`-Datei, um die Suche später erneut auszuführen. Rechtsklick auf einen Ordner im Explorer › *In Ordner suchen…* beschränkt die Suche auf diesen Ordner (Muster wie `./src/**` funktionieren überall).

# Bildanzeige

- Das **Mausrad** zoomt sanft zur Mausposition. **Klick** vergrößert, **Alt+Klick** verkleinert.
- **Leertaste + Ziehen** (oder Ziehen mit der mittleren Maustaste bzw. einfaches Ziehen) verschiebt das Bild.
- Bei starkem Zoom bleiben Pixel scharf und ein Pixelraster erscheint, sodass einzelne Pixel geprüft werden können. Die untere Leiste zeigt Größe, Zoom sowie Position und Farbe des Pixels unter der Maus.
- Tasten: + und − zoomen, 0 passt an das Fenster an, 1 zeigt die Originalgröße, Pfeiltasten verschieben.
- Rechtsklick: Bild kopieren, Farbe kopieren, Zoom-Befehle, Pfad kopieren, Kopie speichern unter… und Im Datei-Explorer anzeigen.
- Animierte GIF-, WebP- und APNG-Bilder werden abgespielt. Leertaste (kurz drücken, nicht ziehen) oder K pausiert, Komma und Punkt schalten ein Bild weiter, die Schaltfläche unten links spielt und pausiert. *Einstellungen › Bildbetrachter › Animationen abspielen*.

# PDF-Betrachter

PDF-Dateien öffnen sich im PDF-Betrachter von RYTE.

- Die Leiste bietet Seitenminiaturen, vorherige/nächste Seite, ein Seitenzahlfeld (eine Zahl oder eine gedruckte Bezeichnung wie `iv`), Zoom (Breite anpassen, Seite anpassen oder Prozent) und Suche im Dokument.
- Ctrl+Mausrad oder Ctrl+= / Ctrl+- zoomen, Ctrl+0 passt die Breite an. Ctrl+F sucht; Enter und Umschalt+Enter springen zum nächsten und vorherigen Treffer.
- Passwortgeschützte Dokumente fragen nach dem Passwort.
- Rechtsklick: Seitentext kopieren, Zoom, **Dunkle Seiten** (kehrt die Seiten bei dunklem Design um) und die Dateiaktionen.
- Anfangszoom, Miniaturen, dunkle Seiten und Seitenabstand findest du unter Einstellungen › PDF-Betrachter.

# Schriftartenanzeige

Beim Öffnen einer Schriftart erscheinen Familie, Stil, Details und vier Tabs:

- **Typtester**: direkt in der Schrift tippen. Beispieltext und Größe wählen.
- **Wasserfall**: das Beispiel in vielen Größen.
- **Glyphen**: alle Zeichen. Nach Zeichen oder einem Codepunkt wie `U+AC00` filtern; Klick auf eine Glyphe zeigt Details und kopiert sie.
- **Info**: Namen, Version, Lizenz und weitere Metadaten.

Rechtsklick: Zeichen kopieren, Namen der Schriftfamilie kopieren, Vorschau als Bild kopieren und die Dateiaktionen.

# Audio und Video

Audio- und Videodateien werden direkt in RYTE abgespielt.

- Leertaste (oder K) spielt ab und pausiert, Links/Rechts springen, Oben/Unten ändern die Lautstärke, M schaltet stumm, L wiederholt, Pos1 geht zum Anfang.
- Die Leiste enthält Abspielen/Pause, Suchleiste (beliebige Stelle anklicken), Zeit, Wiederholen, Geschwindigkeit (0,25× bis 2×), Stumm und Lautstärke.
- Video: Klick auf das Bild spielt ab oder pausiert, Doppelklick oder F für Vollbild, Esc beendet es. Rechtsklick kopiert oder speichert das aktuelle Bild.
- Audio zeigt Cover, Titel, Interpret, Album, Dauer und Bitrate, sofern die Datei sie enthält.
- Automatisch abspielen, Wiederholen, Anfangslautstärke und Sprungweite: Einstellungen › Audio und Video.

# Markdown-Vorschau

Bei geöffneter Markdown-Datei öffnet Strg+Umschalt+V daneben eine Live-Vorschau. Schrift, Größe und Ränder: Einstellungen › Markdown.

# HTML-Vorschau

Bei geöffneter HTML-Datei zeigt Ctrl+Shift+V (oder *Vorschau öffnen* im Kontextmenü des Explorers) die von Chromium gerenderte Seite neben dem Code.

- **Live**: Die Vorschau lädt neu, wenn sich die HTML-Datei oder das verlinkte CSS, JavaScript und Bilder ändern. Ausschalten pausiert die Verknüpfung; Neu laden (Ctrl+R) aktualisiert von Hand.
- Ungespeicherte Änderungen erscheinen beim Tippen (*Einstellungen › HTML-Vorschau › Beim Tippen aktualisieren*).
- **JS** schaltet JavaScript ein oder aus. `console.log`-Meldungen erscheinen im Ausgabebereich.
- **Entwicklertools** (F12) öffnet Chromiums DevTools neben der Seite: Elemente, Stile, Konsole, Netzwerk.
- Über die Leiste öffnest du die Seite im RYTE-Browser oder im Systembrowser.

# Webbrowser

Der Globus in der Aktivitätsleiste (oder *Webbrowser* in der Befehlspalette) öffnet einen Browser-Tab im RYTE-Stil. Gib Wörter ein, um mit Google zu suchen, oder eine Adresse, um sie zu öffnen.

- Zurück/Vorwärts (Alt+Left/Right), Neu laden (Ctrl+R), Startseite, Adressleiste (Ctrl+L), auf Seite suchen (Ctrl+F), DevTools (F12).
- Die Seite läuft auf der Web-Engine des Systems (Microsoft Edge WebView2 unter Windows, Safaris WebKit unter macOS), daher funktionieren Seiten wie Google wie in einem normalen Browser. Unter Windows öffnen sich die DevTools in einem eigenen Fenster.
- Markiere Text im Editor und wähle per Rechtsklick › **Im Web suchen**, oder nutze *Im Web suchen…* (Ctrl+K Ctrl+W).
- Seiten verwenden RYTEs Schrift, Bildlaufleisten und Dunkelmodus. Suchmaschine, Startseite, Zoom, JavaScript und Stil findest du unter Einstellungen › Webbrowser.

# Dateien aus dem Datei-Explorer öffnen

Unter Windows lässt *Datei › Dateizuordnungen…* RYTE Dateitypen wie .py, .js und .ts aus dem Datei-Explorer öffnen, wie VS Code. Wähle die Typen, füge auf Wunsch **Mit RYTE öffnen** zum Kontextmenü hinzu und übernimm. RYTE wird zu *Öffnen mit* hinzugefügt; beim ersten Mal fragt Windows, welche App verwendet werden soll. **Alle entfernen** macht alles rückgängig. Nur dein Benutzerkonto wird geändert.

So geöffnete Dateien gehen an das bereits offene RYTE-Fenster (*Einstellungen › Fenster › Dateien im laufenden Fenster öffnen*).

# Schriften

Die Oberfläche nutzt die mitgelieferte Schrift Pretendard. Im Code-Editor und Terminal verwenden koreanische Zeichen (Hangul) die mitgelieferte Schrift D2Coding, lateinischer Text behält die Editorschrift. Ändern unter *Einstellungen › Editor › Hangul-Schrift*.

# Theme Studio

Das Theme Studio (Palettensymbol in der Aktivitätsleiste oder Strg+K Strg+T) bearbeitet jeden Teil des Aussehens mit Live-Vorschau:

- Alle Farben von Oberfläche, Editor und Syntaxhervorhebung.
- Eckenradius, Rahmen, Abstände zwischen Panels, Deckkraft von Fenster und Panels.
- Ein Hintergrundbild mit Deckkraft und Anordnung.
- Symbolgröße und jedes Symbol durch eigenes SVG oder PNG ersetzbar.
- Schriften und Animationsgeschwindigkeit.

Speichern Sie ein Design, um es zu behalten, oder importieren/exportieren Sie es als JSON zum Teilen. Farbdesign… (Strg+K Strg+Umschalt+T) wechselt schnell das Design. Ein Klick auf ein Farbfeld öffnet die RYTE-Farbauswahl: Im Quadrat Sättigung und Helligkeit ziehen, mit den Streifen Farbton und Deckkraft wählen, Hex- oder RGBA-Werte eingeben, aus Designfarben oder zuletzt verwendeten Farben wählen oder mit der Pipette eine Farbe vom Bildschirm aufnehmen.

# Einstellungen

Einstellungen (Strg+,) listet alle Optionen nach Kategorien. Suchen Sie nach Name, Schlüssel oder Beschreibung; `@modified` zeigt nur Geändertes. Geänderte Einstellungen haben einen Punkt und eine Schaltfläche zum Zurücksetzen.

- **Sprachbereich**: Oben eine Sprache wählen, um Einstellungen nur für sie zu überschreiben (z. B. andere Tabulatorgröße für Python).
- **settings.json**: Alle Einstellungen liegen in einer direkt bearbeitbaren JSON-Datei (*settings.json öffnen*); Änderungen gelten sofort nach dem Speichern.
- Das Mausrad scrollt die Seite, statt Zahlenfelder, Schieberegler und Listen zu ändern (*Mausrad ändert Werte* schaltet das wieder ein).
- **Anzeigesprache**: English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский und Português (Brasil). RYTE startet zum Übernehmen neu.

Die vollständige Liste aller Einstellungen mit Beschreibung und Standardwert steht am Ende dieser Hilfe.

**Arbeitsbereichseinstellungen**: Ein Ordner kann eine eigene `.vscode/settings.json` haben (und eine `.code-workspace`-Datei ihren `"settings"`-Block), wie in VS Code. Diese Werte überschreiben für den Ordner deine Benutzereinstellungen, auch in Sprachblöcken wie `"[python]": { … }`. *Datei › Arbeitsbereichseinstellungen öffnen (JSON)* legt die Datei an.

# Installieren und aktualisieren

- **Windows**: Starte `RYTE-Setup-<Version>-x64.exe`. RYTE wird ohne Administratorrechte für dein Konto installiert (nach `%LOCALAPPDATA%\Programs\RYTE`); unter Optionen wählst du Ordner, Startmenü- und Desktop-Verknüpfung, das Öffnen von Codedateien aus dem Datei-Explorer und den Eintrag im PATH. Ein neueres Setup aktualisiert RYTE und behält deine Einstellungen. Deinstalliert wird über *Einstellungen › Apps* oder *Uninstall RYTE.exe*; Einstellungen werden nur gelöscht, wenn du das Kästchen anhakst. `--silent` installiert ohne Rückfragen.
- **macOS**: Öffne `RYTE-macOS-universal.dmg` und ziehe RYTE in den Ordner Programme.

# Dateien und Ordner auf dem Datenträger

- Einstellungen: `settings.json` im Anwendungsdatenordner von RYTE (*Einstellungen öffnen (JSON)* öffnet sie).
- Heruntergeladene Sprachserver und Debugger: der Ordner `servers` daneben.
- Ihre Designs: der Ordner `themes` daneben.

# Fehlerbehebung

- **Keine Vorschläge oder Fehler**: Prüfen Sie den Sprachserver in der Statusleiste. Steht dort *nicht installiert* oder *Installation fehlgeschlagen*, prüfen Sie die Verbindung oder geben Sie das Programm unter Einstellungen › Sprachserver an und wählen Sie *Sprachserver neu starten*. Java benötigt ein JDK.
- **Python nicht gefunden**: Python installieren oder mit *Python: Interpreter auswählen* wählen.
- **Ausführen tut nichts**: Ordner mit Build-Datei öffnen oder für einzelne Dateien *Aktuelle Datei ausführen* verwenden. Compiler-Meldungen stehen im Terminal.
- **Datei als unlesbarer Text geöffnet**: schließen und neu öffnen; Binärdateien zeigen einen Hinweis. **Trotzdem öffnen** nur für Textdateien mit ungewöhnlicher Codierung verwenden.
- **Alles zu klein oder zu groß**: *Schriftgröße der Oberfläche* unter Einstellungen › Darstellung oder den Zoom unter Einstellungen › Fenster ändern.

# Erweiterungen

Erweiterungen fügen RYTE Befehle, Tastenkürzel, Menüs, Einstellungen, Farbdesigns, Codeausschnitte, Sprachen, Sprachserver, Seitenleistenansichten, Statusleisteneinträge und Webseiten hinzu. Sie verwenden dasselbe Format und dieselben API-Namen wie VS-Code-Erweiterungen. **RYTE bringt keine Erweiterungen mit**: Die Ansicht „Erweiterungen“ (Strg+Umschalt+X) bleibt leer, bis Sie eigene hinzufügen.

- **Installieren**: In der Ansicht „Erweiterungen“ oder im Menü *Erweiterungen*: *Aus Datei installieren* (.rytex oder .vsix), *Aus Ordner installieren* oder *Über Download-Link installieren* (eine von Ihnen veröffentlichte .rytex, z. B. auf GitHub). Aus einem Skript: `RYTE --install-extension datei.rytex`, `--uninstall-extension publisher.name`, `--list-extensions`.
- **Verwalten**: Das Zahnrad neben einer Erweiterung aktiviert oder deaktiviert sie, lädt sie neu, deinstalliert sie oder öffnet ihre Einstellungen. Ein Klick auf eine Erweiterung öffnet ihre Seite: README, Beiträge, Änderungsprotokoll und Protokoll.
- **Eigene erstellen**: *Erweiterungen › Neue Erweiterung…* erstellt aus einer Vorlage (Befehl, Farbdesign, Codeausschnitte, Sprachunterstützung, Webview-Bereich, Baumansicht, Sprachfunktionen, Sprachserver) eine lauffähige Erweiterung. Sie wird aus ihrem Ordner geladen und bei jedem Speichern neu geladen; Fehler erscheinen als Benachrichtigung und unter *Ausgabe › Erweiterungshost*. `types/ryte.d.ts` schlägt beim Tippen die ganze API vor.
- **Teilen**: *Erweiterungen › Erweiterung verpacken…* erzeugt eine `.rytex`-Datei, die andere mit *Aus Datei installieren* installieren.
- **Code**: Erweiterungen laufen in einem eigenen Prozess (`ryte-exthost`), daher kann eine fehlerhafte Erweiterung RYTE nicht einfrieren. `require('ryte')` (oder `require('vscode')`) liefert die API; modernes JavaScript funktioniert, Node.js-Module außer `path`, `os` und `events` nicht.
- **Berechtigungen**: Bevor eine Erweiterung eine Internetverbindung herstellt, ein Programm ausführt oder Dateien außerhalb des Arbeitsbereichs berührt, fragt RYTE nach. Unter Einstellungen › Erweiterungen lässt sich das Ausführen von Erweiterungen ausschalten oder dies ändern.
