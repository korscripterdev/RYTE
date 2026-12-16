# Erste Schritte

RYTE ist ein nativer Code-Editor. Alles ist eingebaut – es gibt keine Erweiterungen zu installieren.

- **Ordner öffnen**: Datei › Ordner öffnen… (Strg+K Strg+O), einen Ordner auf das Fenster ziehen oder unter *Zuletzt verwendet* auf der Willkommensseite wählen. Der Ordner wird zum Arbeitsbereich: Explorer, Suche, Git, Sprachserver, Build-Werkzeuge und Terminal arbeiten darin.
- **Datei öffnen**: im Explorer anklicken, Schnell öffnen (Strg+P), Datei › Datei öffnen… (Strg+O) oder auf das Fenster ziehen.
- **Befehle finden**: Die Befehlspalette (Strg+Umschalt+P) listet alle Befehle mit Tastenkürzel. Ein paar Buchstaben filtern die Liste.
- **Alles anpassen**: Einstellungen (Strg+,) enthält jede Option; das Theme Studio ändert das Aussehen.
- RYTE merkt sich Ordner, Dateien, Layout und Fenstergröße und stellt sie beim nächsten Start wieder her (*Einstellungen › Workbench › Sitzung wiederherstellen*).

## Agenten, Build-Korrekturen und MCP

- **KI-Arbeitsbereich**: Über *KI: Agenten-Arbeitsbereich öffnen* Agenten hinzufügen, Aufgabe, CLI und Modell wählen, dann **Konto verbinden** und **Verbindung prüfen**. Die Anmeldung erfolgt beim Anbieter; Agenten desselben Anbieters teilen dessen aktuelles CLI-Konto. **Team starten** arbeitet die Aufgaben der Reihe nach ab; **Ergebnis weiterleiten…** gibt Ergebnisse weiter. **Agent wechseln** im Chat wechselt das Gespräch, **Standard-KI-Chat** kehrt zum API-Chat zurück.
- **Build-Agent: Mit KI bauen und reparieren** baut das Projekt, übergibt Fehler an die KI und wiederholt den Build bis zur eingestellten Grenze. Projekt und KI vorher einrichten, Datei-/Befehlsrechte prüfen. **Build-Agent: Stoppen** bricht ab.
- **KI-CLI: Agenten RYTE-Werkzeuge geben (MCP)…** kopiert den Einrichtungsbefehl für die offizielle CLI. Einmal im Terminal ausführen. `ryte-mcp` stellt Textwerkzeuge und Binäranalyse bereit, mit Lesezugriff nur im Arbeitsordner des Agenten; es gewährt keine allgemeinen RYTE-Rechte.
- **KI-Bildschirm** — die KI testet in ihrem eigenen RYTE: Die Werkzeuge `app_start`, `app_screenshot`, `app_click`, `app_type`, `app_key`, `app_scroll`, `app_drag`, `app_command`, `app_open`, `app_wait` und `app_stop` (im KI-Chat und in `ryte-mcp` für Claude Code, Gemini CLI und Codex) starten eine versteckte RYTE-Kopie (außerhalb des Bildschirms, mit eigenen Einstellungen), sehen sie an, klicken oder tippen und erhalten nach jedem Schritt ein Bild. Sie bewegt nie Ihre Maus und tippt nie in Ihre Fenster. Der Tab **KI-Bildschirm** öffnet sich von selbst neben Ihrem Code und zeigt die Kopie live, wo zuletzt geklickt wurde, und jeden Schritt; **RYTE der KI beenden** beendet sie (*KI: KI-Bildschirm ansehen* öffnet den Tab). Der KI-Chat fragt einmal pro Chat, denn in dieser Kopie kann die KI tun, was RYTE kann, etwa Dateien des geöffneten Ordners bearbeiten. `app` wählt die RYTE-Programmdatei, so lässt sich ein frischer Build testen. Nur RYTE selbst lässt sich steuern (einschließlich darin laufender Dev-Studio-Bildschirme, -Abläufe und -Spiele), andere Programme nicht. KI-Chat-Modelle müssen Bilder annehmen; die neuesten drei werden gesendet.
- **Die KI spielt Ihre Apps** (macOS und Windows): Mit den Werkzeugen `win_start` (eine .app, eine ausführbare Datei oder ein Shell-Befehl wie `cargo run`), `win_screenshot`, `win_click`, `win_type`, `win_key` (`hold_ms` hält eine Taste, für Spiele), `win_scroll`, `win_drag`, `win_wait` und `win_stop` kann die KI ein Programm bauen, starten, sein Fenster ansehen und darin klicken und Tasten drücken. RYTE fügt einen unsichtbaren Bildschirm hinzu und legt das Fenster des Programms dorthin, sodass es nicht auf Ihrem Bildschirm erscheint; Tasten gehen nur an dieses Programm. macOS lässt Mauseingaben nicht an ein einzelnes Programm gehen, daher springt der Zeiger bei jedem Klick auf den unsichtbaren Bildschirm und sofort zurück (wenige Hundertstelsekunden); danach kommt das Programm wieder hinter Ihre App, sodass Ihr Tippen nicht unterbrochen wird. Es wird keine virtuelle Maschine verwendet: kein zusätzlicher Speicherplatz und Arbeitsspeicher nur für das Programm selbst. Sie sehen im Tab **KI-Bildschirm** live zu, holen das Fenster mit **Fenster anzeigen** auf Ihren Bildschirm und stoppen es mit **App beenden**; beim Beenden von RYTE wird es ebenfalls beendet. Der KI-Chat fragt einmal pro Chat. Stellen Sie im KI-Arbeitsbereich den **Zugriff** eines Agenten auf **Apps bauen, starten und spielen**: Er führt dann Befehle ohne Nachfrage aus, erhält diese Werkzeuge über `ryte-mcp` (Claude-, Gemini- und Codex-CLI) und soll Programme mit Fenster nur mit `win_start` starten; nutzen Sie das nur in vertrauenswürdigen Ordnern. Das Programm läuft mit Ihren Rechten auf diesem Computer. macOS muss RYTE unter Systemeinstellungen › Datenschutz & Sicherheit **Bildschirmaufnahme** und **Bedienungshilfen** erlauben; beim ersten Versuch erscheinen die Abfragen. Ein neu gebautes RYTE muss eventuell erneut erlaubt werden. Für Gemini installiert sich RYTE beim Start eines solchen Agenten als Gemini-Erweiterung (`~/.gemini/extensions/ryte`); Gemini nutzt sie nur in vertrauenswürdigen Ordnern, und das Löschen dieses Ordners entfernt sie. Startet ein solcher Agent selbst ein Programm mit Fenster, statt win_start zu nutzen, verschiebt RYTE auch dieses Fenster auf den unsichtbaren Bildschirm, sodass es nie auf deinem erscheint. Unter Windows verschiebt RYTE das Fenster aus allen Monitoren heraus, statt einen Bildschirm hinzuzufügen, und sendet Klicks und Tasten als Fensternachrichten, sodass der Zeiger nicht springt und keine zusätzliche Berechtigung nötig ist; bei manchen GPU-/DirectX-Spielfenstern kann die Aufnahme schwarz sein, und Spiele, die Roheingaben lesen, erhalten die Tasten möglicherweise nicht.

## WebRTC-Paarprogrammierung

Benötigt Qt WebEngine. Im Zusammenarbeitsmenü oder Blitz-Lab-Menü öffnet der Host einen Projektordner und **WebRTC-Paarprogrammierung hosten…**, startet das Hosting und wählt **Einladung erstellen**. Der Gast öffnet **WebRTC-Paarprogrammierung beitreten…**, fügt die Einladung ein und wählt **Antwort erstellen**. Die Antwort privat zurücksenden; der Host fügt sie ein, wählt **Mit Antwort verbinden** und lässt den Gast zu. Dateien, gleichzeitige Änderungen und Cursor laufen verschlüsselt. Weitere Dateien über die Freigabedateiliste öffnen; Sitzung über Verlassen beenden. Das Schließen des Kopplungsfensters bricht vor der Verbindung ab; danach bleibt die Sitzung aktiv.

Es gibt keinen öffentlichen Relay-Dienst. Hinter NAT vorab STUN/TURN-URL und gegebenenfalls TURN-Anmeldedaten eintragen; sie werden nicht gespeichert. Token enthalten Adressen und Ordnerzugriff: privat austauschen. Nach fünf Minuten ohne Verbindung oder einem Fehler neue Token erstellen. Ein Host und ein Gast; keine Terminal-, Audio- oder Videofreigabe. Die separate TCP-Zusammenarbeit benötigt in unsicheren Netzen SSH/VPN.

## Spielergänzungen und UI-Stile

- Szene speichern, im Mehr-Menü **Neues Verhaltensplugin…** wählen, `plugins/<name>.js` bearbeiten und speichern. Unter Verhalten hinzufügen den Eintrag **(Plugin)** wählen. `RyteEngine.defineBehavior` definiert Inspektorfelder und die Callbacks `update(entity, settings, dt, game)` / `collide(entity, settings, other, game)`. Play zum Neuladen neu starten. HTML-/Desktop-Exporte enthalten die Plugins; beim Teilen der Szene den plugins-Ordner mitgeben. API: `docs/GAME-ENGINE.md`, Plugins.
- Die Szeneneinstellungen bestimmen die Dunkelheit; **Licht** hat Farbe, Radius und Helligkeit, ohne Wandschatten. **Parallaxe** steuert Kamerabewegung (0 = Bildschirm, 1 = normal); Sprite-Kachelung wiederholt Hintergründe. Gesperrte Ebenen lassen sich nicht anklicken/ziehen. Wegfindung folgt benannten Objekten um feste Tilemap-Zellen herum.
- In der **Zeitleiste** Zeit wählen, Objekt bewegen und aktuelle Werte als Schlüssel setzen; dazwischen wird linear interpoliert. Im **Assets**-Tab Bilder hineinziehen oder per Doppelklick ein Sprite ändern. Desktop-Export packt Player, Szene und Assets; ohne Qt-Bündelung durch Deployment-Werkzeuge braucht das Zielsystem Qt.
- **Stil kopieren** merkt Farben, Rahmen, Ecken, Schrift und Schatten. Ziele wählen und **Stil einfügen**; einmal Rückgängig nimmt alles zurück.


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

## Workspace Home und .ryproj-Projekte

- **Workspace Home** ist die Startseite: Neues Projekt (Vorlagen: leer, C++ mit CMake, Python, Webseite), Projekt öffnen, Ordner oder Datei öffnen, Letzte Sitzung wiederherstellen, letzte Projekte mit Suche, Einstellungen und Erweiterungen. *Hilfe › Willkommen* zeigt sie wieder.
- *Einstellungen › Workbench › Start* wählt, was beim Start erscheint: Workspace Home, Letztes Projekt (auch wenn Sitzung wiederherstellen aus ist), Code Studio (leerer Editor) oder Gewähltes Projekt (*Startprojekt*: eine .ryproj, ein Ordner oder eine .code-workspace).
- Eine **.ryproj**-Datei beschreibt das Projekt für alle Studios: Name, Typ, ID, Ordner für Quellen, Szenen, Assets und Dokumente, Build-Einstellungen je Plattform, Plugins und Abhängigkeiten. Sie ist JSON für die Versionsverwaltung; Layout, KI-Chats und Sicherungen stehen nicht darin, ebenso keine Passwörter, Tokens oder API-Schlüssel (solche Schlüssel werden verworfen). Öffnen per Doppelklick oder *Datei › Projekt öffnen…*. Pfade müssen im Projekt bleiben; eine Datei von einem neueren RYTE wird abgelehnt, eine ältere aktualisiert, das Original bleibt als `.v0.bak`. Ein Projekt zu öffnen führt nichts aus und installiert nichts: genannte Plugins werden nur angezeigt.
- *Datei › Projekt: .ryproj für diesen Ordner erstellen* macht einen vorhandenen Ordner zum Projekt; nur die neue Datei wird geschrieben.

## Studios

**Code**, **Dev** und **Designer** oben wechseln das Studio (auch *Ansicht › Studio* und die Befehlspalette). Der Wechsel geht zum letzten Tab dieses Studios; nichts wird geschlossen oder neu geladen, Cursor, Zoom und ungespeicherte Änderungen bleiben. Das hervorgehobene Studio folgt dem aktiven Tab.
- **Code Studio**: der Editor und alles andere in RYTE.
- **Dev-Studio-Arbeitsbereich**: Mit **Dev** werden die Code-Werkzeuge durch die eigene Seitenleiste von Dev Studio ersetzt. Sie zeigt den offenen Ordner als Projekt — **Bildschirme** (`.ryui`), **Abläufe** (`.ryflow`), **Szenen** (`.ryscene`) und **Assets** (Bilder, Töne, `plugins/*.js`) — mit **Ausführen** (startet den offenen Bildschirm als App, den offenen Ablauf oder spielt die offene Szene) und **+ Bildschirm / + Ablauf / + Szene**, die eine Datei im Projektordner anlegen und öffnen. Die Startseite fragt *Was möchten Sie bauen?* mit Kacheln für einen App-Bildschirm, einen Ablauf und ein 2D-Spiel sowie Ihren zuletzt benutzten Dev-Dateien. Mit **Code** kehren Aktivitätsleiste und Seitenansichten zurück.
- **Hackable Studio** (die Schaltfläche **Hackable**, *Studio: Hackable Studio*, Strg+Alt+4): Reverse Engineering und Sicherheitsanalyse in einem Arbeitsbereich, für Software, die Ihnen gehört oder die Sie analysieren dürfen. Die Seitenleiste listet die Programme im offenen Ordner (ELF, PE und Mach-O anhand ihres Headers sowie .jar, .class, .apk und .dex; Doppelklick zum Zurückentwickeln) und die Werkzeuge **Reverse**, **Hex**, **Geheimnisse**, **Schwachstellen**, **Semgrep**, **Git-Verlauf**, **Java / JAR** und **APK**. Die Startseite fragt *Was nehmen Sie auseinander?* mit Kacheln für dieselben Werkzeuge und zuletzt geöffneten Programmen. Der Reverse-Arbeitsbereich, Binäransichten und der Hex-Editor öffnen sich darin; mit **Code** kehren die Code-Werkzeuge zurück.
- **Dev Studio › UI-Designer** (`.ryui`): Text, Schaltflächen, Boxen, Eingaben und Bilder hinzufügen und ziehen (Einrasten an einem 8-Pixel-Raster; mit Alt frei); rechts Name, Text, Position, Größe, Schrift, Farben, Rahmen, Eckenradius, Deckkraft und Drehung bearbeiten; Ebenen ordnen; rückgängig und wiederholen; Bildschirmgröße wählen; **Vorschau** oder **HTML exportieren…** schreibt eine eigenständige Seite neben die Datei.
- **Designer Studio › Pixel Studio** (PNG): Stift (B), Radierer (E), Linie (L), Füllen (G) und Pipette (I); die rechte Taste radiert; Palette und jede Farbe mit Transparenz, Spiegeln, Pixelraster, Zoom (Strg+Mausrad), rückgängig und wiederholen. *Designer Studio: Bild in Pixel Studio öffnen…* bearbeitet das angezeigte Bild.
  - **Ebenen und Frames**: die Liste *Ebenen* rechts (ankreuzen zum Ein-/Ausblenden, Doppelklick zum Umbenennen, + − ↑ ↓); unter der Zeichenfläche durch die Frames blättern, **+ Frame** kopiert den aktuellen, **Zwiebelhaut** zeigt den vorherigen blass, **Abspielen** mit der gewählten fps-Zahl, **Spritesheet exportieren…** legt alle Frames nebeneinander in ein PNG. Ebenen und Frames werden in einer **.rypix**-Datei gespeichert; beim Speichern eines Bildes mit Ebenen als PNG wird zuerst gefragt (*Als .rypix speichern* oder *Zu PNG zusammenführen*). Bis zu 64 Ebenen, 256 Frames und 12000×12000.
  - **Zeichnen und Bearbeiten**: Das Feld für die Pinselgröße legt die Breite von Stift und Radierer fest; mit einem Grafiktablett macht der Druck ihn dünner. **Auswählen** (M) zieht ein Rechteck auf (ein Klick hebt es auf); **Verschieben** (V) zieht die ausgewählten Pixel oder die ganze Ebene. **Bearbeiten** enthält Alles auswählen (Ctrl+A), Auswahl aufheben (Ctrl+Shift+A), Kopieren, Ausschneiden, Einfügen (eingefügte Pixel sind ausgewählt und gleich verschiebbar), Pixel löschen, Horizontal / vertikal spiegeln, 90° im Uhrzeigersinn drehen (quadratische Auswahl oder Leinwand) und **Leinwandgröße…** (Bild bleibt oben links oder mittig). Jede Ebene hat **Deckkraft** und einen **Mischmodus** (Normal, Multiplizieren, Negativ multiplizieren, Ineinanderkopieren, Addieren, Abdunkeln, Aufhellen). **GIF exportieren…** schreibt ein animiertes GIF aller Frames in Endlosschleife; GIF erlaubt 255 Farben pro Frame und keine Halbtransparenz, und RYTE meldet, wenn Farben zusammengelegt werden mussten.
- **UI-Designer-Extras**: *Verlauf nach* (mit *Verlaufswinkel*) gibt dem Hintergrund einen linearen Verlauf, *Schattenunschärfe* einen weichen Schatten; beides erscheint in der Vorschau und im exportierten HTML.
- **UI-Designer-Layout**: Strg-Klick (⌘-Klick unter macOS) oder Ziehen auf freier Fläche wählt mehrere Elemente aus (auch Strg/Umschalt-Klick in der Ebenenliste); beim Ziehen bewegen sie sich gemeinsam. **Ausrichten** richtet sie aus (links, Mitten, rechts, oben, Mitte, unten; ein einzelnes Element am Bildschirm) oder verteilt drei oder mehr gleichmäßig; **Anordnen** setzt sie mit gewähltem Abstand in eine Reihe, Spalte oder ein Raster. **Anker (horizontal / vertikal)** legt fest, was ein Element bei geänderter Bildschirmgröße behält: linken oder rechten Rand, Lage zur Mitte oder beide Kanten (strecken). Eine neue Bildschirmgröße (auch *Eigene…*) bewegt verankerte Elemente; das exportierte HTML folgt dem Browserfenster, sobald etwas verankert ist, und **QML exportieren…** (*Dev Studio: QML exportieren…*) schreibt eine Qt-Quick-Datei mit denselben Ankern, Verläufen und Schatten, die mit `qml` läuft. Ziehen Sie das Quadrat unten rechts an einem ausgewählten Element, um seine Größe zu ändern (am Raster ausgerichtet; Alt ändert frei), und klicken Sie mit rechts auf die Fläche für Duplizieren, Löschen, Nach vorne, Nach hinten, Ausrichten und Anordnen.
- **KI-Chats pro Studio**: Der KI-Chat folgt dem Studio (der Titel zeigt *DEV STUDIO* oder *DESIGNER STUDIO*), und jedes Studio behält seine eigenen Chats; der Verlauf (🕘) listet die Chats des aktuellen Studios mit Suchfeld, *Chat umbenennen…* und *Chat löschen*. In Dev Studio sieht die KI das geöffnete UI-Design und kann es ändern: Sie zeigt die Änderungen (hinzugefügte, geänderte, entfernte Elemente) und wendet sie erst nach Ihrer Zustimmung an (mit *Einstellungen › KI › Berechtigung: Dateien bearbeiten* auf *Alles erlauben* entfällt die Frage); alles ist ein Rückgängig-Schritt. In Designer Studio sieht die KI Größe und Farben des Bildes und gibt Ratschläge; sie zeichnet nicht.
Dokumente, Tabellen, Folien, 3D-Modelle, CAD-Zeichnungen, Ton, Video und Spielszenen öffnen in eigenen Editoren (siehe *Editoren* unten); ist *Einstellungen › Office, 3D und CAD › Dokumente, Tabellen, Folien, 3D und CAD bearbeiten* aus, öffnen Dokumente, 3D und Zeichnungen in den schreibgeschützten Viewern aus *Abläufe, Dokumente…*.

