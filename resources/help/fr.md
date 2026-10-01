# Bien démarrer

RYTE est un éditeur de code natif. Tout est intégré : aucune extension à installer.

- **Ouvrir un dossier** : Fichier › Ouvrir un dossier… (Ctrl+K Ctrl+O), glissez un dossier sur la fenêtre ou choisissez-en un dans *Récents* sur la page d’accueil. Le dossier devient l’espace de travail : l’explorateur, la recherche, Git, les serveurs de langage, les outils de compilation et le terminal travaillent dedans.
- **Ouvrir un fichier** : cliquez dessus dans l’explorateur, utilisez l’ouverture rapide (Ctrl+P), Fichier › Ouvrir un fichier… (Ctrl+O), ou glissez-le sur la fenêtre.
- **Trouver une commande** : la palette de commandes (Ctrl+Shift+P) liste toutes les commandes avec leur raccourci. Tapez quelques lettres pour filtrer.
- **Tout modifier** : Paramètres (Ctrl+,) contient toutes les options ; le Theme Studio change l’apparence de RYTE.
- RYTE mémorise le dossier, les fichiers, la disposition et la taille de la fenêtre et les restaure la fois suivante (*Paramètres › Workbench › Restaurer la session*).

## Ouvrir des fichiers

| Ce que vous ouvrez | Où cela s’ouvre |
|---|---|
| Code source et texte | L’éditeur de code, avec coloration pour plus de 350 langages |
| Images (png, jpg, gif, bmp, webp, ico, icns, tiff, tga…) | La visionneuse d’images |
| SVG | Au choix : la visionneuse d'images ou l'éditeur de code (*Fichiers › Ouvrir les fichiers SVG*). Le clic droit bascule avec **Ouvrir comme code** / **Ouvrir comme image** |
| PDF | La visionneuse PDF |
| Polices (ttf, otf, ttc, woff, woff2) | La visionneuse de polices |
| Audio (mp3, wav, ogg, opus, flac, aac, m4a, wma, aiff…) | Le lecteur audio |
| Vidéo (mp4, mkv, webm, avi, mov, wmv, flv, mpg…) | Le lecteur vidéo |
| Fichiers binaires ou illisibles | Une page d’avertissement avec **Ouvrir quand même** |

Les fichiers plus grands que *Fichiers › Plus grand fichier à ouvrir* ne sont pas ouverts comme texte.

# Workbench et disposition

La fenêtre est composée de panneaux arrondis :

- **Barre d’activité** (à gauche) : Explorateur, Recherche, Contrôle de code source, Projet, Exécuter et déboguer, et en bas le Theme Studio et les Paramètres. Cliquez à nouveau sur l’icône active pour masquer la barre latérale.
- **Barre latérale principale** : la vue choisie dans la barre d’activité.
- **Zone d’édition** : les onglets des fichiers ouverts. Fractionnez-la avec Ctrl+\ pour voir des fichiers côte à côte ; chaque partie est un *groupe d’éditeurs*.
- **Barre latérale secondaire** : le plan du fichier actuel.
- **Panneau** : Terminal, Sortie, Problèmes, Références et Console de débogage.
- **Barre d’état** : branche Git, problèmes, position du curseur, retrait, encodage, langage, interpréteur Python, état du serveur de langage et thème. Cliquez sur un élément pour agir.

## Boutons de disposition

Les quatre boutons en haut à droite affichent ou masquent la barre latérale principale (Ctrl+B), le panneau (Ctrl+J) et la barre latérale secondaire (Ctrl+Alt+B). Le premier ouvre **Personnaliser la disposition** : afficher ou masquer chaque partie, barre latérale à gauche ou à droite, panneau en bas, à gauche ou à droite, mode Zen (Ctrl+K Z) et plein écran (F11).

## Onglets

Glissez les onglets pour les réorganiser. Clic droit : Fermer, Fermer les autres, Fractionner à droite, Copier le chemin et Révéler dans l’explorateur. Un point (●) signale des modifications non enregistrées. Ctrl+Tab et Ctrl+Shift+Tab changent d’onglet ; Ctrl+W en ferme un.

## Palette de commandes et ouverture rapide