## Wiederherstellungscenter und .rypack

- Das **Wiederherstellungscenter** (*Datei › Workspace: Wiederherstellungscenter* oder der Link auf Workspace Home) bewahrt **Snapshots** des ganzen Projekts auf. Beim Öffnen eines `.ryproj`-Projekts speichert RYTE automatisch einen (höchstens einmal pro Stunde; *Einstellungen › Workbench*); **Checkpoint erstellen…** speichert einen unter Ihrem Namen, und Checkpoints werden nie automatisch entfernt. Wählen Sie einen Snapshot, um zu sehen, was seitdem geändert, gelöscht oder neu ist; ein Doppelklick auf eine Datei zeigt die Unterschiede. **Ausgewählte Dateien wiederherstellen** oder **Ganzes Projekt wiederherstellen** sichert zuerst den aktuellen Zustand als Snapshot und setzt dann die Dateien zurück; später hinzugefügte Dateien werden nie gelöscht. **Auf Schäden prüfen** prüft jede gespeicherte Datei. Snapshots liegen in `.ryte/snapshots` im Projekt (von Git ausgeschlossen), und jeder Inhalt wird nur einmal gespeichert.
- **.rypack**: *Datei › Workspace: Projekt als .rypack exportieren…* packt das Projekt in eine Datei zum Verschieben oder Teilen. Zuerst wird der Inhalt angezeigt; Git-Daten, Build-Ausgaben, Abhängigkeitsordner, Links, Snapshots und Dateien, die wie Geheimnisse aussehen (`.env`, Schlüssel, Zertifikate), bleiben draußen. *Workspace: .rypack importieren…* (oder das Öffnen einer .rypack) fragt nach dem Ziel, nennt vorhandene Dateien, die ersetzt würden, prüft jeden Pfad, jede Größe und jede SHA-256-Prüfsumme, bevor etwas geschrieben wird, und führt nichts aus; danach öffnet sich das Projekt.
- **KI-Änderungen und Sicherungen im Wiederherstellungscenter**: Dateien, die der KI-Chat in diesem Projekt erstellt, bearbeitet oder gelöscht hat, erscheinen in derselben Zeitleiste wie die Snapshots (mit ✦); ein Doppelklick zeigt vorher und nachher, **KI-Änderung rückgängig** setzt die Datei zurück (fragt vorher, wenn sie seitdem erneut geändert wurde). **Sicherung › Sichern…** kopiert neue Snapshots in einen Ordner Ihrer Wahl (ein synchronisierter Ordner wie iCloud Drive, Dropbox oder OneDrive, eine Netzwerkfreigabe oder ein Laufwerk); danach wird jeder automatische Snapshot ebenfalls dorthin kopiert. **Aus Sicherung zurückholen…** holt Snapshots in ein Projekt zurück, nachdem die SHA-256 jeder Datei geprüft wurde.

## Log Center

- **Log Center** (*Datei › Workspace: Log Center*, Strg+Alt+Umschalt+L) zeigt, was RYTE aufzeichnet: Befehle, Studios und Arbeitsbereiche, Builds, gespeicherte Dateien, KI-Anfragen (nie deren Inhalt), Erweiterungen, Netzwerkanfragen, Snapshots, Qt-Meldungen, Speicher und CPU sowie Abstürze. Ereignisse erscheinen live. **Anhalten** hält die Ansicht an, die Aufzeichnung läuft weiter. **Leeren** leert die Ansicht; die Dateien behalten alles. Über die Sitzungsliste öffnen Sie frühere Sitzungen und Archive.
- **Suchen:** filtern Sie nach Stufe, Kategorie, Studio, Projekt und Zeit. Suchen Sie nach Text oder einem regulären Ausdruck (Strg+F), mit oder ohne Groß-/Kleinschreibung; Treffer werden hervorgehoben. **Statistik** zählt Ereignisse nach Stufe, Kategorie, Modul und Minute; ein Klick auf einen Balken filtert danach. F2 setzt ein Lesezeichen, F4 öffnet die Quelle, und Ereignisse lassen sich als Text oder JSON kopieren.
- **Details:** die Felder, strukturierte Daten als Baum, der Stacktrace (Doppelklick auf einen Frame öffnet ihn) und verwandte Ereignisse.
- **Allgemeines und privates Protokoll:** das allgemeine Protokoll (an) enthält dieselben Ereignisse, aber mit verdecktem Benutzernamen, Pfaden, IP- und E-Mail-Adressen, Projektnamen, Schlüsseln und Tokens. Dieses Protokoll ist zum Teilen gedacht. Das private vollständige Protokoll (aus) behält alles. Nur Ihr Konto kann es lesen, und ältere Teile werden mit einem Schlüssel aus dem Schlüsselspeicher des Systems verschlüsselt archiviert. RYTE fragt vor dem Einschalten nach Ihrer Zustimmung. **Vergleichen** zeigt ein Ereignis in beiden Protokollen. Passwörter und Schlüssel werden nie geschrieben, nur ihre Länge und Form.
- **Dateien:** sie liegen im Protokollordner (die Ordner-Schaltfläche oder *Einstellungen › Protokollierung › Protokollordner*): `full/general`, `full/private`, je eine Datei pro Kategorie und Projekt, Absturzberichte und Diagnosen. Protokolle wechseln nach Größe und Tag in eine neue Datei, beendete Sitzungen werden komprimiert, und alte Protokolle werden nach Ablauf der Aufbewahrungszeit oder über der Größengrenze gelöscht (*Einstellungen › Protokollierung*, sofort wirksam). **Exportieren** speichert, was die Filter übrig lassen, als TXT, LOG, JSONL, JSON, CSV, HTML oder ZIP mit Diagnosebericht. RYTE sendet Protokolle nie irgendwohin; eine Datei zum Teilen gibt es nur, wenn Sie selbst exportieren.
- **Abstürze:** ein Absturz hinterlässt in `crashes/` einen Bericht mit den letzten Ereignissen. Wurde RYTE ohne Beenden gestoppt, schreibt der nächste Start auf, was zuletzt geschah. *⋯ › Absturzberichte…* öffnet sie.
- **Befehle:** `COMMAND.LOG.OPEN`, `COMMAND.LOG.SEARCH "Text" regex=true`, `COMMAND.LOG.FILTER WARNING`, `COMMAND.LOG.EXPORT log.html`, `COMMAND.LOG.SESSION.LIST`, `COMMAND.LOG.CRASH.OPEN` und weitere; `COMMAND.LOG.HELP` listet alle auf. Erweiterungen schreiben über `ryte.log`.

## Abläufe, Dokumente, 3D, Zeichnungen, Ton und Android

- **Studios**: **Strg+Alt+1 / 2 / 3** wechseln zu Code, Dev und Designer; *Studio: Dev (Designer) Studio in neuem Fenster öffnen* öffnet dieses Studio daneben. Bilder, Schriften, Töne, Videos, 3D-Modelle und Zeichnungen öffnen im Designer Studio, UI-Designs und Abläufe im Dev Studio (*Einstellungen › Workbench › Studio folgt der Datei*). Ein Klick auf das Studio, in dem Sie schon sind, öffnet seine Startseite: Ihre **Neu …**-Schaltflächen legen sofort eine Datei an (im offenen Ordner, sonst in Dokumente) – *Neue Spielszene*, *Neue Vektorzeichnung (SVG)*, *Neues UI-Design*, *Neue Pixel-Art* und mehr.
- **Container und Bildschirme im UI-Designer**: *Anordnen › In Zeilen- / Spalten- / umbrechenden Container gruppieren* legt die ausgewählten Elemente in eine Box, die sie der Reihe nach anordnet (*Anordnung der Kinder*, *Abstand*, *Innenabstand*); wer die Box verschiebt, verschiebt ihren Inhalt, und Container lassen sich verschachteln. *Bei Klick gehe zu* verknüpft ein Element mit einer anderen `.ryui` im selben Ordner: Vorschau und exportiertes HTML öffnen diesen Bildschirm, React ruft `onNavigate(screen)` auf, QML sendet `navigate(screen)`. **React exportieren…** schreibt eine `.jsx`-Funktionskomponente.
- **Werkzeuge von Pixel Studio**: **Pinsel** (P) malt weiche, geglättete Striche; **Lasso** (Q) wählt beliebige Formen; **Zauberstab** (W) wählt einen Bereich einer Farbe innerhalb der *Toleranz* (ohne *Zusammenhängend*: diese Farbe überall); Umschalt erweitert die Auswahl, *Bearbeiten › Auswahl umkehren* kehrt sie um. *Bearbeiten › Transformieren…* (Strg+T) skaliert und dreht die Auswahl in jedem Winkel (scharf oder glatt), *Farben anpassen…* ändert Helligkeit, Kontrast und Sättigung mit Vorschau; dazu *Farben umkehren*, *Graustufen* und *Weichzeichnen…*. *Palette laden…* liest GIMP-`.gpl`-, JASC-`.pal`- und `.hex`-Paletten. Animierte GIFs öffnen mit allen Frames und lassen sich wieder als GIF speichern.
- **Abläufe** (*Dev Studio: Neuer Ablauf*, `.ryflow`): ein Programm aus Schritten — Ausgeben, Variable setzen, Wenn, Solange, Ende —, verbunden durch Ziehen von den Punkten eines Schritts zum nächsten. Ausdrücke sind Python (`x + 1`, `'Hallo ' + name`, `x % 2 == 0`, `len()`, `round()`…). **Ausführen** (F5), **Schritt** (F10), **Haltepunkt** (F9) und **Anhalten** führen es hier aus; der Reiter Ausführen zeigt die Ausgabe und jede Variable, der laufende Schritt wird hervorgehoben. **Blöcke** zeigt dasselbe Programm als verschachtelte Blöcke (wenn / dann / sonst, solange); **Python exportieren…** schreibt ein Skript mit derselben Ausgabe.
- **Shader** (*Dev Studio: Neuer Shader*, `.ryshader`): einen Fragment-Shader aus Knoten bauen — `uv`, `time`, `float`, `color`, Mathe (`mix`, `add`, `mul`, `sin`, `fract`, `length`) und ein `output` — indem Sie den Ausgang eines Knotens in den Eingang eines anderen ziehen. Der Graph wird zu GLSL und läuft beim Bearbeiten live auf einem Quad; **GLSL kopieren** und **Exportieren…** schreiben die `.frag`-Datei.
- **Dokumente** (nur lesen): **.docx**, **.hwpx** und **.hwp** (HWP 5, ohne passwortgeschützte oder Verteilungsdokumente) zeigen Text, Überschriften, fett / kursiv, Listen und Tabellen; **.xlsx** jede Tabelle als Gitter; **.pptx** den Text jeder Folie. **Exportieren…** speichert Markdown, HTML oder CSV. Bilder, Seitenlayout und Foliendesign werden nicht gezeigt.
- **3D-Modelle**: **.obj**, **.stl** und **.ply** öffnen in einem Betrachter: ziehen zum Drehen, Mausrad zum Zoomen, Doppelklick zum Zurücksetzen; **Drahtgitter** und **PNG exportieren…**. Nur die Form wird gelesen.
- **CAD-Zeichnungen**: **.dxf** (Text-DXF) zeigt Linien, Kreise, Bögen, Polylinien, Ellipsen, Punkte und Text in den Ebenenfarben; ziehen zum Verschieben, Mausrad zum Zoomen um die Maus, Ebenen ein- und ausblenden, **Exportieren…** als SVG oder PNG. Schraffuren, Bemaßungen und Blöcke werden als nicht gezeichnet aufgeführt.
- **Ton und Video**: *Designer Studio: Wellenform anzeigen* zeichnet einen Ton; darüber ziehen und **Auswahl ausschneiden…** speichert diesen Teil. *Designer Studio: Ton oder Video schneiden…* schneidet jeden Ton und jedes Video exakt. Alle Formate (WAV, MP3, M4A, FLAC, OGG, Opus, MP4, MOV…) liest und schreibt RYTE selbst – nichts muss installiert werden.
- **Android** (*Android: Geräte und Logcat*): die Geräte und Emulatoren, die adb sieht, ein Live-Logcat mit Mindeststufe und Textfilter, **APK installieren…** und **Bildschirmfoto** (in Bilder gespeichert und geöffnet). Benötigt adb aus den Android-SDK-platform-tools.
- **APK-Werkzeuge** (apktool): Rechtsklick auf eine `.apk` › **APK dekodieren (apktool)** entpackt sie daneben (Manifest, Ressourcen, smali); Rechtsklick auf den dekodierten Ordner › **APK bauen (apktool)** erzeugt `dist/<Name>-unsigned.apk` und richtet sie, wenn die Android-SDK-Build-Tools (zipalign, apksigner) und `~/.android/debug.keystore` vorhanden sind, aus und signiert sie mit dem Debug-Schlüssel als `dist/<Name>.apk`. Dasselbe tun *Android: APK dekodieren (apktool)…* und *Android: APK aus dekodiertem Ordner bauen (apktool)…*. apktool gibt es bei apktool.org (`brew install apktool`).

## Editoren: Dokumente, Tabellen, Folien, 3D, CAD, Ton, Video und Spiele

Neue Dateien: *Designer Studio: Neues Dokument… / Neue Tabelle… / Neue Präsentation… / Neue CAD-Zeichnung… / Neue 3D-Szene… / Neues Videoprojekt…* und *Dev Studio: Neue Spielszene…*. Alle Editoren können rückgängig machen und wiederholen und speichern mit Ctrl+S.
- **Dokumente** (.docx; öffnet auch .doc, .hwp, .hwpx, .odt, .rtf, .html, .md und .txt): Absatzformate (Titel, Überschrift 1–6, Zitat, Code), Schrift und Größe, fett, kursiv, unterstrichen, durchgestrichen, tief- und hochgestellt, Text- und Hervorhebungsfarbe, Ausrichtung, Zeilen- und Absatzabstand, Aufzählungen und Nummerierung, Einzug, Tabellen (Zeilen, Spalten, Zellen verbinden und teilen), Bilder, Links, Seitenumbrüche, Sonderzeichen, Suchen und Ersetzen sowie eine Wortzählung. Speichert .docx und exportiert PDF, ODT, HTML, Markdown und Text. Formate, die RYTE nicht schreiben kann (.doc, .hwp, .hwpx, .rtf), fragen beim Speichern nach einer neuen Datei.
- **Tabellen** (.xlsx, .xlsm; .xls öffnet auch): Formeln mit etwa 140 Funktionen (SUM, IF, VLOOKUP, XLOOKUP, SUMIFS, COUNTIFS, TEXT, Datum, Text und Statistik), Bearbeitungsleiste mit Namensfeld, Zahlenformate, Schriften, Farben, Rahmen, Ausrichtung, Umbruch, verbundene Zellen, Spaltenbreiten, nach unten / rechts ausfüllen und Reihen, AutoSumme, Zeilen und Spalten einfügen und löschen (Formeln folgen), Sortieren, Filtern, Suchen und Ersetzen, Diagramme (Säulen, Linien, Kreis, Balken; als PNG gespeichert) und mehrere Blätter. Kopieren und Einfügen verschiebt relative Bezüge. Speichert .xlsx, CSV, TSV und HTML.
- **Präsentationen** (.pptx; von .ppt nur der Text): Folien mit Layouts und Designs, Textfelder, Formen und Bilder; ziehen, Größe mit Fang ändern, Doppelklick bearbeitet Text; Sprechernotizen; **Vorführen** (F5 von Anfang an, Umschalt+F5 ab dieser Folie) mit Übergängen Überblenden, Schieben und Wischen; Export als PDF, PNG-Bild jeder Folie und Markdown-Gliederung.
- **3D** (.glb, .gltf, .obj, .stl, .ply, .fbx und .ryscene3d): Objekte mit Position, Drehung, Skalierung und Farbe; ziehen dreht, Rechtsziehen schwenkt, Mausrad zoomt; **G / R / S** verschieben, drehen und skalieren die Auswahl durch Ziehen, **X / Y / Z** sperren eine Achse, F passt ein; Grundkörper (Würfel, Kugel, Zylinder, Kegel, Torus, Ebene); Modelle importieren; Netzwerkzeuge (zusammenfügen, Normalen umkehren, Ursprung zur Mitte, auf den Boden setzen, Transformation anwenden). Speichert GLB, glTF, OBJ (mit MTL), STL, PLY und .ryscene3d; FBX ist schreibgeschützt.
- **CAD** (.dxf; .dwg über den kostenlosen ODA File Converter oder LibreDWG, eingestellt unter *Einstellungen › Office, 3D und CAD › DWG-Konverter*): Linien, Polylinien, Rechtecke, Kreise, Bögen, Text und Punkte zeichnen; Fang am Raster und an End-, Mittel- und Zentrumspunkten, Ortho (F8), eingegebene Punkte (`x,y` oder `@dx,dy`), Messen; Auswahl per Klick oder Rahmen, Ziehen verschiebt (Strg kopiert); verschieben, kopieren, drehen, skalieren, spiegeln und rechteckige Reihe; Ebenen (anzeigen, Farbe, aktuelle). Exportiert DXF R12, DWG, SVG, PNG und PDF.
- **Audioeditor** (WAV, MP3, M4A/AAC, FLAC, OGG Vorbis, Opus, WMA, WavPack und der Ton von Videos, alles in RYTE gelesen; *Einstellungen › Audio und Video › Ton im Audioeditor öffnen*): Wellenform- und Spektralansicht, Zoom, Auswahlen und Marker, Aufnahme vom Mikrofon, Ausschneiden, Kopieren, Einfügen, mischend Einfügen, Stille und Trimmen; Effekte mit Vorschau: verstärken, normalisieren (Spitze oder RMS), Blenden, umkehren, invertieren, DC entfernen, Tempo, Zeitdehnung und Tonhöhenänderung, die das jeweils andere behalten, parametrischer EQ, Kompressor, Hard-Limiter, Noise-Gate, Rauschminderung (erst ein Rauschprofil erfassen), Hall, Echo, Panorama, Stereobreite, Mono, Kanäle tauschen und Abtastratenwandlung; Ton- und Rauschgeneratoren; Statistik mit LUFS-Lautheit und Frequenzanalyse. Speichert WAV, MP3, M4A (AAC) und FLAC; ein Format, das es nicht schreiben kann (Opus, WMA…), wird als neue Datei gespeichert.
- **Videoeditor** (.ryvideo; *Designer Studio: Dieses Video im Videoeditor bearbeiten* beginnt eines aus einem Video): Video- und Audiospuren, Clips aus der Medienliste, verschieben, trimmen, teilen (S), Lücken schließen, Fang, Spuren stummschalten und ausblenden, Titel und Farbtafeln, Blenden, Helligkeit, Kontrast, Sättigung, Tempo, Lautstärke und Übergänge; Bildvorschau und Schnellvorschau ab Abspielkopf; Export als MP4 (H.264 mit AAC-Ton), animiertes GIF, PNG eines Bildes oder nur der Ton (WAV, MP3, M4A, FLAC).
- **Pixel Studio › Foto**: Weichzeichnen, Unscharf maskieren, Rauschen, Median, Relief, Kanten, Verpixeln, Vignette, Bewegungsunschärfe und Ölfarbe; Tonwertkorrektur, Gradationskurven, Farbton / Sättigung, Farbbalance, Belichtung, Dynamik, Farbtemperatur / Tönung, Schwellenwert, Tontrennung, Sepia und Auto-Tonwert; Verläufe, Reparieren, Text, Bildgröße und Zuschneiden auf die Auswahl. Bilder bis 12000×12000.