- **Ctrl+P** — trouver un fichier par son nom. Tapez `:` suivi d’un nombre pour aller à une ligne.
- **Ctrl+Shift+P** — exécuter n’importe quelle commande.
- **Ctrl+Shift+O** — aller à un symbole (fonction, classe…) du fichier actuel.
- **Ctrl+G** — aller à une ligne.

La zone de recherche en haut de la fenêtre (*centre de commandes*) ouvre aussi l’ouverture rapide.

# Explorateur

- Cliquez sur un dossier pour l’ouvrir — sa flèche pivote vers le bas — et cliquez à nouveau pour le fermer.
- Un clic ouvre un fichier (ou un double-clic, voir *Explorateur › Ouvrir d’un simple clic*).
- Clic droit : Nouveau fichier, Nouveau dossier, Renommer, Mettre à la corbeille, Copier le chemin, Copier le chemin relatif, Afficher dans l’Explorateur de fichiers/Finder et Ouvrir dans le terminal.
- Glissez fichiers et dossiers pour les déplacer (avec une confirmation désactivable).
- Les noms sont colorés selon leur état Git : modifié, ajouté, non suivi, supprimé.
- Fichiers cachés, noms exclus (*Fichiers › Exclure*, caractères génériques acceptés), tri, icônes, retrait et espacement : Paramètres › Explorateur.

# Modifier du code

## Les bases

Annuler Ctrl+Z, Rétablir Ctrl+Y, Couper/Copier/Coller Ctrl+X/C/V. Sans sélection, Couper et Copier prennent la ligne entière. Tab et Maj+Tab augmentent ou réduisent le retrait des lignes sélectionnées.

- **Déplacer la ligne** : Alt+Haut / Alt+Bas. **Copier la ligne** : Maj+Alt+Bas. **Supprimer la ligne** : Ctrl+Shift+K.
- **Commenter** : Ctrl+/ bascule les commentaires de ligne, Maj+Alt+A un commentaire de bloc, selon le style du langage.
- **Fermeture automatique** : crochets et guillemets se ferment seuls ; taper le caractère fermant passe par-dessus ; Retour arrière entre une paire supprime les deux ; taper un crochet sur une sélection l’entoure.
- **Retrait automatique** : Entrée conserve le retrait et l’augmente après `{` ou `:` ; `}` se désindente seul.
- Le **retrait** est détecté à l’ouverture du fichier (tabulations ou espaces et leur largeur).
- **Transformer** : menu Édition › Majuscules, Minuscules, Casse de titre, Trier les lignes.
- **Mettre en forme le document** (Shift+Alt+F) utilise le serveur de langage ; *Mettre en forme à l’enregistrement* le fait à chaque enregistrement.

## Plusieurs curseurs et sélections

- Alt+clic ajoute un curseur (ou Ctrl+clic, voir *Modificateur multicurseur*).
- Ctrl+Alt+Haut / Bas ajoute un curseur sur la ligne au-dessus ou en dessous.
- Ctrl+D sélectionne l’occurrence suivante ; Ctrl+Shift+L les sélectionne toutes.
- **Alt+Maj+glisser** fait une sélection rectangulaire (en colonne).
- Ce que vous tapez s’applique à chaque curseur. Échap revient à un seul curseur.

## Rechercher et remplacer

Ctrl+F ouvre la barre de recherche et Ctrl+H ajoute Remplacer. Activez *Respecter la casse* (Aa) et *Expression régulière* (.*). Entrée va à la correspondance suivante, Maj+Entrée à la précédente. Toutes sont surlignées et comptées. Recherchez dans tout l’espace de travail avec Ctrl+Shift+F.

## Repli, minimap et repères

- Cliquez sur les flèches de la marge ou utilisez Ctrl+Shift+[ et Ctrl+Shift+] pour replier et déplier ; Ctrl+K Ctrl+0 replie tout et Ctrl+K Ctrl+J déplie tout.
- La minimap à droite montre tout le fichier ; cliquez ou glissez pour défiler.
- Repères de retrait, règles, espaces visibles, numéros de ligne (normaux, relatifs, toutes les 10 lignes) et surlignage de la ligne courante : Paramètres › Éditeur.

## Zoom

Ctrl+= et Ctrl+- changent la taille de police de l’éditeur, Ctrl+0 la réinitialise. Ctrl+molette fait de même. Alt+molette défile plus vite.