**Kompatibilität der Medien-Backends.** Die Audio-/Videoeditoren verwenden das FFmpeg-Plugin von Qt, sofern vorhanden. Qt-Versionen nur mit nativem Backend benötigen `ffmpeg` und `ffprobe` im PATH für Export, Stream-Metadaten und Videobilder (macOS prüft auch Homebrew-Pfade). WAV-Bearbeitung und GIF-/PNG-Export sind integriert. Der Ersatzpfad liest Video über eine gepufferte lokale Verbindung mit begrenztem Speicher und nutzt temporären Speicherplatz für Ton beim Video-/Audioexport. Abbruch oder Encoderfehler erhalten die vorhandene Zieldatei.

- **Vektoreditor** (SVG): Rechtsklick auf eine `.svg` › **Im Vektoreditor bearbeiten**, *Designer Studio: SVG im Vektoreditor bearbeiten…* oder *Designer Studio: Neue Vektorzeichnung…*. Mit **Auswahl** (V) eine Form wählen und sie, ihre Knoten (Quadrate) oder Kurvengriffe (Kreise) ziehen; Entf löscht den gewählten Knoten, ohne Knotenauswahl die Form. **Stift** (P): Klick für Ecken, Ziehen für glatte Kurven, Klick auf den ersten Knoten schließt, Enter oder Doppelklick beendet. **Füllung…**, **Keine Füllung**, **Kontur…** und das Breitenfeld gestalten die Auswahl; das Mausrad zoomt, die mittlere Taste verschiebt, jede Änderung lässt sich rückgängig machen. Rechtecke, Kreise, Ellipsen, Linien und Polygone werden beim Bearbeiten zu Pfaden; Gruppen mit ihren Transformationen, Verläufe, Text und Stile bleiben, wie sie sind. KI und Erweiterungen bearbeiten ihn auch (kind `vector`). Umschalt+Klick wählt weitere Formen: eine ziehen bewegt alle, **Kombinieren** (*Vereinen*, *Vordere von hinterer abziehen*, *Überlappung behalten*; Kurven werden zu vielen kurzen Linien) oder **Align** (ausrichten; eine einzelne an der Seite). Formen in verschachtelten `<svg>` lassen sich an Ort und Stelle bearbeiten. **Text** (T) setzt per Klick einen Text; ziehen verschiebt ihn, Doppelklick (oder Klick mit dem Textwerkzeug) ändert die Wörter. **Layers** (Ebenen) rechts listet die Formen von oben: eine wählen, nach vorne oder hinten bewegen oder ausblenden.
- **Spielszenen** (Dev Studio, `.ryscene`): RYTEs eigene 2D-Spiel-Engine. Objekte (Formen, Sprites, Text) platzieren und Komponenten geben: einen Körper mit Schwerkraft, einen Collider, eine Kamera oder *fest auf dem Bildschirm* für ein HUD. Fertige Verhalten hinzufügen (Jump-’n’-Run- oder Draufsicht-Spieler, drehen, bewegen, folgen, Bildschirmrand umbrechen, außerhalb zerstören, blinken, Spawner, sammelbar, Schaden), Ereignisse ohne Code schreiben — bei *Start*, *jedem Bild*, *Taste gedrückt / gehalten*, *Kollision mit einem Tag*, *Klick* oder *alle N Sekunden*, optional *nur wenn* ein Ausdruck wahr ist, *Variable setzen / erhöhen, bewegen, bewegen nach, Geschwindigkeit setzen, Impuls, drehen, aus Vorlage erzeugen, zerstören, Ton abspielen, Text setzen, zeigen, verbergen, Szene wechseln, neu starten* — oder JavaScript pro Objekt schreiben (`onStart`, `onUpdate`, `onCollide`, `onKey`, `onClick`). **Spielen** (F5) startet es in RYTE, Esc stoppt; **Spiel exportieren…** erstellt eine HTML5-Seite mit Spiel, Engine und allen Assets, einen Web-App-Ordner (PWA), den Spieler installieren und offline nutzen können, sobald er auf einem HTTPS-Server liegt, oder eine Zip für itch.io; vorher prüft es, ob Assets fehlen. Ein Sprite-Sheet kann benannte Animationen enthalten (*Animationen*: `idle 0-3, run 4-9@12, jump 10-12 once`); *Startanimation* wählt die erste, die Aktion *Animation abspielen* wechselt. Eine **Kachelkarte** zeichnet ein Level aus Zeichenzeilen (`#`-Wände kollidieren; Farbe je Zeichen), **Partikel** machen Feuer, Rauch oder Funken (*Partikelstoß* stößt viele auf einmal aus), und *Musik abspielen*, *Musik stoppen* und *Musiklautstärke setzen* steuern eine Hintergrundmusik in Schleife. *Wert animieren (Tween)* bewegt, skaliert, dreht oder blendet ein Objekt in der angegebenen Zeit weich, mit einer Kurve (ease in / out, bounce, back). *Bildschirm wackeln lassen* schüttelt die Kamera, *Spieltempo festlegen* ergibt Zeitlupe oder Pause (0), und *Spiel speichern* / *Gespeichertes Spiel laden* behalten die Variablen zwischen zwei Starts (in RYTEs App-Daten; in einem exportierten Spiel im Browser-Speicher). Ausdrücke können `random(a, b)`, `randint(a, b)`, `min`, `max`, `abs`, `floor`, `ceil`, `round`, `sqrt`, `clamp(v, a, b)`, `sin` und `cos` (Grad), `atan2(y, x)`, `distance(x1, y1, x2, y2)` und `count("Tag")` aufrufen.
- **Spiele debuggen**: Während ein Spiel läuft, halten **Pause** (F6) und **Ein Bild weiter** (F10, 1/60 s) es an. Wählen Sie ein Ereignis und drücken Sie **● Haltepunkt**, damit das Spiel anhält, wenn dieses Ereignis ausgeführt wird (auch während des Spiels); die Ereignisse des letzten Bildes werden hervorgehoben, und der Tab **Überwachung** zeigt die Variablen sowie Position und Geschwindigkeit des gewählten Objekts. Der KI-Chat kann das laufende Spiel lesen (Zeit, Variablen, Positionen, ausgeführte Ereignisse) und es anhalten oder Bild für Bild ausführen. *Einstellungen › KI › Berechtigung: Studio-Editoren ändern* (auch im Chat unter ⋯ › Berechtigungen) legt fest, was die KI mit einer geöffneten Spielszene, einem UI-Entwurf oder einem anderen Studio-Editor tun darf: *Nur lesen*, *Jedes Mal fragen* oder *Alles erlauben*; jede Änderung landet im Log Center (Kategorie AI).
- **Tilemaps malen**: *Hinzufügen › Tilemap (Level)* legt ein Level an; wählen Sie es und öffnen Sie den Tab **Kacheln**. Kachel wählen, **Kacheln malen** einschalten und in der Szene klicken oder ziehen: **Pinsel** malt Kachel für Kachel, **Füllen** füllt den zusammenhängenden Bereich derselben Kachel, **Radieren** löscht; ein Strich ist ein Rückgängig-Schritt, Ziehen mit rechts verschiebt weiterhin. **+ Farbkachel…** fügt eine farbige Kachel hinzu, **Fest (blockiert)** lässt die gewählte Kachel Körper aufhalten. Mit einem *Tileset-Bild* in den Eigenschaften teilt **In … Kacheln teilen** es nach der Kachelgröße, und jede Kachel daraus kann gemalt werden.
- **Animator (Animationszustände)**: Ein Sprite mit *Animationen* kann im Tab **Animator** selbst die Clips wechseln: Jede Zeile nennt *From* (oder *Beliebig*), *To* und *When* (eine Bedingung wie `speed > 10`, `!grounded` oder `hurt == 1`; leer wartet sie auf das Ende eines einmal abgespielten Clips). Die Zeilen werden jedes Bild von oben nach unten geprüft, die erste passende gilt. Das Diagramm zeigt Zustände und Pfeile und hebt während des Spiels die laufende Animation hervor.
- **Lichter, Parallax, Wegfindung, Keyframes und Assets**: *Szene › Szeneneinstellungen…* hat *Dunkelheit für Lichter*; Objekte mit einer **Licht**-Komponente erhellen dann die Dunkelheit um sich (Farbe, Radius, Helligkeit), in RYTE wie in exportierten Spielen. *Parallax* in den Eigenschaften bewegt ein Objekt langsamer als die Kamera (0 bleibt auf dem Bildschirm, 0,5 halbe Geschwindigkeit), und *Seitlich wiederholen* bei einem Sprite ergibt einen endlosen Hintergrund. Das Verhalten **Weg finden zu** läuft um die festen Kacheln einer Kachelkarte herum zu einem benannten Objekt; Skripte können `game.findPath(x1, y1, x2, y2)` aufrufen. *Szene › Ebenen sperren…* verhindert, dass Objekte dieser Ebenen in der Szene gewählt oder gezogen werden (die Liste wählt sie weiterhin). Der Tab **Zeitachse** setzt Keys für Position, Drehung, Größe und Ausblenden: auf den Streifen klicken, um eine Zeit zu wählen, das Objekt verschieben oder ändern, dann *Aktuelle Werte als Key*; *Länge* und *Wiederholen* bestimmen die Wiedergabe. Der Tab **Assets** zeigt die Bilder und Sounds der Szene: ein Bild in die Szene ziehen, um es zu platzieren, Doppelklick gibt es dem gewählten Sprite.
- **Desktop-Programm**: *Spiel exportieren… › Desktop-Programm* erzeugt ein Programm, das das Spiel in einem eigenen Fenster spielt (F11 Vollbild) — unter macOS eine `.app`, sonst einen Ordner mit dem Programm und einem Ordner `game`. Wird `macdeployqt` oder `windeployqt` gefunden, werden die Qt-Bibliotheken mitkopiert, damit es auf anderen Computern läuft; sonst (und unter Linux) muss Qt 6 installiert sein.
- **UI-Designs als Apps**: *Dev Studio: App ausführen* öffnet die `.ryui` als echtes Fenster. *Dev Studio: App-Fenstereinstellungen…* wählt rahmenloses Fenster, eigene Titelleiste, Rahmenfarbe und -breite, abgerundete Ecken, Größenänderung, immer im Vordergrund und Deckkraft; *App-Skript bearbeiten…* und *Klick-Skript der Auswahl bearbeiten…* fügen JavaScript hinzu (`app.text`, `app.setText`, `app.value`, `app.show` / `hide`, `app.navigate`, `app.message`, `app.setTitle`, `app.close`, `app.vars`).

## Fenster, Projekte und der Launcher

- **Neues Fenster**: *Datei › Neues Fenster* (**Ctrl+Shift+N**) oder unter macOS Rechtsklick auf RYTE im Dock › **Neues Fenster**. Jedes Fenster ist unabhängig und startet auf der Startseite, wo **Neues Projekt…** nach Ort und Namen fragt und den neuen Ordner öffnet.
- **Einzeldateimodus**: Wird eine Datei allein geöffnet (Doppelklick, *Öffnen mit › RYTE*, `ryte --gui file.html`), während kein Ordner offen ist, wird das Fenster zu einem *undefinierten Projekt*: Nur diese Datei wird dort bearbeitet; Öffnen, Ablegen oder Schnellöffnen von anderem wird abgelehnt, mit der Wahl, den Modus zu verlassen oder es in einem neuen Fenster zu öffnen. *Datei › Einzeldateimodus verlassen* beendet ihn; *Einstellungen › Workbench › Einzeldateimodus* schaltet ihn aus.
- **Einrichtungsassistent**: Beim allerersten Start fragt RYTE nach Anzeigesprache, Theme, Editor-Schrift und -Größe und Tastenkombinationen (VS Code, JetBrains oder Sublime Text). *Hilfe › Einrichtungsassistent…* startet ihn erneut.
- **Launcher** (die ⚡-Schaltfläche neben dem Suchfeld, **Ctrl+Alt+Shift+T**): eine Suche über alle Einstellungen, Themes, das Theme Studio, Befehle und offene Editoren; alles andere wird zur Google-Suche. Die Suche im Text der Projektdateien bleibt **Ctrl+Shift+F**.

## Asset-Prüfung und Shader-Vorschau

- Beim Öffnen des Ordners werden seine Bilder und Sounds geprüft (*Ansicht › Assets: Größen und Auflösungen prüfen* prüft erneut): Dateien über der für Mobilgeräte und Web empfohlenen Größe, Bilder mit mehr als 2048 Pixeln pro Seite und in Unity-, Godot- oder Unreal-Projekten sowie textures- / sprites-Ordnern Texturen, deren Seiten keine Zweierpotenz sind. Sie erscheinen unter „Probleme“ mit einer Schaltfläche **Komprimieren**: Bilder werden verkleinert (auf Zweierpotenzen, wenn das gemeldet wurde) und neu kodiert; Sounds werden in RYTE neu kodiert (WAV mit 16 Bit und 44,1 kHz, MP3 und M4A mit 128 kbit/s). Das Original bleibt im Datenordner von RYTE (asset-backups). Die Grenzen stehen unter *Einstellungen › Assets*.
- **Shader-Vorschau**: ▶ auf einer .frag-, .glsl-, .hlsl-, .fx- oder Unity-.shader-Datei (oder *Ansicht › Shader: Live-Vorschau öffnen*) zeichnet sie neben dem Editor und zeichnet beim Tippen neu. Wechseln Sie zwischen Kugel, Würfel und Sprite, einer Schachbrett-, UV- oder Alpha-Textur (oder einem eigenen Bild), einem Vorschaulicht, Drehung und Hintergrund; Kompilierfehler erscheinen darüber. GLSL, Shadertoy-`mainImage`, HLSL und ShaderLab-Fragmentprogramme funktionieren: HLSL und ShaderLab werden nach GLSL übersetzt, mit verbundenen Properties-Standardwerten, `_Time` und Textur. Include-Dateien der Engine (UnityCG-Funktionen und ähnliches) sind nicht verfügbar, und alle Texturen nutzen die Vorschautextur.

# Workbench und Layout

Das Fenster besteht aus abgerundeten Panels:

- **Aktivitätsleiste** (ganz links): Explorer, Suche, Quellcodeverwaltung, Projekt, Ausführen und Debuggen, unten Theme Studio und Einstellungen. Ein erneuter Klick auf das aktive Symbol blendet die Seitenleiste aus.
- **Entwicklungswerkzeuge** (die `</>`-Schaltfläche links neben dem Suchfeld oben): ein Menü mit *Kodieren / Dekodieren* (Base64, URL, Hex, JWT …), Jupyter, Profiler, Abdeckung, Datenbank-Client, Docker, Dev Containern, Remote-Entwicklung, Zusammenarbeit, Reversing-Emulator und Paketanalyse.
- **Entwickler-Kits** (die sieben Schaltflächen rechts von `</>`): API-Werkbank, Code-Karte, Lasttest, Übersetzungseditor, geplante Jobs, Abhängigkeiten und Bildschirmaufnahme. Jedes ist auch ein Befehl in der Befehlspalette.
- **Primäre Seitenleiste**: zeigt die in der Aktivitätsleiste gewählte Ansicht.
- **Editorbereich**: Tabs der geöffneten Dateien. Mit Strg+\ teilen, um Dateien nebeneinander zu sehen; jeder Teil ist eine *Editorgruppe*. Ziehen Sie einen Tab oder Dateien an den linken, rechten, oberen oder unteren Rand eines Editors, um ihn dort zu teilen.
- **Sekundäre Seitenleiste**: die Gliederung der aktuellen Datei.
- **Panel**: Terminal, Ausgabe, Probleme, Verweise und Debugkonsole.
- **Statusleiste**: Git-Branch, Probleme, Cursorposition, Einrückung, Codierung, Sprache, Python-Interpreter, Sprachserverstatus und Design. Ein Klick auf einen Eintrag öffnet die passende Aktion.

## Layout-Schaltflächen

Die vier Schaltflächen oben rechts blenden die primäre Seitenleiste (Strg+B), das Panel (Strg+J) und die sekundäre Seitenleiste (Strg+Alt+B) ein und aus. Die erste öffnet **Layout anpassen**: jeden Teil ein- oder ausblenden, Seitenleiste links oder rechts, Panel unten, links oder rechts, Zen-Modus (Strg+K Z) und Vollbild (F11).

## Tabs

Tabs lassen sich per Ziehen umsortieren; aus der Tableiste auf eine andere Gruppe gezogen wandern sie dorthin, an den Rand eines Editors gezogen teilen sie ihn. Rechtsklick: Schließen, Andere schließen, Rechts teilen, Pfad kopieren und Im Explorer anzeigen. Ein Punkt (●) markiert ungespeicherte Änderungen. Strg+Bild ab und Strg+Bild auf wechseln, Strg+W schließt.

Passen nicht alle Tabs, scrollt die Tableiste (Mausrad oder Pfeile) und die Tabs behalten ihre vollen Titel; die Ränder blenden aus, wo weitere Tabs verborgen sind, und ▾ rechts listet alle geöffneten Editoren. *Workbench › Tabbreite › Bei Platzmangel verkleinern* macht Tabs zuerst schmaler.

Ctrl+K Ctrl+W schließt alle Editoren, Ctrl+K U die gespeicherten. **Ctrl+Shift+T** öffnet den zuletzt geschlossenen Editor erneut. **Ctrl+R** (Zuletzt geöffnet) listet zuletzt verwendete Ordner und Dateien; Datei › Neues Fenster (Ctrl+Shift+N) öffnet ein weiteres Fenster.

## Letzte Orte, Notiz-Tabs und ungespeicherte Änderungen

- **Strg+Tab** (unter macOS Control+Tab) zeigt die zuletzt bearbeiteten Stellen mit einer Codevorschau. Strg gedrückt halten und mit Tab nach unten (Umschalt+Tab nach oben) wählen; beim Loslassen springt RYTE dorthin.
- **Notiz-Tabs** (Datei › Neuer Notiz-Tab…) sind Notizen, die RYTE ohne Datei für Sie aufbewahrt. Wählen Sie eine Sprache für Syntaxfarben; nach einem Neustart sind sie wieder da. *Notiz-Tab öffnen…* listet sie, *Notiz-Tab löschen* entfernt einen.
- **Hot Exit**: RYTE schließt ohne Nachfrage zu ungespeicherten Änderungen und stellt sie beim nächsten Start wieder her, auch unbenannte Dateien (*Dateien › Hot Exit*).
- **Ziehen und Ablegen**: Dateien auf einem Editor ablegen öffnet sie, am Rand in einer neuen Teilung. Mit gedrückter **Umschalttaste** werden stattdessen ihre (relativen) Pfade an der Stelle eingefügt; auf dem Terminal abgelegt werden die Pfade in Anführungszeichen eingetippt.

## Befehlspalette und Schnell öffnen

- **Strg+P** — Datei nach Namen finden. `:` und eine Zahl springen zu einer Zeile.
- **Strg+Umschalt+P** — beliebigen Befehl ausführen.
- **Strg+Umschalt+O** — zu einem Symbol (Funktion, Klasse…) der aktuellen Datei springen.
- **Strg+G** — zu einer Zeile gehen.
- Koreanisch lässt sich mit den Anfangskonsonanten suchen: `ㅍㅇㅇㄱ` findet *파일 열기* (Befehlspalette, Schnellöffnen und Einstellungen).
- Beim Aufzeichnen eines Tastenkürzels und in der Befehlspalette (wenn die Oberfläche nicht Koreanisch ist) schaltet die Eingabemethode auf Englisch und danach zurück (*Workbench › Auf englische Eingabe umschalten*).

Das Suchfeld oben im Fenster (*Befehlscenter*) öffnet ebenfalls Schnell öffnen.

## Befehlskonsole: alles über die Tastatur

- **Ctrl+Alt+;** öffnet die Befehlskonsole (*Ansicht › Befehlskonsole*), auch über einem offenen Dialog. `COMMAND.HELP` zeigt die Befehlsgruppen, `COMMAND.SEARCH "save all"` findet einen Befehl, **Tab** ergänzt Namen und Argumente, **↑ ↓** blättert im Verlauf.
- Jeder Menübefehl hat einen Namen: *Datei › Alle speichern* ist `COMMAND.FILE.SAVE_ALL`, *Git: Pull* ist `COMMAND.GIT.PULL`. Groß- und Kleinschreibung zählt nicht, und das Ende eines Namens genügt, wenn es eindeutig ist (`COMMAND.SAVE_ALL`). Argumente mit Leerzeichen kommen in Anführungszeichen, `name=wert` geht auch.
- **Ctrl+Shift+Alt+;** (oder `COMMAND.GUI.INSPECT`) setzt eine Nummer auf alles, was auf dem Bildschirm bedienbar ist. Danach wirken `COMMAND.CLICK 12`, `COMMAND.INPUT 23 "Text"`, `COMMAND.SETVALUE 31 75`, `COMMAND.TOGGLE 42`, `COMMAND.FOCUS 5` und `COMMAND.INSPECT 15` darauf. Hat sich der Bildschirm geändert, verweigert die Nummer, statt etwas anderes zu treffen.
- Dialogschaltflächen gehen nach ihrer Rolle, nicht nach ihrem Text: `COMMAND.CLICK.OK`, `COMMAND.CLICK.CANCEL`, `COMMAND.CLICK.YES`. `COMMAND.GUICLOSE.CURRENT` schließt den vorderen Dialog oder das Popup wie Abbrechen.
- `COMMAND.CURSOR.MOVE`, `COMMAND.CURSOR.CLICK`, `COMMAND.CURSOR.DRAG` und `COMMAND.CURSOR.SCROLL` bewegen einen eigenen Zeiger innerhalb der RYTE-Fenster (nie anderswo auf dem Bildschirm) für Leinwände und Ansichten. `COMMAND.INPUT.TEXT` und `COMMAND.INPUT.KEY CTRL+S` tippen Text und drücken Tasten.
- Mehrere Zeilen zwischen `COMMAND.BEGIN` und `COMMAND.END`, oder auf einmal eingefügt, laufen als Makro Schritt für Schritt (**Esc** stoppt). `COMMAND.MACRO.RECORD name` schreibt mit, was Sie ausführen, Menüs und Tastenkürzel eingeschlossen; `MACRO.RUN`, `MACRO.PREVIEW`, `MACRO.DEBUG` und `MACRO.EDIT` verwenden es. Makros kennen `SET`, `$Variablen`, `REPEAT`, `IF`, `FUNCTION`/`CALL`, `WAIT` und `ON.ERROR CONTINUE`.
- `COMMAND.ALIAS`, `COMMAND.FAVORITE` und `COMMAND.HISTORY` behalten Ihre eigenen Kurznamen und Zeilen. *Hilfe › Befehlshilfe* durchsucht alle Befehle, und `COMMAND.HELP.EXPORT datei.md` schreibt die ganze Referenz. `COMMAND.SYSTEM.COVERAGE` berichtet, was die Befehle erreichen.
- Menübefehle laufen genau wie aus dem Menü, mit denselben Rückfragen und demselben Rückgängig. Getippter Text und Einstellungswerte bleiben aus dem gespeicherten Verlauf und dem Protokoll heraus.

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
- **Alle aufklappen und Screenshots**: Die ⌄-Schaltfläche (oder *Explorer: Alle Ordner aufklappen*) öffnet alle Ordner außer denen in *Bei „Alle aufklappen“ geschlossen lassen* (standardmäßig `node_modules`, `.git`, `build` …; Rechtsklick auf einen Ordner › *Von „Alle aufklappen“ ausnehmen*). Rechtsklick › *Im Screenshot-Modus ausblenden* markiert Dateien und Ordner, die *Ansicht: Screenshot-Modus umschalten* verbirgt (blass, solange der Modus aus ist). Die Bild-Schaltfläche öffnet *Screenshot des Ordnerbaums*: Einträge abwählen, Ordner auf- oder zuklappen, Vorschau ansehen, dann kopieren oder als PNG speichern.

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

- Klicke in der Statusleiste auf die Codierung für **Mit Codierung erneut öffnen** oder **Mit Codierung speichern**: UTF-8, UTF-8 mit BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 und mehr. Mit *Codierung erraten* öffnen sich Dateien, die kein gültiges UTF-8 sind, in der Codierung, zu der ihre Bytes am besten passen, und ein Hinweis sagt welche.
- Klicke auf LF/CRLF, um die Zeilenenden zu ändern, und auf den Einzug, um zwischen Tabstopps und Leerzeichen zu wechseln, die Größe zu ändern oder ihn neu zu erkennen.
- **.editorconfig**-Dateien werden befolgt: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` und `insert_final_newline` (*Dateien › EditorConfig*).

# Komfortfunktionen

## Tabs und Gruppen

- Ein Klick im Explorer öffnet einen **Vorschau-Tab** (Titel kursiv), den der nächste Klick wiederverwendet; Doppelklick, Bearbeiten oder Strg+K Enter behält ihn (*Workbench › Vorschau-Tabs*).
- Mittelklick schließt einen Tab; Doppel- oder Mittelklick auf die leere Tableiste legt eine neue Datei an. Strg/⌘+Klick und Umschalt+Klick wählen mehrere Tabs, die man zusammen schließt oder zieht.
- Dateien mit gleichem Namen zeigen den Ordner, der sie unterscheidet (`index.ts · src`). Beim Überfahren eines Tabs erscheinen die ersten Zeilen der Datei.
- Rechtsklick auf einen Tab: **Tabfarbe**, *Gruppe sperren* (neue Editoren öffnen woanders), *In neuem Fenster öffnen* (oder den Tab aus dem Fenster ziehen) und *Unten teilen*. Angeheftete Tabs zeigen nur ihr Symbol.
- Die ▾-Schaltfläche listet die Tabs einer Gruppe. Strg+1…9 springen zu einem Tab (9 ist der letzte). Doppelklick auf die Linie zwischen Gruppen macht sie gleich groß; *Editor-Layout umkehren* (Umschalt+Alt+0) tauscht Zeilen und Spalten.
- *Workbench*-Einstellungen: Tabs umbrechen, gleich breite Tabs, Grenze für offene Editoren, aktive Gruppe vergrößern. Die Teilung kommt nach einem Neustart zurück, und Strg+Umschalt+T öffnet eine geschlossene Gruppe wieder.

## Tipphilfen

- Automatisch geschlossene Klammern und Anführungszeichen sind blass, bis man sie übertippt; die { }-Schaltfläche in der Statusleiste schaltet das automatische Schließen ein und aus.
- Enter in einem String teilt ihn so, wie die Sprache Strings verbindet; Enter in einem Kommentar setzt ihn fort. Leere Zeilen verlieren die Einrückung, die man dort gelassen hat.
- Strg+; setzt oder entfernt `;` am Zeilenende. *Kommas am Ende ordnen* und *Auswahl neu einrücken* räumen Listen und eingefügte Blöcke auf.
- Bekannte Tippfehler werden beim Tippen korrigiert (`teh` → `the`); Rückgängig bringt das Getippte zurück. Eigene Korrekturen unter *Editor › Eigene Tippfehler-Korrekturen*.
- *Editor › Rückgängig-Schritte* macht wortweise oder nach Pausen rückgängig; *Datei › Rückgängig-Verlauf…* springt zu jedem Schritt. *Datei zurücksetzen* lässt sich selbst rückgängig machen.
- Die **AB**-Schaltfläche beim Ersetzen erhält die Schreibweise: `foo` → `bar`, `Foo` → `Bar`, `FOO` → `BAR`.

## Kopieren und Einfügen

- Strg+C ohne Auswahl lässt die kopierte Zeile kurz aufleuchten. Kopierter Code behält in Dokumenten und Mails seine Syntaxfarben. *Ohne Einrückung kopieren* und *Verweis kopieren…* (Pfad:Zeile, Markdown, Remote-Link) stehen unter Werkzeuge › Dateien.
- Nach dem Einfügen bietet eine kleine Schaltfläche: Nur-Text, angepasste oder ursprüngliche Einrückung, als String oder **JSON als Typen** (TypeScript, Python, Go, Rust, C#, Java, Kotlin, Swift, C++).
- In Markdown wird ein über markiertem Text eingefügter Link zu `[Text](Link)`, Tabellenzellen werden zur Tabelle und formatierter Webtext zu Markdown.
- Im Dateimanager kopierte Dateien werden im Editor als relative Pfade und im Explorer als Dateien eingefügt (Strg+C / Strg+V dort kopiert Dateien).

## Mehr Kopieren, Einfügen und Ziehen

- Mit mehreren Cursorn bekommt beim Einfügen von genauso vielen Zeilen jeder Cursor seine Zeile. Ein in Markdown eingefügter Screenshot fragt nach einem Dateinamen; eingefügter Text, der wie ein Passwort oder API-Schlüssel aussieht, löst eine Warnung aus.
- **Alt+Ablegen** einer Quelldatei auf Code fügt ihre `#include`- / `import`- / `require`-Zeile ein; auf HTML oder CSS abgelegte Bilder werden zu `<img>` / `url()`. Beim Ziehen markierten Texts erscheint die Zielstelle; mit Alt wird kopiert statt verschoben. Ein Tab auf dem Terminal tippt seinen Pfad, im Finder / Explorer wird die Datei kopiert. Auf einen Explorer-Ordner gezogener Text wird zu einer neuen Datei.
- **Farbcodes** (`#e53935`, `rgb()`, `hsl()`) haben davor ein kleines Farbfeld; ein Klick wählt eine Farbe und der Code folgt in derselben Schreibweise (*Editor › Farbfelder*).

## Sich zurechtfinden

- Strg+F mit mehreren markierten Zeilen sucht nur darin (≡). Die Suchleiste zeigt `3 / 27`, die Bildlaufleiste markiert Treffer und Probleme und zeigt beim Überfahren den Code an dieser Stelle. Die Suchleiste lässt sich ziehen und merkt sich ihre Optionen pro Datei. Zweimal Escape entfernt die Hervorhebungen.
- Nach „Gehe zu Definition“ bringt `← Datei:Zeile` in der Statusleiste zurück; ein Klick auf `Zeile, Spalte` öffnet „Gehe zu Zeile“. F8 / Umschalt+F8 zeigen das Problem unter seiner Zeile. Alt+F3 / Umschalt+Alt+F3 springen zum nächsten / vorherigen Vorkommen des Wortes.
- Strg+P zeigt zuerst die zuletzt geöffneten Dateien und versteht `main.cpp:42`, `main.cpp@run` und Pfadstücke wie `ui/main`. In „Gehe zu Symbol“ (Strg+Umschalt+O) gruppiert `:` nach Art. Strg+Umschalt+; bringt die Tastatur in die Breadcrumbs. Ein Klick auf eine Sticky-Scroll-Zeile springt ans Ende des Blocks, Strg+Klick an den Anfang.
- Die Suche (Strg+Umschalt+F) hat Chips für geöffnete Dateien, geänderte Dateien und den aktuellen Ordner; ein Doppelklick auf ein Ergebnis ändert die Zeile direkt. Seit dem Öffnen geänderte Zeilen tragen eine dünne Markierung in der Randleiste.

## Dateien

- Im Explorer springt Tippen zu einem Namen (auch mit koreanischen Anfangskonsonanten), **Leertaste** zeigt eine Vorschau ohne Tab. Neue Dateien schlagen die übliche Endung des Ordners vor; Umbenennen markiert den Namen ohne Endung. Rechtsklick: *Duplizieren*, *Alle aufklappen / einklappen*, *Zu Favoriten hinzufügen*, Zeilenenden oder Codierung *umwandeln*. Die Schaltflächen oben klappen Ordner ein, zeigen versteckte und ausgeschlossene Dateien, folgen der aktiven Datei und ändern die Sortierung (auch nach Größe). Mehrere markierte Dateien zeigen eine Leiste mit Kopieren, Vergleichen, Stagen und Papierkorb. Kürzlich geänderte Dateien bekommen einen Punkt.
- Beim Umbenennen einer Datei wird angeboten, die Importzeilen anzupassen, die sie nennen. Eine Datei außerhalb des Arbeitsbereichs bietet an, ihren Ordner hinzuzufügen. Große Dateien lassen sich schreibgeschützt öffnen. Schreibgeschützte Dateien zeigen 🔒 und speichern mit *Speichern unter*. Ändert sich eine Datei auf der Festplatte, während Sie ungespeicherte Änderungen haben, bietet eine Leiste Vergleichen, Meine behalten und Version von der Festplatte. Beim Speichern wird ein gelöschter Ordner neu angelegt.

## Weitere Bearbeitungshilfen

- **Strg+Alt+'** wechselt die Anführungszeichen der Zeichenkette am Cursor (' → " → `) und passt die Escapes an. *Umgebende Klammern oder Anführungszeichen ändern…* tauscht `( )` gegen `[ ]`, `" "` usw.; *Umgebende Klammern oder Anführungszeichen entfernen* löscht sie. **Strg+Alt+I** wählt den Inhalt der nächsten Klammern oder Anführungszeichen aus, ein zweites Mal samt Klammern.
- **Strg+Alt+T** (*Wert umschalten*) dreht den Wert am Cursor um: `true` ↔ `false`, `on` ↔ `off`, `left` ↔ `right`, `==` ↔ `!=`, `&&` ↔ `||` … (eigene unter *Editor › Eigene Umschaltwerte*). *Duplizieren und Original auskommentieren* behält eine auskommentierte Kopie darüber. *Umschließen mit…* setzt die ausgewählten Zeilen in `if`, `for`, `try`, eine Region oder ein Tag der Dateisprache.
- **Makros**: Strg+Alt+R startet und beendet die Aufnahme dessen, was du im Editor tippst (die Statusleiste zeigt dabei ●), Strg+Alt+P spielt es als ein Rückgängig-Schritt ab.
- Bewegen: Strg+Alt+← / → (⌃⌥ unter macOS) springen um Teile von camelCase- und snake_case-Wörtern, mit Umschalt zum Auswählen, mit Rücktaste / Entf zum Löschen. Strg+↑ / ↓ (⌃Bild↑ / ⌃Bild↓ unter macOS) scrollen eine Zeile, ohne den Cursor zu bewegen. Strg+K L setzt die Cursorzeile mittig, dann oben, dann unten. „Gehe zu Zeile“ (Strg+G) versteht auch `50%`, `+10`, `-5` und `$`.
- Einklappen: Strg+K Strg+1 … 5 klappen diese Ebene ein, Strg+K Strg+/ die Blockkommentare, Strg+K Strg+- alles außer um den Cursor, Strg+K Strg+L schaltet das Einklappen am Cursor um. Strg+K Strg+P springt zur Zeile, die den umschließenden Block öffnet.
- Gehe zu: Alt+F5 / Umschalt+Alt+F5 zur nächsten / vorherigen Änderung (Git), Strg+F8 / Strg+Umschalt+F8 nur zum nächsten / vorherigen Fehler, **Alt+O** zwischen C/C++-Header und Quelle, *Gehe zur Test- oder Implementierungsdatei* zwischen `foo.ts` und `foo.test.ts`, `util.py` und `test_util.py` …
- Einstellungen: *Nach dem Auskommentieren nach unten*, *Beim Einfügen formatieren*, *Nur geänderte Zeilen kürzen*, *Zahlenumrechnung beim Darüberfahren* (hexadezimal, binär, oktal und Zeichen), *Fokusmodus* (blendet alles außer dem Block am Cursor ab).

## Nummerierte Einträge, Mosaik und Code-Screenshots

- **Nummerierte Einträge** (*Werkzeuge › Nummerierte Einträge*, für die ausgewählten Zeilen oder die ganze Datei): *Ab 1 neu nummerieren* repariert eine Liste, nachdem ein Eintrag gelöscht oder verschoben wurde (aus 1. 3. 4. wird 1. 2. 3., und eine Liste, die bei 123 beginnt, beginnt bei 1); *Ab der ersten Nummer neu nummerieren* zählt ab dem Listenanfang weiter. Verschachtelte Listen zählen für sich. *Nummerierung prüfen* nennt übersprungene, doppelte und vertauschte Nummern, ohne etwas zu ändern; *Stil ändern…* wechselt zwischen 1. 1) (1) a. A. i. I. 가. ① 1번; *Reihenfolge umkehren* dreht die Einträge (samt Zeilen darunter) um. Markdown und reiner Text nutzen jede Zeile; im Code ändern sich nur Kommentare und der Text eines Strings wie `print("2. …")`, der Code selbst bleibt unberührt. Datumsangaben wie `2024. 3. 15.`, Überschriften, Codeblöcke und Listen mit nur einem Eintrag bleiben, wie sie sind.
- **Mosaik** (*Auswahl verpixeln* im Kontextmenü des Editors oder in der Palette): verdeckt den ausgewählten Code auf dem Bildschirm für Screenshots, Streams und Bildschirmfreigabe. Der Text bleibt in der Datei und lässt sich bearbeiten; das Mosaik folgt den Änderungen. Erneut rechtsklicken für *Mosaik entfernen*, oder *Alle Mosaike entfernen*.
- **Code-Screenshots** (*Code-Screenshot…*): die ausgewählten Zeilen (oder die Datei) als Bild mit Farben, Zeilennummern und Fensterrahmen. Darauf zeichnen mit Bleistift, Stift, Pinsel, Textmarker, Rechteck, Ellipse, Pfeil und Text, und ein Mosaik über alles ziehen, was verborgen sein soll; Strg+Z macht rückgängig. Mosaike und verborgene Geheimnisse aus dem Editor bleiben auch im Bild verborgen. **Kopieren** legt es in die Zwischenablage, **Als PNG speichern…** speichert es.

## Archive und Programme