# Intelligence du code

RYTE démarre un serveur de langage pour les langages qu’il connaît et le télécharge la première fois qu’il est nécessaire :

| Langage | Serveur |
|---|---|
| C, C++, Objective-C | clangd |
| Python | basedpyright |
| C# | csharp-ls |
| Java | Eclipse JDT LS (nécessite un JDK) |
| Kotlin | Kotlin Language Server |

Avec un serveur actif vous obtenez :

- **Suggestions** pendant la saisie et avec Ctrl+Space, extraits compris.
- **Aide sur les signatures** pendant la saisie des arguments.
- **Informations au survol** du code.
- **Diagnostics** : erreurs et avertissements soulignés, marqués dans la marge et listés dans le panneau Problèmes (Ctrl+Shift+M). F8 va au suivant.
- **Atteindre la définition** (F12 ou Ctrl+clic), **Rechercher toutes les références** (Shift+F12), **Renommer le symbole** (F2) et **Correction rapide** (Ctrl+.).
- **Plan** et **fil d’Ariane**.

La barre d’état indique l’état de chaque serveur. *Exécuter › Redémarrer le serveur de langage* le redémarre. Dans Paramètres › Serveurs de langage, vous pouvez les désactiver, indiquer votre propre exécutable ou ajouter des arguments. Sans serveur, RYTE propose quand même les mots du document et les mots-clés.

## Langages et extraits

La coloration couvre plus de 350 langages. Changez le langage du fichier avec Ctrl+K M ou en cliquant sur le langage dans la barre d’état. Les extraits apparaissent dans les suggestions et se développent avec Tab.

# Exécuter et compiler

- **F5** démarre le débogage (ou continue en pause). **Ctrl+F5** exécute sans débogage. **Ctrl+Shift+B** compile le projet.
- RYTE détecte le système de compilation du dossier : CMake (avec Ninja si disponible), Gradle (Groovy et Kotlin DSL), Maven, .NET et Python. La vue **Projet** affiche les outils détectés et les tâches Gradle.
- **Exécuter le fichier actuel** compile et exécute un seul fichier : C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust et d’autres.
- La sortie s’affiche dans le terminal. Type et dossier de compilation, arguments CMake/Gradle, norme C++ et options du compilateur : Paramètres › Exécution et compilation.

# Débogage

1. Cliquez dans la marge gauche d’une ligne, ou appuyez sur F9, pour poser un **point d’arrêt**. Clic droit pour ajouter une condition.
2. Appuyez sur **F5**. RYTE compile si besoin et démarre le débogueur du langage : lldb-dap ou GDB pour C/C++, debugpy pour Python, netcoredbg pour C#, java-debug pour Java et kotlin-debug-adapter pour Kotlin. Les débogueurs manquants sont téléchargés si possible.
3. À l’arrêt, la ligne est surlignée. Utilisez la barre flottante ou les touches : Continuer F5, Pause F6, Pas à pas principal F10, Pas à pas détaillé F11, Pas à pas sortant Shift+F11, Redémarrer Ctrl+Shift+F5, Arrêter Shift+F5.
4. La vue **Exécuter et déboguer** (Ctrl+Shift+D) affiche la pile des appels, les variables et les expressions espionnées. Survolez une variable pour voir sa valeur. La **Console de débogage** (Ctrl+Shift+Y) évalue des expressions pendant la pause.

# Python

- **Python : sélectionner l’interpréteur** (ou clic sur la version de Python dans la barre d’état) liste les environnements virtuels du dossier (`.venv`, `venv`, `env`…), les environnements conda, les versions pyenv, les installations du lanceur `py` et le Python du PATH. Le choix est mémorisé par dossier.
- L’interpréteur choisi sert partout : exécution, débogage, serveur de langage (basedpyright) et terminal, où son environnement est placé en tête du PATH pour que `python` et `pip` l’utilisent.
- **Python : créer un environnement** crée `.venv`, installe `requirements.txt` s’il existe et le sélectionne.
- **Python : démarrer le REPL** ouvre Python interactif dans le terminal.
- **Maj+Entrée** dans un fichier Python exécute la sélection dans le REPL. Sans sélection, la ligne actuelle est envoyée — ou tout le bloc si la ligne se termine par `:` — puis le curseur passe à la ligne suivante.
- Rigueur des types, portée des diagnostics, chemins supplémentaires et indications en ligne : Paramètres › Serveurs de langage.