- **Ton und Video umwandeln** (*Designer Studio: Ton oder Video umwandeln…*, oder *Umwandeln…* bei Dateien und Ordnern im Explorer): viele Dateien hineinziehen oder hinzufügen, Format — MP3, M4A, OGG, Opus, FLAC, WAV, AIFF, WMA, MP4, MOV, MKV, WebM, AVI, M4V oder GIF — und Qualität wählen, dann **Umwandeln**. *Datenströme beibehalten* verpackt MP4 / MOV / MKV / M4V neu, ohne neu zu kodieren (schnell, verlustfrei). Vorhandene Dateien werden nie überschrieben; Doppelklick auf eine fertige zeigt sie. Mit installiertem ffmpeg gehen alle Formate, mit den Encodern, die dieses ffmpeg hat; ohne ffmpeg wird Ton mit RYTEs eigenem Codec umgewandelt.
- **Archive** (.zip, .7z, .rar, .tar, .tar.gz, .tar.xz, .tar.bz2, .tar.zst, .iso, .cab, .xar, .cpio, .lzh, .deb, .rpm) öffnen sich als Liste ihrer Dateien: **Alles entpacken…**, **Auswahl entpacken…**, und Doppelklick öffnet eine Datei in RYTE. Im Explorer per Rechtsklick auf ein Archiv *Hier entpacken* oder *Entpacken nach…*, und auf Dateien oder Ordner *Komprimieren…* (ZIP, 7z, tar.gz, tar.xz, tar.bz2, tar oder ISO). ZIP-Dateien können ein Passwort haben: **AES-256** (öffnen 7-Zip, WinZip, Keka und RYTE) oder **ZipCrypto** (schwach, aber jeder Entpacker öffnet es). RYTE fragt nach dem Passwort, wenn ein ZIP eines braucht. Beim Entpacken wird nie außerhalb des gewählten Ordners geschrieben. Andere Formate als ZIP nutzen bsdtar, das macOS und Windows 10 und neuer mitbringen; unter Linux libarchive-tools installieren.
- **Ausführen und Öffnen mit**: Rechtsklick auf ein Programm oder einen Installer im Explorer für **Ausführen** (.app, .pkg, .dmg unter macOS; .exe, .msi, .bat unter Windows; .AppImage, .deb, .run und ausführbare Dateien unter Linux; Skripte; ein Windows-Programm über Wine, wenn es installiert ist). RYTE fragt, bevor es etwas startet. **Öffnen mit…** (Explorer, oder die Palette für die offene Datei) öffnet die Datei in einem anderen Programm; *Programm ausführen…* wählt eines zum Starten.
- **Programm verpacken**: *Programm als App oder Installer verpacken…* (oder Rechtsklick auf ein Programm oder seinen Ordner › **Als App oder Installer verpacken…**) erstellt aus einem gebauten Programm eine macOS-**.app** und **.dmg**, ein Debian/Ubuntu-**.deb**, ein Arch-**.pkg.tar.zst** oder einen Windows-Installer **.exe**. Wählen Sie die Datei oder den Ordner und das darin zu startende Programm, dann Name, Version, Kennung, Beschreibung, Betreuer und optional ein PNG-Symbol. Linux-Pakete installieren nach `/opt/<Name>` mit einem Befehl in `/usr/bin` und einem Menüeintrag. Das .dmg braucht macOS (hdiutil), das .pkg.tar.zst braucht zstd und die .exe braucht NSIS (`makensis`). Ein Programm läuft nur auf dem System, für das es gebaut wurde.

## Mehr zu Dateien, Terminal und Git

- Menü Datei: *Neue Datei aus der Zwischenablage* (die Sprache wird erraten), *Neue Datei neben der aktiven Datei…*, *Geschlossenen Editor erneut öffnen…* (eine Liste), *Mit Standardanwendung öffnen*, *Dateiinhalt kopieren* (auch auf Tabs und im Explorer), *Auswahl mit Zwischenablage vergleichen*, *Drucken…* und *Als HTML exportieren…*. Beim Speichern einer unbenannten Datei wird ein Name aus der ersten Überschrift, Klasse oder Zeile vorgeschlagen.
- Bearbeiten › *Code als Bild kopieren* / *Code als Bild speichern…* zeichnen die Auswahl (oder eine kurze Datei) mit ihren Farben. Ansicht › *Immer im Vordergrund umschalten*, *Maximierten Bereich umschalten* (oder Doppelklick auf einen Bereichs-Tab).
- Im Terminal sucht **Strg+F** in der Ausgabe, samt Verlauf. *Terminal: Ausgabe im Editor öffnen*, *Ausgabe speichern unter…* und *Pfad der aktiven Datei einfügen* stehen im Menü Terminal.
- Die Statusleiste zeigt, wer die Cursorzeile zuletzt geändert hat und wann (Klick zeigt den Commit). Menü Git: *Commit der aktuellen Zeile anzeigen*, *Commit-Hash kopieren*, *Aktuelle Datei stagen / unstagen*, *Änderungen der aktuellen Datei verwerfen*, *Ausgewählte Zeilen stagen* (nur Änderungen, die die Auswahl berühren), *Datei mit Branch vergleichen…*. Bearbeiten › *Alles beheben* fragt den Sprachserver nach automatischen Korrekturen.

## Statusleiste, Palette und Bereiche

- Ist ein Wort ausgewählt, zeigt die Statusleiste, wie oft es in der Datei vorkommt. *Fokus-Timer: Start / Stopp* zählt 25 Minuten Fokus herunter, dann eine Pause (Dauer unter *Workbench*); Klick auf die Zeit zeigt Optionen.
- In der Befehlspalette zeigt `=` mit einer Rechnung (`=1920/3`) das Ergebnis; Eingabe kopiert es.
- Suchen (Strg+F): **Alt+Eingabe** setzt einen Cursor auf jeden Treffer; ⋯ kopiert die Treffer oder die passenden Zeilen. Der Bereich Probleme hat einen Filter, eine Nur-Fehler-Taste und *Alle Probleme kopieren*; das Kontextmenü der Ausgabe öffnet sie im Editor, kopiert alles, bricht Zeilen um oder leert sie.
- *Gehe zu › Lesezeichen benennen…* gibt einem Lesezeichen einen Namen, den die Lesezeichenliste zeigt.

# Daten, HTTP, Tests und Sitzungen

## Tabellen, JSON-Bäume, Bytes und Datenbanken

- *Ansicht › Als Tabelle öffnen (CSV / TSV)* zeigt die aktive Datei als Tabelle daneben. Sortieren per Klick auf eine Spaltenüberschrift (Zahlen numerisch), alle oder eine Spalte filtern, Trennzeichen und Kopfzeile umstellen. Das Bearbeiten einer Zelle ändert nur dieses Feld in der Datei; der Status zeigt Summe und Durchschnitt markierter Zahlen. *Als TSV kopieren* und *Zeile in der Quelle anzeigen* stehen im Kontextmenü.
- *Ansicht › Als Baum öffnen (JSON)* zeigt JSON (Kommentare und abschließende Kommas erlaubt) als Baum. Suchen mit Weiter / Zurück, Pfad (`$.items[0].name`), Wert oder Schlüssel kopieren, Werte bearbeiten oder zur Quelle springen. Solange der Text ungültig ist, bleibt der letzte gültige Baum stehen und der Fehler wird angezeigt.
- Binärdateien öffnen sich im **Hex-Editor** (auch *Im Hex-Editor öffnen* für jede Datei). Hex-Ziffern tippen oder nach **Tab** Text; geänderte Bytes bleiben bis zum Speichern farbig. Strg+F sucht Hex oder Text, Strg+G springt zu einem Offset; der Inspektor liest die Bytes am Cursor als Ganzzahlen, Gleitkommazahlen und UTF-8 in Little oder Big Endian. Dateien über 512 MB öffnen schreibgeschützt.
- Programme und Bibliotheken (**ELF**, **PE** .exe / .dll, **Mach-O** einschließlich Universal-Dateien) öffnen sich im **Binär-Inspektor**: oben Format, Architektur, Einstiegspunkt und SHA-256, darunter Tabs für Abschnitte (mit Entropie; rot über 7,2 heißt gepackt, komprimiert oder verschlüsselt), Symbole, Importe, Exporte, verknüpfte Bibliotheken und Zeichenketten (ASCII und UTF-16). Jeder Tab hat einen Filter, sortiert nach jeder Spalte und kopiert ausgewählte Zeilen; Doppelklick auf eine Zeile zeigt ihre Bytes im Hex-Editor. *Für Reverse Engineering öffnen…* oben öffnet sie im Reverse-Engineering-Arbeitsbereich (unten).
- `.db`-, `.sqlite`- und `.sqlite3`-Dateien öffnen als **Datenbank**: Tabellen, Views und Indizes mit Zeilenzahl; der Tab Daten filtert per WHERE-Klausel und bearbeitet Zeilen (*Änderungen speichern* / *Verwerfen*), Struktur zeigt Spalten und SQL, und der SQL-Tab führt die Anweisung am Cursor mit **Strg+Eingabe** aus.

## Jupyter-Notebooks

- `.ipynb`-Dateien öffnen sich als **Notebook**: Code-, Markdown- und Rohzellen, jede mit eigenem Editor. Eine leere `.ipynb`-Datei wird zu einem neuen Notebook mit einer Code-Zelle.
- **Umschalt+Eingabe** führt die Zelle aus und springt zur nächsten (am Ende wird eine angefügt), **Strg+Eingabe** führt sie aus und bleibt, **Alt+Eingabe** führt sie aus und fügt darunter eine Zelle ein. *Alle ausführen*, *Unterbrechen*, *Neu starten* und *Ausgaben löschen* stehen oben; ▶ ↑ ↓ und der Papierkorb jeder Zelle führen sie aus, verschieben und löschen sie, das Menü ändert ihren Typ.
- Die Zellen laufen in einem Python-Prozess, der seine Variablen behält, mit dem Interpreter aus *Python: Select Interpreter*. RYTE bringt einen eigenen kleinen Kernel mit, Jupyter muss also nicht installiert sein; nur Python-Notebooks laufen.
- Unter jeder Zelle: ausgegebener Text, Fehler mit der Zeile der Zelle, Ergebnisse (HTML-Tabellen wie von pandas, Markdown, PNG- / JPEG- / SVG-Bilder) und matplotlib-Grafiken. `input()` fragt in einem Dialog, `display()` zeigt mehrere Ergebnisse. Die Ausgaben werden im Jupyter-Format in der Datei gespeichert.
- Markdown-Zellen erscheinen nach Umschalt+Eingabe oder Escape gerendert; Doppelklick bearbeitet sie wieder.

## Datenbank-Client

- *Werkzeuge › Datenbank: Datenbank-Client öffnen* öffnet einen Tab **Datenbank** für **PostgreSQL**- und **MySQL- / MariaDB**-Server. *Neue Verbindung…* fragt Host, Port, Benutzer, Passwort und Datenbank ab; das Passwort kommt in den Schlüsselbund des Systems (macOS-Schlüsselbund, Windows-Anmeldeinformationsverwaltung, Secret Service), der Rest in `databases.json` im Datenordner von RYTE.
- RYTE spricht über den Kommandozeilen-Client des Servers mit ihm, `psql` oder `mysql` / `mariadb`, daher funktionieren deren Anmeldeverfahren (SCRAM, TLS, `~/.pgpass`, Optionsdateien). Installieren Sie die Client-Tools, falls sie fehlen (unter macOS: `brew install libpq` oder `brew install mysql-client`).
- Links stehen Schemas, Tabellen (Sichten mit Auge) und Spalten mit ihren Typen; Doppelklick auf eine Tabelle zeigt ihre ersten 1000 Zeilen.
- Der SQL-Editor hat Syntaxhervorhebung; **Strg+Eingabe** führt die Anweisung am Cursor oder die Auswahl aus (`;` in Zeichenketten, Kommentaren und `$$`-Rümpfen wird erkannt). Ergebnisse zeigen bis zu 10.000 Zeilen; NULL erscheint kursiv. *CSV exportieren…* speichert das Raster.
- Zeilen einer Tabelle mit Primärschlüssel lassen sich bearbeiten: Doppelklick auf eine Zelle oder Rechtsklick › *Auf NULL setzen*; geänderte Zellen werden hervorgehoben, und *Änderungen speichern* (Strg+S) schreibt sie in einer Transaktion (*Zurücksetzen* verwirft sie).

## Docker

- *Werkzeuge › Docker: Container und Images öffnen* öffnet einen Tab **Docker**. Er nutzt den Befehl `docker`, daher funktioniert alles, wofür dieser eingerichtet ist: Docker Desktop, OrbStack, Colima, ein entfernter `DOCKER_HOST` oder ein Kontext.
- **Container** listet jeden Container mit Image, Status und Ports, gruppiert nach Compose-Projekt; laufende tragen ein grünes Abspielzeichen. Wählen Sie einen oder mehrere zum *Starten*, *Stoppen*, *Neustarten* oder *Entfernen* (Entfernen fragt nach). *Protokolle* verfolgt das Protokoll in einem Terminal, *Shell* (oder Doppelklick) öffnet bash oder sh in einem laufenden Container.
- **Images** listet Images mit ihrer Größe; *Entfernen* löscht die ausgewählten.
- *Compose up* (`up -d --build`) und *Compose down* laufen in einem Terminal mit der `compose.yaml` / `docker-compose.yml` des Arbeitsbereichs.
- Die Listen werden alle 3 Sekunden aktualisiert, solange der Tab sichtbar ist.

## Paketmitschnitte

- Eine `.pcap`- oder `.pcapng`-Datei (von tcpdump oder Wireshark) zeigt ihre Pakete: Zeit, Quelle, Ziel, Protokoll, Länge und eine Zusammenfassung. RYTE dekodiert Ethernet-, VLAN-, Loopback- und Linux-cooked-Frames, IPv4, IPv6, ARP, TCP, UDP, ICMP, DNS-Anfragen und -Antworten, HTTP-Anfrage- und Statuszeilen sowie den Servernamen im TLS Client Hello.
- Der Filter nimmt Wörter, die alle passen müssen: ein Protokoll (`tcp`, `dns`, `tls` …), `ip.addr==`, `ip.src==`, `ip.dst==`, `tcp.port==`, `udp.port==`, `port==` oder beliebigen Text; `!` davor verneint ein Wort (`tcp !http`).
- Ein ausgewähltes Paket zeigt seine Schichten und Felder; ein ausgewähltes Feld hebt seine Bytes im Hexdump hervor.
- **TCP-Stream folgen** zeigt die TCP-Unterhaltung des ausgewählten Pakets als Text, beide Richtungen in Reihenfolge, ohne Wiederholungen. RYTE liest Mitschnitte; es zeichnet nicht selbst auf.

## Ports, Umgebungsprofile, Logs und mehr