# Terminal

Le panneau du terminal (Ctrl+`) exécute des commandes dans votre shell : cmd.exe sous Windows par défaut, ou PowerShell, Git Bash ou celui défini dans *Terminal › Shell*. Haut et Bas rappellent les commandes, Ctrl+C arrête la commande et `cd` change de dossier. Les programmes qui lisent une saisie (`input()` de Python, le REPL) reçoivent ce que vous tapez. Couleurs, barres de progression et sortie UTF-8 s’affichent correctement. Police, historique, variables d’environnement et plus : Paramètres › Terminal.

# Contrôle de code source (Git)

La vue Contrôle de code source (Ctrl+Shift+G) affiche les modifications indexées et les modifications :

- Cliquez sur un fichier pour voir le diff. Clic droit pour indexer, désindexer ou annuler.
- Tapez un message et appuyez sur Ctrl+Entrée ou **Valider**. Si rien n’est indexé, *Tout valider* indexe tout d’abord (commit intelligent).
- Le menu des branches change ou crée une branche. Tirer, Pousser et Récupérer sont en haut ; les dépôts distants peuvent être ajoutés ou modifiés.
- Clonez un dépôt avec Fichier › Cloner un dépôt Git…
- Les lignes modifiées sont marquées dans la marge : ajoutées, modifiées et supprimées.

Récupération automatique, tirage avec rebase, avertissement de longueur du message et plus : Paramètres › Git.

# Recherche

Rechercher (Ctrl+Shift+F) parcourt tous les fichiers du dossier. Activez la casse et les expressions régulières, et limitez à des fichiers comme `*.cpp, *.h`. Les résultats sont groupés par fichier ; cliquez pour ouvrir à la bonne ligne. Dossiers exclus, nombre maximal de résultats et taille maximale : Paramètres › Recherche.

# Visionneuse d’images

- La **molette** zoome vers la souris, en douceur. Un **clic** agrandit, **Alt+clic** réduit.
- **Espace + glisser** (ou glisser avec le bouton du milieu, ou un simple glisser) déplace l’image.
- En fort zoom, les pixels restent nets et une grille de pixels apparaît pour les inspecter un par un. La barre du bas affiche la taille, le zoom, ainsi que la position et la couleur du pixel sous la souris.
- Touches : + et − zoom, 0 ajuste à la fenêtre, 1 taille réelle, flèches pour se déplacer.
- Clic droit : Copier l’image, Copier la couleur, zoom, Copier le chemin, Enregistrer une copie sous… et Afficher dans l’Explorateur de fichiers.
- Les images animées GIF, WebP et APNG sont lues. Espace (un appui, sans glisser) ou K met en pause, virgule et point avancent d'une image, et le bouton en bas à gauche lit et met en pause. *Paramètres › Visionneuse d'images › Lire les animations*.

# Visionneuse PDF

Les fichiers PDF s'ouvrent dans la visionneuse PDF de RYTE.

- La barre propose les miniatures des pages, page précédente/suivante, un champ de numéro de page (un nombre ou une étiquette imprimée comme `iv`), le zoom (Ajuster à la largeur, Ajuster à la page ou un pourcentage) et la recherche dans le document.
- Ctrl+molette ou Ctrl+= / Ctrl+- zooment, Ctrl+0 ajuste à la largeur. Ctrl+F recherche ; Entrée et Maj+Entrée vont au résultat suivant et précédent.
- Les documents protégés demandent le mot de passe.
- Clic droit : Copier le texte de la page, zoom, **Pages sombres** (inverse les pages avec un thème sombre) et les actions sur le fichier.
- Le zoom initial, les miniatures, les pages sombres et l'espacement sont dans Paramètres › Visionneuse PDF.

# Visionneuse de polices

À l’ouverture d’une police s’affichent sa famille, son style, ses détails et quatre onglets :

- **Testeur de texte** : tapez directement dans la police. Choisissez le texte d’exemple et la taille.
- **Cascade** : l’exemple à de nombreuses tailles.
- **Glyphes** : tous les caractères. Filtrez par caractères ou par point de code comme `U+AC00` ; cliquez sur un glyphe pour ses détails et le copier.
- **Infos** : noms, version, licence et autres métadonnées.

Clic droit : Copier le caractère, Copier le nom de la famille, Copier l’aperçu en image et les actions sur le fichier.

# Audio et vidéo

Les fichiers audio et vidéo se lisent dans RYTE.

- Espace (ou K) lecture/pause, Gauche/Droite avancent ou reculent, Haut/Bas changent le volume, M coupe le son, L répète, Début revient au début.
- La barre contient lecture/pause, la barre de progression (cliquez n’importe où pour y aller), le temps, la répétition, la vitesse (0,25× à 2×), le son et le volume.
- Vidéo : cliquez sur l’image pour lire ou mettre en pause, double-clic ou F pour le plein écran, Échap pour en sortir. Clic droit pour copier ou enregistrer l’image actuelle.
- L’audio affiche la pochette, le titre, l’artiste, l’album, la durée et le débit si le fichier les contient.
- Lecture automatique, répétition, volume initial et pas de saut : Paramètres › Audio et vidéo.

# Aperçu Markdown

Avec un fichier Markdown ouvert, Ctrl+Shift+V ouvre un aperçu en direct à côté. Police, taille et marges : Paramètres › Markdown.

# Aperçu HTML

Avec un fichier HTML ouvert, Ctrl+Shift+V (ou *Ouvrir l'aperçu* dans le menu contextuel de l'explorateur) affiche la page rendue par Chromium à côté du code.

- **Direct** : l'aperçu se recharge quand le fichier HTML ou les CSS, JavaScript et images qu'il lie changent. Désactivez-le pour suspendre le lien ; Actualiser (Ctrl+R) met à jour à la main.
- Les modifications non enregistrées apparaissent pendant la saisie (*Paramètres › Aperçu HTML › Mettre à jour pendant la saisie*).
- **JS** active ou désactive JavaScript. Les messages `console.log` apparaissent dans le panneau Sortie.
- **Outils de développement** (F12) ouvre les DevTools de Chromium à côté de la page : éléments, styles, console, réseau.
- Depuis la barre, ouvrez la page dans le navigateur RYTE ou dans celui du système.

# Navigateur Web

Le globe de la barre d'activité (ou *Navigateur Web* dans la palette de commandes) ouvre un onglet de navigateur au style de RYTE. Tapez des mots pour chercher avec Google, ou une adresse pour l'ouvrir.

- Précédent/Suivant (Alt+Left/Right), Actualiser (Ctrl+R), Accueil, barre d'adresse (Ctrl+L), rechercher dans la page (Ctrl+F), DevTools (F12).
- La page utilise le moteur Web du système (Microsoft Edge WebView2 sous Windows, WebKit de Safari sous macOS) : des sites comme Google fonctionnent comme dans un navigateur normal. Sous Windows, les DevTools s'ouvrent dans leur propre fenêtre.
- Sélectionnez du texte dans l'éditeur puis clic droit › **Rechercher sur le Web**, ou utilisez *Rechercher sur le Web…* (Ctrl+K Ctrl+W).
- Les pages utilisent la police, les barres de défilement et le mode sombre de RYTE. Moteur de recherche, page d'accueil, zoom, JavaScript et style sont dans Paramètres › Navigateur Web.

# Ouvrir des fichiers depuis l'Explorateur

Sous Windows, *Fichier › Associations de fichiers…* permet à RYTE d'ouvrir des types comme .py, .js et .ts depuis l'Explorateur de fichiers, comme VS Code. Choisissez les types, ajoutez si vous voulez **Ouvrir avec RYTE** au menu contextuel, puis appliquez. RYTE est ajouté à *Ouvrir avec* ; la première fois, Windows demande quelle application utiliser. **Tout supprimer** annule tout. Seul votre compte utilisateur est modifié.

Les fichiers ouverts ainsi vont dans la fenêtre RYTE déjà ouverte (*Paramètres › Fenêtre › Ouvrir les fichiers dans la fenêtre en cours*).

# Polices

L'interface utilise la police Pretendard intégrée. Dans l'éditeur de code et le terminal, les caractères coréens (hangul) utilisent la police D2Coding intégrée et le texte latin garde la police de l'éditeur. Changez-la dans *Paramètres › Éditeur › Police hangul*.

# Theme Studio

Le Theme Studio (icône de palette dans la barre d’activité, ou Ctrl+K Ctrl+T) modifie chaque partie de l’apparence de RYTE avec un aperçu en direct :

- Toutes les couleurs de l’interface, de l’éditeur et de la coloration syntaxique.
- Rayon des coins, bordures, espaces entre panneaux, opacité de la fenêtre et des panneaux.
- Une image d’arrière-plan avec son opacité et son placement.
- Taille des icônes et remplacement de n’importe quelle icône par votre SVG ou PNG.
- Polices et vitesse des animations.

Enregistrez un thème pour le garder, importez-le ou exportez-le en JSON pour le partager. Thème de couleur… (Ctrl+K Ctrl+Shift+T) change rapidement de thème. Un clic sur une pastille ouvre le sélecteur de couleur de RYTE : glissez dans le carré pour la saturation et la luminosité, utilisez les barres pour la teinte et l’opacité, saisissez une valeur hexadécimale ou RGBA, choisissez parmi les couleurs du thème ou récentes, ou prélevez une couleur n’importe où à l’écran avec la pipette.

# Paramètres

Paramètres (Ctrl+,) liste toutes les options par catégorie. Tapez dans la zone de recherche pour en trouver une par nom, clé ou description ; tapez `@modified` pour ne voir que ce que vous avez changé. Chaque paramètre modifié a un point et un bouton de réinitialisation.

- **Portée par langage** : choisissez un langage en haut pour modifier des paramètres uniquement pour lui (par exemple une autre taille de tabulation pour Python).
- **settings.json** : tous les paramètres sont stockés dans un fichier JSON modifiable directement (*Ouvrir settings.json*) ; les changements s’appliquent dès l’enregistrement.
- La molette fait défiler la page au lieu de modifier les champs numériques, curseurs et listes (*La molette modifie les valeurs* le réactive).
- **Langue d’affichage** : English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский et Português (Brasil). RYTE redémarre pour l’appliquer.

La liste complète des paramètres, avec description et valeur par défaut, se trouve à la fin de cette aide.

# Installer et mettre à jour

- **Windows** : lancez `RYTE-Setup-<version>-x64.exe`. RYTE s'installe pour votre compte, sans droits administrateur (dans `%LOCALAPPDATA%\Programs\RYTE`) ; Options permet de choisir le dossier, les raccourcis du menu Démarrer et du bureau, l'ouverture des fichiers de code depuis l'Explorateur et l'ajout au PATH. Lancer un programme d'installation plus récent met RYTE à jour en gardant vos paramètres. Désinstallez depuis *Paramètres › Applications* ou avec *Uninstall RYTE.exe* ; les paramètres ne sont supprimés que si vous cochez la case. `--silent` installe sans questions.
- **macOS** : ouvrez `RYTE-macOS-universal.dmg` et faites glisser RYTE dans Applications.

# Fichiers et dossiers sur le disque

- Paramètres : `settings.json` dans le dossier de données de RYTE (*Ouvrir les paramètres (JSON)* l’ouvre).
- Serveurs de langage et débogueurs téléchargés : le dossier `servers` à côté.
- Vos thèmes : le dossier `themes` à côté.

# Dépannage

- **Pas de suggestions ni d’erreurs** : vérifiez le serveur de langage dans la barre d’état. S’il indique *non installé* ou *échec de l’installation*, vérifiez la connexion ou indiquez l’exécutable dans Paramètres › Serveurs de langage, puis *Redémarrer le serveur de langage*. Java nécessite un JDK.
- **Python introuvable** : installez Python ou choisissez-le avec *Python : sélectionner l’interpréteur*.
- **Exécuter ne fait rien** : ouvrez un dossier avec un fichier de compilation, ou utilisez *Exécuter le fichier actuel* pour un fichier seul. Lisez les messages du compilateur dans le terminal.
- **Un fichier s’est ouvert en texte illisible** : fermez-le et rouvrez-le ; les fichiers binaires affichent un avertissement. N’utilisez **Ouvrir quand même** que pour des fichiers texte dans un encodage inhabituel.
- **Tout paraît trop petit ou trop grand** : changez *Taille de police de l’interface* dans Paramètres › Apparence ou le zoom dans Paramètres › Fenêtre.