- **Ports**: *Ports: Lauschende Ports und Prozesse anzeigen* listet die TCP-Ports, auf denen Programme dieses Computers lauschen (3000, 8080 …), mit Prozess, PID und Benutzer, alle 3 Sekunden aktualisiert. Nach Port, Prozess oder PID filtern; **Prozess beenden** bittet das Programm zu beenden, **Sofort beenden** stoppt es sofort (beide fragen vorher). Hilfreich, wenn ein Port „bereits belegt“ ist.
- **Umgebungsprofile**: Legen Sie `.env.dev`, `.env.staging`, `.env.prod` … in den Projektordner und wählen Sie eines mit *Umgebung: Profil wechseln…* oder dem Eintrag `env:` in der Statusleiste. Danach gestartete Terminals, Builds, Tests und Debug-Sitzungen erhalten `.env` plus die gewählte Datei; KI-Werkzeuge und Git nicht. Ein Profil namens prod, production oder live wird rot angezeigt und fragt vor dem Wechsel. `{{$dotenv NAME}}` in .http-Anfragen verwendet ebenfalls das gewählte Profil.
- **Gefilterte Logs**: *Ansicht › Als gefiltertes Log öffnen* zeigt ein Log oder jede große Textdatei schreibgeschützt mit nur den gewünschten Zeilen: Wörter zum Zeigen und Ausblenden (durch Komma getrennt) oder nur Fehler und Warnungen, die farbig sind. Doppelklicken Sie auf eine Zeile, um sie im Editor zu öffnen. Die Datei wird nicht verändert.
- **Angeheftete Zwischenablage-Einträge**: *Zwischenablage-Eintrag anheften…* hält einen kopierten Ausschnitt oben in *Aus Zwischenablage-Verlauf einfügen* (Strg+Alt+V), auch nach einem Neustart; *Zwischenablage-Eintrag lösen…* entfernt ihn.
- **Überbleibsel vor einem Commit**: Wenn die bereitgestellten Zeilen TODO-/FIXME-Notizen oder Debug-Ausgaben (console.log, debugger, print(, dbg!, var_dump, breakpoint()) hinzufügen, listet RYTE sie auf und fragt vor dem Commit. Abschalten mit `git.checkLeftovers`.
- **WebSocket**: Wählen Sie in der API-Werkbank *WebSocket* (oder geben Sie eine `ws://`- / `wss://`-Adresse ein und drücken Sie Laden), verbinden Sie, schreiben Sie eine Nachricht in Body und drücken Sie Senden; gesendete und empfangene Nachrichten werden mit Uhrzeit aufgelistet.
- **Die Box-Schaltfläche** ganz rechts in der oberen Leiste öffnet all das in einem Menü, mit *Commits auf Überbleibsel prüfen* zum Ein- und Ausschalten der Prüfung.

## Labor: Plot-Sandbox, Zeitreise und Aufrufe in 3D

Die Blitz-Schaltfläche ganz rechts in der oberen Leiste bündelt diese Werkzeuge und *Zusammenarbeiten* für Pair-Programming.

- **Plot-Sandbox** (*Plot: Plot-Sandbox öffnen*): pro Zeile eine Formel in x (`y = a*sin(k*x - w*t)`). Alle anderen Namen werden zu Schiebereglern von -10 bis 10, und ▶ lässt `t` Sekunden zählen, sodass sich die Kurve bewegt. Ziehen zum Verschieben, Mausrad zoomt um den Mauszeiger, Doppelklick setzt zurück. Winkel im Bogenmaß.
- **Zeitreise für Python** (*Zeitreise: Diese Python-Datei aufzeichnen*): führt die geöffnete `.py`-Datei aus und zeichnet jede ausgeführte Zeile mit ihren lokalen Variablen auf. Der Tab öffnet sich unter dem Code; mit dem Schieberegler oder den Pfeilen geht es vor und zurück, und der Editor folgt der Zeile. Geänderte Werte sind farbig; Doppelklick auf eine Variable springt zur Zeile, die sie zuletzt geändert hat; ↑ geht zurück zur aufrufenden Stelle. Ist das Programm abgestürzt, beginnt es bei der Zeile mit der Ausnahme. *Trace speichern…* sichert den Lauf als `.trace`-Datei, *Zeitreise: Trace öffnen…* öffnet ihn wieder. Nur eigene Dateien werden aufgezeichnet (keine Bibliotheken), Werte erscheinen als Text (`repr`), und nach 100.000 Zeilen stoppt die Aufzeichnung.
- **Aufrufe in 3D** (ein Tab der **Code-Karte**): die 300 am stärksten verbundenen Funktionen als Punktwolke; Funktionen, die sich gegenseitig aufrufen, liegen nah beieinander, die Farbe ist die Datei. Ziehen zum Drehen, Mausrad zum Zoomen, Klick auf eine Funktion zeigt, was sie aufruft (orange) und wer sie aufruft (blau), Doppelklick öffnet sie.

## HTTP-Anfragen

- In einer `.http`- oder `.rest`-Datei `METHODE URL`, Header, eine Leerzeile und den Body schreiben; Anfragen mit `###` trennen. `@name = wert` definiert eine Variable, genutzt als `{{name}}`; `{{$uuid}}`, `{{$timestamp}}`, `{{$randomInt}}`, `{{$processEnv NAME}}` und `{{$dotenv NAME}}` sind eingebaut, und `< datei.json` sendet eine Datei als Body.
- ▶ oben rechts im Editor oder **Strg+Alt+Eingabe** sendet die Anfrage am Cursor. Die Antwort öffnet sich daneben mit Status, Dauer und Größe; JSON wird formatiert, Bilder werden angezeigt. *Anfrage als curl kopieren* und *curl als Anfrage einfügen* wandeln in beide Richtungen um.

## Git-Graph und interaktiver Rebase

- *Git › Graph anzeigen* zeichnet Branches als Bahnen mit Branch- und Tag-Labels. Suchen, alle Branches oder nur den aktuellen zeigen und einen Commit wählen, um Nachricht und geänderte Dateien zu sehen (Doppelklick auf eine Datei zeigt den Diff). Rechtsklick auf einen Commit: Checkout, Branch oder Tag anlegen, Cherry-Pick, Revert, Reset (soft / mixed / hard) oder Rebase ab hier.
- *Git › Interaktiver Rebase…* listet die Commits nach der gewählten Basis. Jede Aktion (pick, reword, squash, fixup, drop) per Auswahlliste oder Tasten p r s f d ändern, Commits mit **Alt+↑ / ↓** verschieben. Nicht committete Änderungen werden beiseitegelegt und zurückgeholt. Stoppt ein Konflikt den Rebase, lösen und dann *Rebase fortsetzen*, *Commit im Rebase überspringen* oder *Rebase abbrechen*.

## Skripte und Tests

- Der Bereich **SKRIPTE** im Explorer listet die Skripte aus package.json (ausgeführt mit npm, pnpm, yarn oder bun passend zur Lock-Datei), Makefile, justfile, Taskfile, composer.json und deno.json sowie cargo- und go-Befehle. Doppelklick startet im Terminal; *Skript ausführen…* wählt eins in der Palette.
- Das Panel **Tests** findet pytest-, Go-, Rust-, Jest- / Vitest- und CTest-Tests. Alle, eine Datei oder einen Test ausführen, mit *Fehlgeschlagene Tests ausführen* wiederholen und einen Test wählen, um seine Ausgabe zu sehen. Nach dem Lauf zeigt eine Benachrichtigung die Zahlen.
- **Java und Kotlin:** Das Panel Tests findet auch JUnit-Tests (`@Test`, `@ParameterizedTest`) und führt sie pro Modul mit dem Gradle-Wrapper oder Maven des Projekts aus; die Ergebnisse stammen aus den JUnit-XML-Berichten. Fehler von Maven und dem Kotlin-Compiler erscheinen im Panel Probleme. *Java: Gradle- oder Maven-Aufgaben…* listet Aufgaben oder Ziele zum Ausführen, *Java: Abhängigkeitsbaum anzeigen* zeigt die Abhängigkeiten in einem Terminal.

## Sitzungen

- *Datei › Sitzungen › Tabs speichern unter…* speichert offene Tabs und Layout unter einem Namen; *Wechseln…* schließt die Tabs und öffnet die der Sitzung, *Löschen…* entfernt eine.
- Mit *Tabs folgen dem Git-Branch* (standardmäßig an) merkt sich ein Branch-Wechsel die Tabs des alten Branches und öffnet die des anderen wieder.

# Debuggen, Sicherheit und GitHub

## Haltepunkte, Logpunkte und Inline-Werte

- Rechtsklick in den Haltepunktrand (links der Zeilennummern) bietet *Bedingten Haltepunkt hinzufügen…*, *Logpunkt hinzufügen…*, *Bearbeiten*, *Deaktivieren* und *Entfernen*. Eine Bedingung hält nur an, wenn der Ausdruck wahr ist, eine Trefferanzahl nur bei bestimmten Treffern (`5`, `>= 10`, `% 3`), und ein Logpunkt schreibt seine Nachricht in die Debugkonsole statt anzuhalten, mit eingesetzten `{Ausdrücken}`. Logpunkte sind Rauten, bedingte Haltepunkte haben einen Balken, deaktivierte sind hohl.
- Im angehaltenen Zustand stehen die Werte lokaler Variablen am Ende der Zeilen der aktuellen Funktion, die sie verwenden (Einstellung *Inline-Werte*).

## Codeabdeckung

- *Ausführen › Abdeckung: Bericht laden…* liest den Abdeckungsbericht Ihrer Tests: **LCOV** (`lcov.info`: lcov, `llvm-cov export -format=lcov`, gcovr, Jest, c8, nyc, cargo llvm-cov), **Cobertura-XML** (`coverage.xml`: pytest-cov, coverage.py, gcovr, .NET coverlet) oder ein **Go**-Profil (`go test -coverprofile=coverage.out`). Im Arbeitsbereich gefundene Berichte werden, neueste zuerst, angeboten.
- *Abdeckung: Aktuelle Python-Datei ausführen* und *Abdeckung: Python-Tests ausführen (pytest)* starten Python mit RYTEs eigenem Zeilen-Tracer; installiert werden muss nichts. Gezählt werden nur Dateien im Arbeitsbereich, keine virtuellen Umgebungen oder site-packages.
- Der Tab **Abdeckung** listet jede Datei mit Prozentsatz, abgedeckten Zeilen und Codezeilen (sortierbar, mit Filter); Doppelklick öffnet die Datei an ihrer ersten nie ausgeführten Zeile. In den Editoren werden ausgeführte Zeilen grün und nie ausgeführte rot hinterlegt; *In Editoren anzeigen* schaltet das ab, Schließen des Tabs entfernt es.
- Die Berichtsdatei wird überwacht: Führen Sie die Tests im Terminal erneut aus, und Tab und Editoren aktualisieren sich.

## Profiling

- *Ausführen › Aktuelle Python-Datei profilieren* startet die geöffnete `.py`-Datei mit RYTEs Sampler, der etwa jede Millisekunde den Stack aufzeichnet (wegen Pythons Thread-Sperre in der Praxis seltener); installiert werden muss nichts. *Ausführen › Programm profilieren…* fragt nach Programm und Argumenten und tastet es unter macOS mit `/usr/bin/sample`, unter Linux mit `perf` ab; mit Debug-Informationen (`-g`) gebaut erscheinen Dateien und Zeilen.
- Das Ergebnis öffnet sich in einem Tab. **Flame Graph**: Jedes Feld ist eine Funktion, so breit wie ihr Anteil an den Samples, darunter das, was sie aufgerufen hat. Klick auf ein Feld vergrößert, erneuter Klick oder Escape (oder *Zoom zurücksetzen*) verkleinert, Doppelklick öffnet die Quelle; der Tooltip zeigt Gesamt- und eigene Samples. **Funktionen** listet jede Funktion nach eigener Zeit (*Selbst*) und inklusive Aufgerufenem (*Gesamt*); Doppelklick auf eine Zeile öffnet sie. **Ausgabe** zeigt, was das Programm ausgegeben hat.
- *Funktion suchen* hebt passende Felder hervor und filtert die Liste. *Stopp* beendet das Programm und zeigt das bis dahin Abgetastete. Unter Windows lassen sich native Programme nicht profilieren.

## launch.json

- *Ausführen › Debuggen: Auswählen und Debuggen starten…* listet die Konfigurationen aus `.vscode/launch.json`: `debugpy` / `python`, `lldb-dap` / `cppdbg` / `gdb` und `coreclr`, mit `launch` oder `attach`, Überschreibungen je Betriebssystem und Variablen wie `${workspaceFolder}` und `${file}`. Ein `preLaunchTask` aus tasks.json läuft zuerst; das Debuggen startet, wenn er erfolgreich war. F5 startet die im Ordner zuletzt gewählte Konfiguration; *Aktuelle Datei* stellt das alte Verhalten wieder her.
- *Debuggen: launch.json öffnen* legt eine für die Sprache der aktiven Datei an.

## GitHub

- *Git › GitHub › Pull Requests…* und *Issues…* listen die offenen des `origin`-Repositorys. Ein Tab zeigt Beschreibung, Kommentare, Branches und Labels mit *Im Browser öffnen*, *Auschecken* (in einen lokalen Branch `pr-N`) und *Link kopieren*. *Pull Request erstellen…* pusht den Branch bei Bedarf und öffnet GitHubs Vergleichsseite.
- Öffentliche Repositorys brauchen nichts. Für private `GH_TOKEN` (oder `GITHUB_TOKEN`) setzen oder mit der GitHub-CLI anmelden (`gh auth login`); RYTE speichert das Token nie.

## Sicherheit

- **Secrets**: API-Schlüssel, Tokens, private Schlüssel und Passwörter im Code werden als Warnungen markiert und als Punkte gezeigt, bis Cursor oder Maus auf ihrer Zeile sind. Vor einem Commit werden die gestagten Zeilen geprüft, und RYTE fragt, bevor ein Secret in den Verlauf gelangt. *Werkzeuge › Sicherheit › Secret nach .env verschieben* schreibt die Zeile auf das Lesen einer Umgebungsvariable um und trägt `.env` in `.gitignore` ein; *Arbeitsbereich nach Secrets durchsuchen* und *Git-Verlauf nach Secrets durchsuchen* gehen weiter. Fehlalarme mit `ryte:ignore-secret` markieren oder Pfade in `.ryte/secrets-ignore` eintragen.
- **Riskanter Code**: Eingebaute Regeln markieren SQL aus Strings, `eval`, `pickle`, `yaml.load`, `shell=True`, `innerHTML`, `strcpy`, schnelle Passwort-Hashes und ausgeschaltete Zertifikatsprüfungen, jeweils mit dem Risiko und einem sicheren Beispiel. Ist Semgrep installiert, prüft *Semgrep ausführen* mehr (Einstellung *Semgrep-Regeln*). `ryte:ignore-security` in einer Zeile überspringt sie.
- **Abhängigkeiten**: *Abhängigkeiten auf Schwachstellen prüfen* liest die Lock-Dateien (npm, pnpm, yarn, pip, Poetry, Pipenv, Cargo, Go, Composer) und sucht die genauen Versionen auf OSV.dev. Der Bericht gruppiert die Hinweise nach Schweregrad mit den behobenen Versionen; das Menü führt das Upgrade im Terminal aus. Nur Paketnamen und Versionen werden gesendet.

## Terminal-Ausgabe (ryte)

`ryte` ist RYTE im Terminal – für SSH, Server und alle, die nie zur Maus greifen wollen. `ryte` oder `ryte datei:zeile` öffnet eine IDE nur für die Tastatur: Explorer, Suche in Dateien, Git, Gliederung, Tabs, geteilte Editoren, Suchen und Ersetzen, integriertes Terminal, Syntaxfarben und dieselbe settings.json wie diese App. Bilder werden mit farbigen Zeichenzellen gezeichnet oder in Worten beschrieben.

**F1** zeigt alle Befehle, **F10** öffnet die Menüs, **Strg+P** geht zu einer Datei, **F6** wechselt zwischen Seitenleiste, Editor und Panel, **Strg+J** zeigt das Terminal. Größen ändern sich auch per Tastatur: Alt+Umschalt+←/→ für die Seitenleiste, Strg+Alt+↑/↓ für das Panel.

Mit einem Unterbefehl ist es ein Werkzeugkasten für Skripte: `ryte settings get/set`, `hex`, `inspect` (ELF / PE / Mach-O), `strings`, `hash`, `json`, `csv`, `search --replace`, `diff`, `git`, `image`, `run`, `tasks` und mehr. `ryte --help` listet sie; `ryte --list-args` zeigt alle 298 Argumente.

So bekommt man es: Der Windows-Installer kann es zum PATH hinzufügen; das Debian-Paket installiert `ryte` und `ryte-gui`; unter macOS *Hilfe › Shell-Befehl: Befehl 'ryte' im PATH installieren* ausführen. `ryte --gui` öffnet diese App.

## KI-Chat

Die Schaltfläche ✦ in der Aktivitätsleiste (**Strg+Alt+A**, Menü **KI**) öffnet einen Chat mit dem KI-Dienst deiner Wahl: Anthropic (Claude), OpenAI, Google AI Studio (Gemini), OpenRouter, NVIDIA NIM, xAI (Grok), Ollama auf diesem Computer oder jeder OpenAI-kompatible Server aus *Einstellungen › KI › KI-Anbieter*. Den Modellnamen gibst du selbst ein oder fragst über die Listen-Schaltfläche den Dienst nach seinen Modellen. *KI: API-Schlüssel festlegen…* legt Schlüssel im System-Schlüsselbund ab (macOS-Schlüsselbund, Windows-Anmeldeinformationsverwaltung, Secret Service unter Linux), nie in settings.json; die Umgebungsvariable des Anbieters funktioniert ebenfalls.

Antworten erscheinen fortlaufend. Die KI darf Dateien im offenen Ordner lesen, auflisten und durchsuchen, Skills laden und MCP-Werkzeuge aufrufen; vor dem Schreiben einer Datei, dem Ausführen eines Befehls oder dem Lesen außerhalb des Ordners fragt sie. Chats werden gespeichert und kommen über den Verlauf (Uhr-Schaltfläche) zurück. *KI: Auswahl erklären* und *KI: Auswahl korrigieren* schicken den ausgewählten Code.

**/** listet Befehle: /new, /history, /model, /provider, /system (der System-Prompt unter Einstellungen › KI), /skills, /mcp, /key, /export und /help. Eigene Befehle und Skills nutzen die Struktur von Claude Code, vorhandene funktionieren also unverändert: Befehle sind Markdown-Dateien in `.claude/commands` (oder *KI: Befehlsordner öffnen*), in denen `$ARGUMENTS` ersetzt wird; Skills sind Ordner mit einer `SKILL.md` in `.claude/skills`, `~/.claude/skills` oder *KI: Skill-Ordner öffnen*. MCP-Server stehen in *Einstellungen › KI › MCP-Server* im selben Format wie in Claude Desktop.

*KI: Claude Code / Gemini CLI / Codex CLI im Terminal öffnen* startet diese Werkzeuge im offenen Ordner und bietet an, sie (mit npm) zu installieren, wenn sie fehlen. *Einstellungen › KI › KI-Funktionen* schaltet alle KI-Funktionen aus.

**Was die KI darf.** Der Schild-Knopf legt getrennt für Dateien schreiben, Dateien bearbeiten, Dateien löschen und Befehle ausführen fest: **Jedes Mal fragen** (Standard), **RYTE schätzt das Risiko ein** (Dateien im geöffneten Ordner sowie lesende, Build- und Test-Befehle laufen; Dateien außerhalb des Ordners, Schlüssel, Einstellungen, Git-Daten, das Löschen nicht von der KI erstellter Dateien und riskante Befehle fragen weiterhin) oder **Alles erlauben** (eine Warnung fragt nach). Dieselben Einstellungen stehen unter *Einstellungen › KI › Berechtigungen*.

**RYTEs Werkzeuge für die KI.** Neben Dateien und Befehlen kann die KI RYTEs Textwerkzeuge nutzen (Base64-, Hex-, URL- und JWT-Dekodierung, Hashes, JSON-/CSV-/YAML-Umwandlungen …), ausführbare Dateien lesen (Format, Sektionen, Importe, Strings, Disassemblierung), Audio und Video mit ffmpeg in eine neue Datei neben dem Original umwandeln und RYTEs eigenes Fenster (nie andere Apps) bis zu zwei Minuten als GIF oder MP4 aufnehmen. Umwandeln folgt der Berechtigung für Dateien schreiben; Aufnehmen hat eine eigene, *RYTE-Fenster aufnehmen*, die fragt, sofern Sie es nicht erlauben. **⋯ › Berechtigungen › Der KI vollen Zugriff geben…** erlaubt nach einer Warnung alles auf einmal, **Vor allem fragen** nimmt es zurück; jede Umwandlung und Aufnahme landet auch im Log Center.

**Was die KI geändert hat.** Der Teilen-Knopf listet jede Datei, die die KI geschrieben, bearbeitet oder gelöscht hat, und jeden Befehl, den sie ausgeführt hat – für diesen oder alle Chats. Doppelklick auf eine Änderung zeigt einen Vergleich nebeneinander; per Rechtsklick lässt sich eine Änderung, alles ab dieser Nachricht oder der ganze Chat rückgängig machen (eine seitdem von dir geänderte Datei fragt vor dem Überschreiben) oder zum Chat springen. Der Terminal-Knopf zeigt die Befehle des Chats, laufende und beendete, mit Live-Ausgabe und Stopp-Knopf. Der Speichern-Knopf exportiert den Chat samt Änderungen und Befehlen als Markdown oder JSON.

- **Die KI arbeitet in jedem Studio**: Ist ein Dokument, eine Tabelle, Folien, eine 3D-Szene, eine Zeichnung, ein Ton, ein Video oder ein Bild offen, liest die KI es (`studio_state`) und ändert es (`studio_apply`) — sie kann Pixel-Art Pixel für Pixel zeichnen, eine Tabelle füllen, Folien schreiben oder einen Ton bearbeiten und Neues anlegen (`studio_create`). Der Chat zeigt, mit welchem Editor sie sich verbindet und was sie angewendet hat; Sie sehen die Operationen vorher (Einstellungen › KI › Berechtigung: Dateien bearbeiten), und eine Änderung ist ein Rückgängig-Schritt.
- **SSH aus dem KI-Chat**: Mit gespeicherten SSH-Hosts (Werkzeuge › Entfernte Rechner) kann die KI dort Befehle ausführen (`ssh_run`), mit Ihrer SSH-Anmeldung. Jede Verbindung erscheint im Chat, und *Berechtigung: Befehle auf SSH-Hosts ausführen* legt fest, ob sie immer fragt, RYTE entscheiden lässt (lesende Befehle wie `uptime`, `df` oder `systemctl status` laufen, andere fragen) oder alles erlaubt.
- **Fragen mit Antworten zur Auswahl**: Wenn Sie etwas entscheiden müssen, fragt die KI mit Schaltflächen über dem Eingabefeld. Klicken Sie eine an oder tippen Sie eine eigene Antwort und drücken Sie Enter; *Stopp* teilt der KI mit, dass keine Antwort kam. Antworten erscheinen als formatiertes Markdown.

## KI-Coding-CLIs

*AI CLI: Agent starten…* startet Claude Code, Codex CLI, Gemini CLI, OpenCode, Aider, Cursor CLI, GitHub Copilot CLI, Goose, Kimi Code CLI, Kiro CLI, Cline CLI oder Continue CLI in einem eigenen, nach ihm benannten Terminal. Da es die CLI selbst ist, funktioniert alles wie gewohnt — Skills, MCP-Server, Slash-Befehle, Einstellungen und Anmeldung. Nicht installierte CLIs zeigen ihren Installationsbefehl (**Im Terminal installieren** führt ihn nach Rückfrage aus).

- **Mehrere Agenten gleichzeitig**: *In einem eigenen Git-Worktree arbeiten* gibt dem Agenten einen eigenen Ordner (neben dem Projekt, in `<Projekt>-agents/`) und Branch (`ryte/<cli>-<Zeit>`), sodass zwei Agenten nie dieselben Dateien bearbeiten. RYTE schlägt es vor, wenn schon ein Agent im Ordner arbeitet, und fragt, bevor dort ohne Worktree ein zweiter startet.
- **Prüfen und zusammenführen**: *AI CLI: Agenten und Worktrees…* listet jeden Agenten-Branch mit den geänderten Dateien (Doppelklick öffnet die Version des Agenten). **In aktuellen Branch zusammenführen…** committet, was der Agent nicht committet hat, und führt zusammen; Konflikte bleiben für den Merge-Editor. **Entfernen…** löscht Ordner und Branch und fragt vorher, wenn Arbeit verloren ginge.
- **Änderungen im KI-Arbeitsbereich**: Bevor Agenten starten, die Dateien bearbeiten dürfen (*AI: Open Agent Workspace*), speichert RYTE einen Snapshot des Projekts. Danach listet der Tab **Änderungen** jede Datei, die davon abweicht (auch Ihre eigenen Änderungen im Ordner). **Prüfen** öffnet eine Datei im Diff-Editor, wo **Diese Änderung zurücksetzen** einzelne Änderungen rückgängig macht; **Datei zurücksetzen** und **Alle zurücksetzen** stellen Dateien wieder her (von den Agenten erstellte Dateien kommen in den Papierkorb); **Alle behalten** übernimmt die Änderungen. Vor dem Zurücksetzen wird der aktuelle Stand im Wiederherstellungscenter gesichert.
- **Code senden**: *AI CLI: Auswahl an Agenten senden* tippt die Auswahl mit Datei und Zeilen in einen laufenden Agenten; Frage ergänzen und Enter drücken.

## Betriebssystem-Entwicklung

*Werkzeuge › OS-Entwicklung* bietet, was Kernel-Arbeit braucht:

- **In QEMU ausführen…**: Maschine (i386, x86_64, aarch64, riscv64, arm), Kernel (`-kernel`), Disk-Image oder ISO, Speicher und Kernel-Befehlszeile wählen. Die serielle Schnittstelle erscheint in einem eigenen Terminal, sodass `printf` auf COM1 dort zu sehen ist; Optionen halten bei Triple Fault an statt neu zu starten und protokollieren Interrupts.
- **In QEMU debuggen…**: QEMU wartet am GDB-Stub (Port 1234), und gdb — oder lldb, wenn gdb fehlt — verbindet sich mit den Kernel-Symbolen und allen Haltepunkten aus dem Editor (F9) und läuft weiter.
- **Multiboot-Header prüfen…**: findet einen Multiboot-1- oder -2-Header und prüft ihn wie GRUB und QEMU — Position und Ausrichtung, Prüfsumme, Flags oder Tags, Adressfelder — und sagt, was ein Bootloader ablehnen würde.
- **GDT- oder IDT-Eintrag dekodieren…**: Deskriptoren als 64-Bit-Werte, `dw`-Wörter oder Speicherauszug einfügen und Basis, Limit, Typ, Privileg und Flags lesen, oder Handler, Selektor und IST eines Gates.
- **Neues Kernel-Projekt…**: ein bootfähiger Multiboot-Kernel — `boot.S`, `kernel.c` (Bildschirm- und serielle Ausgabe), `linker.ld`, ein `Makefile` mit `run`, `debug` und `iso`, und `grub.cfg`. Er baut mit i686-elf-gcc oder clang mit ld.lld.

## Entfernte Rechner: SSH, SFTP und FTP

*Werkzeuge › Entfernte Rechner › Remote: SSH-, SFTP- und FTP-Hosts…* speichert Ihre Hosts (Name, `benutzer@host:port`, optionaler SSH-Schlüssel, Startordner) und zeigt ihre Dateien.

- **Terminal** öffnet eine SSH-Sitzung mit dem OpenSSH des Systems, sodass Farben, Schlüssel aus `~/.ssh`, der SSH-Agent und `~/.ssh/config` funktionieren. Das Passwort wird dort getippt: RYTE speichert nie SSH-Passwörter. Unter macOS und Linux teilt die Dateiliste diese eine Anmeldung zehn Minuten lang.
- **Dateien**: durchsuchen (Doppelklick auf einen Ordner), **Herunterladen…**, **Hochladen…**, **Neuer Ordner…**, **Umbenennen…**, **Löschen…**. Doppelklick auf eine Datei öffnet eine Kopie in RYTE; Speichern lädt sie wieder hoch.
- **FTP und FTPS** nutzen curl; das Passwort wird bei Bedarf erfragt und kann im Systemschlüsselbund gemerkt werden. Es erreicht curl über eine private temporäre Datei, nie über die Befehlszeile.
- **Schlüssel**: *Remote: SSH-Schlüssel erzeugen…* legt einen ed25519-Schlüssel an (die Passphrase wird im Terminal getippt), *Remote: SSH-Schlüssel auf Host kopieren…* installiert ihn mit ssh-copy-id, sodass spätere Anmeldungen kein Passwort brauchen.

## Entfernte Ordner über SSH

- *Werkzeuge › Entfernte Rechner › Remote: Entfernten Ordner über SSH öffnen…* wählt einen gespeicherten SSH-Host und einen Ordner darauf. RYTE hält eine Kopie des Ordners auf diesem Computer (in seinem Datenordner) und öffnet sie als Arbeitsbereich, sodass Explorer, Suche, Bearbeitung und Sprachserver mit lokaler Geschwindigkeit laufen.
- Änderungen werden mit `rsync` über dieselbe OpenSSH-Anmeldung wie das Terminal in beide Richtungen abgeglichen: Was Sie hier ändern, hinzufügen oder löschen, geht binnen Sekunden hinaus; Änderungen des Servers kommen alle 15 Sekunden und bei der Rückkehr zu RYTE herein. *Remote: Entfernten Ordner jetzt abgleichen* gleicht sofort ab. Bei einer auf beiden Seiten geänderten Datei gewinnt die neuere Kopie; hier geänderte, noch nicht gesendete Dateien werden nie überschrieben.
- `.git`, `node_modules`, virtuelle Umgebungen und Caches werden nicht kopiert: Führen Sie git, Builds und Tests mit *Remote: Terminal im entfernten Ordner öffnen* auf dem Server aus; das öffnet dort eine Shell im Ordner.
- Der Server braucht `rsync` (die meisten Linux-Distributionen haben es). Anmeldungen warten nie auf ein Passwort: Verwenden Sie einen SSH-Schlüssel oder melden Sie sich einmal über *Remote: SSH-, SFTP- und FTP-Hosts…* › *Terminal* an (die Anmeldung wird 10 Minuten geteilt).
- **Werkzeuge laufen auf dem Server**: Sprachserver, Aufgaben (*Aufgabe ausführen*, Build, Test) und Ausführungsbefehle starten im entfernten Ordner auf dem Host, wo die Compiler und Bibliotheken des Projekts sind; ihre Dateipfade werden auf die lokale Kopie abgebildet (Fehler unter Probleme öffnen die richtige Datei). Gerade gespeicherte Dateien werden zuerst übertragen. Auf dem Host muss der Sprachserver installiert sein (zum Beispiel `clangd`, `pyright-langserver`, `rust-analyzer`); Java bleibt auf diesem Computer. *Einstellungen › Ausführen und Erstellen › Werkzeuge dort ausführen, wo der Code liegt* schaltet das ab.

## Dev Container

- Ein Ordner mit `.devcontainer/devcontainer.json` (oder `.devcontainer.json`) öffnet sich mit *Dev Container: Im Container erneut öffnen* in seinem Container: RYTE erstellt das Dockerfile oder lädt das Image, startet den Container mit dem Ordner unter `workspaceFolder` (Standard `/workspaces/<Ordner>`), führt `postCreateCommand` einmal aus, und danach arbeiten Sprachserver, Aufgaben und Ausführungen darin. *Dev Container: Terminal im Container öffnen* öffnet dort eine Shell. Die Meldungen von docker erscheinen in der Ausgabe.
- Unterstützte Schlüssel: `image`, `build` (`dockerfile`, `context`, `args`), `workspaceFolder`, `remoteUser` / `containerUser`, `containerEnv`, `remoteEnv`, `forwardPorts` (auf 127.0.0.1 veröffentlicht), `runArgs`, `postCreateCommand`, `overrideCommand` sowie `${localWorkspaceFolder}`, `${containerWorkspaceFolder}`, `${localEnv:NAME}`. Docker-Compose-Konfigurationen und Dev Container Features werden nicht unterstützt.
- *Dev Container: Container neu erstellen* entfernt den Container und erstellt ihn neu; *Dev Container: Lokal erneut öffnen* stoppt ihn und führt wieder alles auf diesem Computer aus. Läuft der Container beim Öffnen des Ordners schon, verwendet RYTE ihn wieder. Docker Desktop, OrbStack oder Colima muss installiert sein.

## Gemeinsames Bearbeiten

- *Werkzeuge › Zusammenarbeiten: Sitzung hosten…* teilt den geöffneten Ordner und zeigt die Adresse dieses Computers, einen Port und einen Sitzungscode. Andere wählen *Zusammenarbeiten: Sitzung beitreten…*, geben Adresse und Code ein, und Sie lassen jeden einzeln zu.
- Alle tippen gleichzeitig in derselben Datei; Änderungen werden beim Eintreffen zusammengeführt, und keine Eingabe geht verloren. Cursor und Auswahl jeder Person erscheinen in ihrer Farbe, der Name beim Darüberfahren.
- Beim Host geöffnete Dateien werden sofort geteilt; ein Gast öffnet weitere mit *Zusammenarbeiten: Geteilte Datei öffnen…*. Speichern bei einem Gast (Strg+S) speichert die Datei des Hosts. *Zusammenarbeiten: Sitzung verlassen* beendet sie; ein Gast behält die Dateien als Kopien.
- Die Verbindung ist nicht verschlüsselt und funktioniert im lokalen Netzwerk. Über das Internet verwenden Sie einen SSH-Tunnel oder ein VPN.

## Reverse Engineering

*Datei › Reverse Engineering: für Reverse Engineering öffnen…* (oder **Reverse** im Hackable Studio oder die Schaltfläche im Binär-Inspektor) fragt nach einer Datei und der CPU: x86 (16, 32 oder 64 Bit), ARM, Thumb, ARM64, MIPS, RISC-V oder PowerPC. Die Architektur aus dem Header ist vorausgewählt; Dateien ohne Header (Firmware, Shellcode) werden ab Offset 0 als roher Code gelesen.

- Die **Funktionen** links zeigen wie in IDA jede im Binary gefundene Funktion: Name, Segment, Startadresse, Länge, Basisblöcke und Attribute (E Einstieg, X exportiert, S Symbol, L Blatt, T Thunk, N kehrt nicht zurück, R Schleifen). Neben Einstiegspunkt, Symbolen und Exporten folgt RYTE im Hintergrund den Aufrufen und sucht Funktionsanfänge. Nach Name, Adresse oder Segment filtern, nach jeder Spalte sortieren und eine Funktion **doppelklicken** (oder Enter), um zu ihrem Code zu springen.
- **Disassembly** (Capstone) zeigt jeden Basisblock. Doppelklick auf einen Sprung oder Aufruf folgt ihm, **Esc** geht zurück, **G** springt zu einer Adresse oder einem Namen.
- **Graph** (**Leertaste**) zeichnet den Kontrollfluss: grün ist der genommene Sprung, rot der Durchlauf. Ziehen verschiebt, Strg+Mausrad zoomt.
- **Dekompilieren (F5)** macht mit Ghidras Decompiler C aus der Funktion. Er läuft als eigenes Programm (`ryte-decompile`), kann bei großen Funktionen einen Moment dauern und RYTE nicht abstürzen lassen. Typen und Namen sind Schätzungen (`param_1`, `uVar1`), wie in Ghidra.
- **Strings** listet den Text in den Abschnitten der Datei mit der Zahl der Stellen, die ihn verwenden; Doppelklick springt zum Code, der ihn nutzt (oder listet die Stellen, wenn es mehrere sind). Das Disassembly zeigt den String oder Namen, auf den ein Befehl zeigt: `; "access denied"`, auch wenn ARM64 die Adresse mit `adrp` + `add` bildet.
- **X** listet die Querverweise auf das, was unter dem Cursor steht: wer eine Funktion aufruft, zu einem Label springt oder einen String oder eine globale Variable liest. Eingabe springt hin, **Esc** zurück.
- **N** benennt eine Funktion, ein Label oder eine Datenadresse um, **;** setzt einen Kommentar in die Zeile, **Y** legt den C-Prototyp einer Funktion fest (`int check(const char *key)`) und **Umschalt+F1** bearbeitet C-Typen (Structs, Enums, Typedefs) für Prototypen. Namen erscheinen in der Funktionsliste, im Disassembly, im Graphen und im dekompilierten C; ein Prototyp gibt dem dekompilierten C die Namen und Typen seiner Parameter. Standard-C-Typen (`int`, `unsigned long`, `size_t`, `double`, `uint32_t` …) werden für Ghidra übersetzt; ein Struct, das auf sich selbst zeigt (`struct node *next` in `struct node`), unterstützt Ghidras Parser nicht, und was er nicht verwenden kann, erscheint als Kommentar `// Nicht angewendet` über dem C. Dieselben Aktionen gibt es unter *Gehe zu › Reverse Engineering* und in der Befehlspalette.
- Namen, Kommentare, Prototypen, Typen und die gewählte CPU werden laufend in `<Datei>.ryteidb` neben der Binärdatei gespeichert (JSON, gut für Git), oder im Datenordner von RYTE, wenn dieser Ordner nicht beschreibbar ist. Eine Datenbank, die sich nicht lesen lässt, wird nie überschrieben.
- **Speicher-Scanner** (*Reverse Engineering: Speicher-Scanner*): einen Wert im Speicher eines laufenden Programms finden und eingrenzen — Typ wählen (Int32/Int64/Float/Double), Wert, Startadresse und Größe eingeben, **Erster Scan**, dann behält **Nächster Scan** die Adressen, deren Wert *gleich / größer / kleiner / geändert / unverändert* ist. Doppelklick auf ein Ergebnis setzt einen neuen Wert, **Einfrieren** schreibt ihn laufend zurück. Lesen und Schreiben laufen über den Debugger, starten Sie das Programm also mit RYTEs Debugger und halten Sie es zuerst an (keine zusätzliche Systemberechtigung).
- **Info** ist der Binär-Inspektor; **Ausführen** startet die Datei im Terminal, **Debuggen** öffnet sie in lldb oder gdb, **Hex** zeigt die Bytes der Funktion.
- **Emulieren (Umschalt+F9)** führt den Code ab der Anweisung am Cursor aus, ohne das Programm zu starten: x86-64- und ARM64-Ganzzahlanweisungen auf einer Kopie des Dateispeichers und einem eigenen Stack. Doppelklicken Sie im Panel ein Register, um der Funktion Argumente zu geben, und nutzen Sie dann die Debug-Tasten: **F7** eine Anweisung, **F8** über einen Aufruf, **Strg+F7** bis zur Rückkehr, **F9** bis zu einem Haltepunkt oder zur Rückkehr, **Strg+F2** beendet. Das Protokoll zeigt, was jede Anweisung geändert hat. Aufrufe importierter Funktionen werden übersprungen und geben 0 zurück; Gleitkomma, Systemaufrufe und die meisten Vektoranweisungen beenden die Emulation mit Hinweis.

*Reverse Engineering: JAR oder Klasse dekompilieren…* dekompiliert `.jar`-, `.war`- und `.class`-Dateien mit **Vineflower** oder **CFR** (beide enthalten) und öffnet die Java-Quellen als Ordner im Arbeitsbereich. Es nutzt das auf dem Computer installierte Java (11 oder neuer); fehlt es, bietet RYTE die Installation an (Homebrew, winget, apt oder dnf) oder sagt, wo es Java gibt.

Analysieren Sie nur Dateien, die Sie analysieren dürfen.

## Erweiterungen, große Dateien und Updates

- Erweiterungen können TextMate-Grammatiken (`.tmLanguage.json`) für Sprachen ohne Definition in RYTE mitbringen sowie Dateisymboldesigns: Auswahl mit *Ansicht › Einstellungen: Dateisymboldesign…*.
- Zeilen länger als *Längste hervorgehobene Zeile* (20 000 Zeichen) werden nicht eingefärbt, und sehr große Dateien werden von oben eingefärbt, während Sie schon arbeiten; minifizierte und mehrere Megabyte große Dateien öffnen so schnell.
- *Hilfe › Nach Updates suchen…* sucht eine neuere Version auf GitHub (auch einmal täglich beim Start; Einstellung *Nach Updates suchen*) und öffnet die Downloadseite. Es wird nichts automatisch installiert.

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

# Entwickler-Kits

Die Schaltflächen rechts von `</>` oben öffnen diese Tabs. Jedes hat auch einen Befehl in der Befehlspalette.

- **API-Werkbank**: öffnet eine OpenAPI-/Swagger-Datei (YAML oder JSON; die geöffnete Datei wird verwendet, wenn sie eine ist), einen GraphQL-Endpunkt (das Schema wird per Introspection geholt) oder einen gRPC-Server (über `grpcurl`, per Server-Reflection oder `.proto`-Datei). Wählen Sie eine Operation: Methode, URL, Header und ein Beispiel-Body werden aus der Beschreibung ausgefüllt. **Mock-Server starten** beantwortet jede Operation mit ihrer Beispielantwort auf `127.0.0.1` (standardmäßig Port 4010), damit ein Frontend laufen kann, bevor das Backend existiert.
- **Code-Karte**: Klassen mit ihren Basisklassen, eine Aufrufliste mit Aufrufern und Aufgerufenen als Graph, Dateiabhängigkeiten aus Includes und Importen, Funktionskomplexität (gezählte Verzweigungen; über 10 gelb, über 20 rot) und Funktionen, die ungenutzt aussehen. Sie liest den Quelltext und ist daher eine Schätzung: Gleichnamige Funktionen werden zusammengefasst, Aufrufe über Zeiger oder Reflection werden nicht erkannt. Doppelklick springt zum Code; Strg+Mausrad zoomt einen Graphen.
- **Lasttest**: sendet Anfragen von 1–200 gleichzeitigen Benutzern für bis zu 10 Minuten und zeichnet Anfragen pro Sekunde, Antwortzeit und Fehler live; danach zeigt er Median, 90 %- und 99 %-Antwortzeiten und die Statuscodes. Server außerhalb dieses Computers und Ihres lokalen Netzwerks fragen zuerst nach. Testen Sie nur Server, die Sie betreiben oder testen dürfen.
- **Übersetzungseditor**: öffnet `.json`-, `.arb`-, `.po`- und Qt-`.ts`-Dateien als eine Tabelle, zusammen mit den anderen Sprachen neben der Datei. Fehlende Übersetzungen werden markiert; **Nur fehlende** blendet den Rest aus. **Fehlende mit KI ausfüllen** übersetzt bis zu 40 fehlende Texte der gewählten Spalte mit dem Modell des KI-Chats; prüfen Sie sie und speichern Sie dann. Unveränderte Dateien werden byte-genau zurückgeschrieben.
- **Geplante Jobs**: Geben Sie einen cron-Ausdruck ein, um ihn in Worten zu lesen und die nächsten fünf Ausführungen zu sehen. Bearbeiten Sie die Crontab dieses Computers oder eines SSH-Hosts (Werkzeuge › Entfernte Rechner) als Tabelle und speichern Sie sie, listen Sie systemd-Timer (Linux) auf und öffnen Sie ihre Unit-Dateien.
- **Abhängigkeiten**: listet die Pakete aus `package.json` (mit Lock-Datei), `requirements.txt`, `pyproject.toml`, `Cargo.toml`, `go.mod`, `vcpkg.json` und CMake-`FetchContent`. **Online prüfen** fragt die Paket-Registrys nach Lizenzen und neuesten Versionen und osv.dev nach bekannten Schwachstellen (es werden nur Namen und Versionen gesendet); verwundbare Pakete werden rot, veraltete gelb. **SBOM exportieren…** speichert eine CycloneDX-1.5-JSON-Datei.
- **Bildschirmaufnahme**: nimmt das RYTE-Fenster oder den Editorbereich mit 10 Bildern pro Sekunde bis zu 2 Minuten auf; ein erneuter Klick auf die Schaltfläche stoppt und speichert als GIF oder MP4. Benötigt `ffmpeg`. Aufgenommen wird nur das RYTE-Fenster, keine anderen Apps.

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

**KI-Vorschläge (optional)**: *KI: Modell für Inline-Vorschläge wählen…* (auch im ⋯-Menü des KI-Chats) wählt Anbieter und Modell für KI-Vorschläge getrennt vom Chat: jeder Anbieter des KI-Chats (Anthropic, OpenAI, Google AI Studio, OpenRouter, NVIDIA NIM, xAI, Ollama oder ein eigener), die Modellliste wird vom Anbieter geladen. Ein kleines, schnelles Modell eignet sich am besten. Der Code um den Cursor wird an diesen Anbieter gesendet; Ollama läuft auf deinem Computer, und Codemodelle mit Fill-in-the-Middle erhalten auch den Code nach dem Cursor. KI-Vorschläge erscheinen nach einer kurzen Pause und stehen an erster Stelle.

**Autovervollständigung ein/aus**: *Einstellungen › Editor: Vorschläge › Autovervollständigung* (oder *Autovervollständigung umschalten* in der Befehlspalette bzw. die Kontrollkästchen im selben Dialog) schaltet Vorschlagsliste beim Tippen, Ghost-Text und Tab-Vervollständigung auf einmal ab; Strg+Leertaste und Alt+\\ fragen weiterhin auf Wunsch.

## Offline-Vervollständigung

Ohne Sprachserver – und zusammen mit einem – analysiert RYTEs eigene Vervollständigung den Code: die Gültigkeitsbereiche um den Cursor, deklarierte und abgeleitete Typen, die Mitglieder von Klassen und Standard-Containern und die Deklarationen aller Dateien im Ordner (im Hintergrund indiziert und zwischen Sitzungen zwischengespeichert). Sie läuft offline, ohne KI und ohne GPU, und ist für gewöhnliche Laptops gemacht.

- **Vorschlagsliste**: sichtbare Variablen, Parameter und Mitglieder zuerst, Namen mit passendem Typ weiter oben (`int total = |` bevorzugt int-Variablen), Deklarationen des Projekts, Schlüsselwörter. Nach `.`, `->` oder `::` nur Mitglieder.
- **Geistertext** (Tab übernimmt): die nächste Zeile einer Folge (`to.x = from.x;` `to.y = from.y;` → `to.z = from.z;`), eine Zeile wie eine frühere mit getauschten Namen, Zeilen aus dem Projekt mit gleichem Anfang und erzeugter Code: Schleifen über Sammlungen (`for` → `for (const auto &item : items) {`), Prüfungen nach möglicherweise leeren Werten und Go-Fehlern (`if err != nil { return 0, err }`), `switch` über alle Enum-Werte, der Wert für `return`, `try`-Blöcke, Getter, Setter, Konstruktoren, die nächste Feldzuweisung im Konstruktor und C++-Methodenrümpfe, die im Header deklariert, aber noch nicht definiert sind (`Klasse::` tippen).
- **Tab** nach einem Wort vervollständigt es ohne Sprachserver mit dem besten Namen der Engine.
- **Hover**: Ohne Sprachserver zeigt der Mauszeiger über einem Namen seine Deklaration, den abgeleiteten Typ und den Doku-Kommentar; Probleme an dieser Stelle stehen oben.
- Sie lernt, welche Vorschläge du annimmst und verwirfst (nur auf diesem Computer gespeichert, nie Text, der wie ein Schlüssel oder Passwort aussieht). *Vervollständigung: Gelernte Vorschläge löschen*, *Vervollständigung: Status der Engine anzeigen* (Profil, Index, Latenz), *Vervollständigung: Projektindex neu aufbauen*.
- **Einstellungen › Editor: Vervollständigungs-Engine**: Liste, Geistertext, Codeerzeugung, Zeilenvorhersage, Projektcode und Lernen ein/aus; Mindestsicherheit für Geistertext; vom Index ausgeschlossene Dateien; Leistungsprofil (Automatisch wählt Eco, Balanced oder Full nach dem Arbeitsspeicher und schaltet herunter, wenn es langsam wird).

Sprachen: C, C++, Objective-C, Java, C#, Kotlin, Swift, Dart, PHP, JavaScript, TypeScript, Python und Rust werden mit Typen analysiert; Go, Lua und Ruby nur mit Deklarationen; andere Sprachen erhalten Wortvervollständigung.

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
- **Fehler erklärt**: Jeder Fehler aus der Ausgabe von Ausführen, Builds und Aufgaben erhält im Problembereich (und im Tooltip seiner Unterstreichung) Zeilen für **Paket** (das CMake-Ziel Ihres Projekts, das Cargo- / npm- / Python- / Go-Paket oder die Bibliothek: site-packages, node_modules, Qt-Modul, Homebrew, Cargo-Registry, das SDK), **Ort** und **Behebung**. Ein Fehler, der in einer Bibliothek ausgelöst wird, wird in der Zeile Ihres Codes unterstrichen, die dorthin geführt hat (Ihr letzter Traceback- oder Stack-Frame, das `#include` oder die Template-Verwendung). Ein fehlendes Python- / npm- / Rust- / Go- / Java-Paket, ein Qt-Header oder ein CMake-Paket sagt, was zu installieren oder hinzuzufügen ist (`pip install`, `npm install`, `cargo add`, `go get`, `find_package` / `target_link_libraries`). Undefinierte Symbole beim Linken werden in der `add_executable`- / `add_library`-Zeile des Ziels in CMakeLists.txt unterstrichen. Node.js-Stacktraces werden ebenfalls gelesen.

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
- Ein Klick auf den Branch (z. B. `main*`) in der Statusleiste zeigt die geänderten Dateien mit hinzugefügten und entfernten Zeilen; ein Klick auf eine Datei öffnet ihren Diff.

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

Bei geöffneter Markdown-Datei öffnet Strg+Umschalt+V daneben eine Live-Vorschau. Schrift, Größe und Ränder: Einstellungen › Markdown. Fügen Sie einen Screenshot ein oder legen Sie Bilddateien in einer Markdown-Datei ab, um sie im Ordner `assets/` daneben zu speichern und `![](assets/…)`-Links einzufügen (*Markdown › Bildordner*).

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
- **Syntaxfarben je Sprache**: einer Sprache eigene Farben für Schlüsselwörter, Strings, Kommentare … geben; alle anderen behalten die allgemeinen.
- **Sprachpaket** (*Texte bearbeiten…* oder *Einstellungen: Sprachpaket bearbeiten…*): jeden Text der RYTE-Oberfläche in Ihrer Sprache ändern. Ihre Formulierungen liegen in einer eigenen Datei, Updates überschreiben sie nie; zum Teilen exportieren oder importieren.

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
- **Studio-Editoren**: Mit `ryte.studio` kann eine Erweiterung das geöffnete Dokument, die Tabelle, Folien, 3D-Szene, Zeichnung, den Ton, das Video oder Bild als JSON lesen und mit Operationen ändern (jede Änderung ein Rückgängig-Schritt), in JavaScript geschriebene Tabellenfunktionen hinzufügen (`registerSheetFunction`), Werkzeuge hinzufügen, die unter *Studio: Erweiterungswerkzeug ausführen…* erscheinen (`registerProcessor`), Änderungen beobachten (`onDidChange`), Dateien erstellen und öffnen, Studios wechseln und dem RYTE-Fenster Stylesheet-Regeln oder einen Titel geben. Alles, was sie hinzugefügt hat, verschwindet, wenn die Erweiterung stoppt. Siehe `docs/EXTENSION-STUDIO-API.md`.
- **Berechtigungen**: Bevor eine Erweiterung eine Internetverbindung herstellt, ein Programm ausführt oder Dateien außerhalb des Arbeitsbereichs berührt, fragt RYTE nach. Unter Einstellungen › Erweiterungen lässt sich das Ausführen von Erweiterungen ausschalten oder dies ändern. *Einstellungen › Erweiterungen › Vollzugriff für Erweiterungen* lässt alle Erweiterungen das ohne Nachfrage tun – nur für Erweiterungen, denen Sie voll vertrauen.

## Erweiterte Arbeitsabläufe

- **Spielknoten**: In **Logikgraph** Ereignisse, Bedingungen und Aktionen hinzufügen. Ausgänge zum nächsten Knoten ziehen; wahr/falsch verzweigt. Doppelklick bearbeitet, Ziehen ins Leere trennt. Der Graph wird mit der Szene gespeichert und läuft auch in HTML-/Desktop-Exporten.
- **Native Aufzeichnung**: **Nativ: Programm aufzeichnen…** verwendet Linux rr. Replay öffnet den Aufnahmeordner, Rückwärtsschritt sendet `reverse-stepi`. Export/Import nutzt native `.trace`-Archive, getrennt von Python-JSON-Traces. rr, CPU und Kernel müssen kompatibel sein.
- **Nativ: Funktion live austauschen…** kompiliert gespeicherte C/C++/Rust-Änderungen und ersetzt eine exportierte Funktion per LLDB. PID, Symbol (`Image!Symbol` für Bibliotheken) und Compilerflags angeben. Aktive Aufrufe, kurze Eingänge und inkompatible Layouts werden abgewiesen. POD-Migration erfordert `.ryte/hot-reload-state.json` und registrierte Zeiger ohne unbekannte Aliase; Zeigerfelder werden nicht geraten. C# nutzt `dotnet watch`. **Nativ: Hot Reload stoppen** beendet die Überwachung; System-Debugrechte gelten weiter.
- **Diagramm: Auswahl darstellen** zeigt `vec3(r*cos(x),r*sin(x),h*x)`, `ray(0,0,0,dx,dy,dz)` und komponentenweise `bezier(u,a,b,c,d)` im Fenster. Koeffizienten werden Regler; Ziehen dreht 3D. `x`: −10…10, `u`: 0…1, Winkel in Radiant. `length3`, `dot3`, `raySphere`, `rayPlane` berechnen Vektoren/Schnittabstände.
- **GPU: Quellprofil aufzeichnen…** braucht NVIDIA Nsight Compute, Python-Anbindung und Zeileninformationen. Programm, Argumente und SDK-Modulordner wählen. Messwerte werden auf passende offene Dateien gelegt; CSV unterstützt File/Line/Metric/Unit/Value. Samples/Zyklen bleiben ihre Einheiten, keine erfundenen Nanosekunden. Aufnahme gilt für CUDA, nicht jede Grafik-API.
- **Compiler-AST** in Code Map liest Clang/`compile_commands.json`. Die 3D-Ansicht markiert transitive Aufrufer und Datenleser, gestrichelte Linien Datenabhängigkeiten. Dynamische Aliase und gemeldete Analysegrenzen bleiben bestehen.
- Host **Zusammenarbeit: Editor oder Debugger teilen…**, Gast **Zusammenarbeit: Geteilte Ansicht öffnen**. Steuerung von Zeiger/Rad und Debugger braucht eigene Hostfreigabe. Freigabe beenden widerruft sie. Bis zu 10 Bilder/s, keine latenzfreie Desktopsteuerung.
- **SQL-Sandbox**: ausgewähltes SQLite-SQL automatisch, schreibgeschützt, Python 3, höchstens 1.000 Zeilen/fünf Sekunden. Datenbank öffnen wählt eine Datei. In API Workbench Schema in Body und **JSON-Schema simulieren** für einen lokalen Beispiel-Endpunkt mit gewählter Methode/Pfad; komplexe Regeln brauchen Beispiele/Standardwerte.
- **Arbeitsbereich: Befehl in jedem Ordner ausführen…** startet pro Ordner ein Terminal, **Arbeitsbereich: Terminalgruppe stoppen** stoppt nur diese Gruppe. **Terminal: Befehlsfavoriten…** speichert Befehlsfolgen (eine Zeile je Befehl, Abbruch bei Fehler). **Dateien: Zuletzt geändert…** zeigt Änderungen, Sessions speichert Tabs. Symbolsuche vereint bereite Sprachserver/Arbeitsbereichordner.
- **Aktualisieren und testen** prüft den Paketbefehl, sichert Manifest/Locks und führt nach Erfolg erkannte Tests aus. Ohne Tests keine Kompatibilitätsprüfung. **Vor dem Speichern prüfen** prüft optional Fehler, Reste und maskierte Geheimnisse. **Projektport ändern…** ändert `.env`-PORT-Werte; danach Server neu starten.

Details und Grenzen: `docs/ADVANCED-TOOLS.md`, `docs/GAME-ENGINE.md`, `docs/COLLABORATION.md`.

Auch im oberen Lab-Menü gibt es **Sitzung verlassen**. Die Schaltfläche **Sitzung verlassen** im WebRTC-Fenster oder in der Hosting-Bestätigung beendet die Verbindung bzw. das Hosting und widerruft die Ansichtssteuerung. Nach dem Verbinden schließt **Schließen** nur das Fenster.

- **Sitzung verlassen** — macOS: **⌘⌥⇧E** · Windows/Linux: **Ctrl+Alt+Shift+E**

## Ergänzungen zum Update

- **Speicherscanner:** Int64-Eingaben und Änderungen behalten den gesamten vorzeichenbehafteten 64-Bit-Bereich. Little-Endian-Werte erfordern einen angehaltenen Debug-Adapter mit Speicherlese-/Schreibunterstützung. Pro Bereich werden bis zu 1 MiB gelesen; unlesbare Endbytes entfallen. Zurücksetzen, Typwechsel oder Debug-Ende löschen fixierte Werte; Fortsetzen pausiert das Schreiben. Schreibvorgänge erfolgen in begrenzten Gruppen.
- **Shader:** `.ryshader` öffnet den Dev-Editor und erscheint unter Projekt-Assets. Entf entfernt Knoten samt Verbindungen; einen Eingangsport ins Leere ziehen trennt ihn. Rückgängig/Wiederholen stellt Änderungen, Bewegungen und Verbindungen wieder her. Ungültige Graphen leeren den Codeexport; beschädigte Dateien werden nicht überschrieben. Die Vorschau benötigt einen kompatiblen OpenGL-Kontext. Bearbeiten und GLSL-Export funktionieren auch ohne GPU-Vorschau.
- **KI-Debatte (CLI):** Öffnen Sie in einer Sitzung **Collaborate: AI Debate…**. Wählen Sie Claude Code, Codex CLI oder Gemini CLI und ein Modell; **CLI-Standardmodell** nutzt die eigene CLI-Vorgabe. **Konto verbinden** öffnet die offizielle Anmeldung im Terminal. Bestehende CLI-Anmeldungen werden wiederverwendet. Der Host startet mit einem Thema, Gäste wählen ihre CLI und stimmen mit **Mit meiner KI beitreten** zu. Jede CLI erzeugt lokal echte Beiträge; Anmeldedaten werden nicht geteilt und RYTE verlangt hier keinen API-Schlüssel. Kontingente und Kosten richten sich nach CLI-Konto und Anbieter. Dateikontext ist optional (standardmäßig aus, bis 6000 Zeichen). Thema, Kontext und Antworten gehen an Teilnehmende und CLI-Anbieter. Anfragen laufen im leeren temporären Ordner im Plan-/Nur-Lesen-Modus mit bestehender CLI-Konfiguration. Stopp, Ablehnen, Schließen oder Verbindungsverlust beendet auch den CLI-Prozess, nicht die Dateizusammenarbeit. 2–6 Personen (WebRTC: zwei), maximal 12 Beiträge; Zustimmung 2 Minuten, Beitrag 5 Minuten. Erforderlich: CLI-Version mit nichtinteraktivem Streaming und Modellzugriff. Details: `docs/COLLABORATION.md`.

CLI-Suchergebnisse werden kurz wiederverwendet. Nach einer Installation aktualisieren Konto verbinden oder Verbindung prüfen die Suche sofort. Ausgabe wird gebündelt, damit die Oberfläche reagiert; die letzte Ausgabe wird vor Abschluss übernommen.

## Unity-Zusammenarbeit (macOS und Windows)

Verwenden Sie dieselbe Unity-Version und schließen Sie Unity beim ersten Abgleich. Der Host öffnet den Projektordner und startet die Sitzung; beide öffnen **Collaborate: Unity Project…**. Host: Projekt verbinden. Gast: leeren Ordner oder vorhandene Kopie wählen, dann verbinden und synchronisieren. Assets, Packages, ProjectSettings und .meta werden geteilt; Library/Temp bleiben lokal. C# unterstützt Live-Coediting. Szenen/Prefabs/Bilder: reservieren, bearbeiten/speichern, Auswahl veröffentlichen. Bei Konflikten Host-Kopie oder lokale Kopie wählen. Reservierungen schützen die Veröffentlichung, nicht Unity-Inspector-Bedienung. Sicherungen liegen in `.ryte-unity/recovery`. Schließen lässt den Abgleich aktiv; Abgleich stoppen oder Sitzung verlassen beendet ihn. Grenzen: 10.000 Dateien, je 64 MiB, gesamt 2 GiB. Keine gleichzeitige Live-Objektbearbeitung. Details: `docs/UNITY-COLLABORATION.md`.


## Zusammenarbeit einrichten

Host- und Beitreten-Befehle öffnen dasselbe Einstellungsfenster. Wählen Sie unter Verbindung allgemeinen Code, Unity oder Unreal Engine, Host/Beitreten, TCP/WebRTC, Name und Projektordner. TCP-Gäste geben Adresse und Code ein. Nach der Freigabe verbindet die Projektsynchronisierung das gewählte Profil; Gäste laden mit Synchronisieren herunter. Unity erhält .meta-Dateien. Unreal teilt .uproject, Config, Content, Source, Plugins, Build und Shaders ohne erzeugte Caches. Nutzen Sie passende Engine-Versionen/Zuordnungen und reservieren Sie Szenen, Karten und binäre Assets vor der Veröffentlichung. Unter AI-Debatte wählen Sie Ihren angemeldeten CLI und das Modell; jede Person stimmt selbst der Teilnahme zu. Schließen beendet lokale AI-Teilnahme, behält aber eine verbundene Sitzung bei. Sitzung verlassen beendet sie. Ein echtes Mac/Windows-Unreal-Editor-Paar wurde nicht geprüft.
