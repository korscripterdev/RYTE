# Bien démarrer

RYTE est un éditeur de code natif. Tout est intégré : aucune extension à installer.

- **Ouvrir un dossier** : Fichier › Ouvrir un dossier… (Ctrl+K Ctrl+O), glissez un dossier sur la fenêtre ou choisissez-en un dans *Récents* sur la page d’accueil. Le dossier devient l’espace de travail : l’explorateur, la recherche, Git, les serveurs de langage, les outils de compilation et le terminal travaillent dedans.
- **Ouvrir un fichier** : cliquez dessus dans l’explorateur, utilisez l’ouverture rapide (Ctrl+P), Fichier › Ouvrir un fichier… (Ctrl+O), ou glissez-le sur la fenêtre.
- **Trouver une commande** : la palette de commandes (Ctrl+Shift+P) liste toutes les commandes avec leur raccourci. Tapez quelques lettres pour filtrer.
- **Tout modifier** : Paramètres (Ctrl+,) contient toutes les options ; le Theme Studio change l’apparence de RYTE.
- RYTE mémorise le dossier, les fichiers, la disposition et la taille de la fenêtre et les restaure la fois suivante (*Paramètres › Workbench › Restaurer la session*).

## Agents, corrections de compilation et MCP

- **Espace de travail IA** : ouvrez *IA : Ouvrir l’espace des agents*, ajoutez un agent, attribuez une tâche et choisissez CLI et modèle. Utilisez **Connecter un compte** puis **Vérifier la connexion**. L’authentification est celle du fournisseur ; ses agents partagent le compte CLI courant. **Démarrer l’équipe** lance les tâches dans l’ordre ; **Transmettre le résultat…** passe un résultat à un autre agent. **Changer d’agent** change la conversation ; **Chat IA par défaut** revient au chat API.
- **Agent de compilation : Compiler et corriger avec l’IA** compile, transmet les erreurs à l’IA et recommence dans la limite configurée. Ouvrez le projet, configurez l’IA et vérifiez les permissions sur fichiers et commandes. **Agent de compilation : Arrêter** annule.
- **CLI IA : Donner les outils RYTE aux agents (MCP)…** copie la commande de configuration du CLI officiel. Exécutez-la une fois dans un terminal. `ryte-mcp` fournit les outils texte et l’analyse d’exécutables, avec lecture limitée au dossier de travail de l’agent ; cela n’accorde pas toutes les permissions RYTE.
- **Écran de l’IA** — l’IA teste dans son propre RYTE : les outils `app_start`, `app_screenshot`, `app_click`, `app_type`, `app_key`, `app_scroll`, `app_drag`, `app_command`, `app_open`, `app_wait` et `app_stop` (dans le chat IA, et dans `ryte-mcp` pour Claude Code, Gemini CLI et Codex) lancent une copie cachée de RYTE (hors écran, avec ses propres réglages), la regardent, cliquent ou tapent, et reçoivent une image après chaque étape. Elle ne bouge jamais votre souris et ne tape jamais dans vos fenêtres. L’onglet **Écran de l’IA** s’ouvre tout seul à côté de votre code et montre cette copie en direct, l’endroit du dernier clic et chaque étape ; **Arrêter le RYTE de l’IA** la termine (*IA : regarder l’écran de l’IA* ouvre l’onglet). Le chat IA demande une fois par conversation, car dans cette copie l’IA peut faire ce que fait RYTE, comme modifier les fichiers du dossier qu’elle ouvre. `app` choisit l’exécutable RYTE, ce qui permet de tester une nouvelle compilation. Seul RYTE peut être piloté (y compris les écrans, flux et jeux de Dev Studio qui s’y exécutent) ; les autres programmes non. Les modèles du chat IA doivent accepter les images ; les trois plus récentes sont envoyées.
- **L’IA joue à vos applications** (macOS et Windows) : les outils `win_start` (une .app, un exécutable ou une commande shell comme `cargo run`), `win_screenshot`, `win_click`, `win_type`, `win_key` (`hold_ms` maintient une touche, pour les jeux), `win_scroll`, `win_drag`, `win_wait` et `win_stop` permettent à l’IA de compiler un programme, de le lancer, de regarder sa fenêtre et d’y cliquer et d’y appuyer sur des touches. RYTE ajoute un écran invisible et y place la fenêtre du programme : elle n’apparaît pas sur votre écran, et les touches vont à ce programme seulement. macOS ne laisse pas la souris atteindre un seul programme : à chaque clic, le pointeur saute sur l’écran invisible et revient aussitôt (quelques centièmes de seconde) ; le programme repasse ensuite derrière votre app, donc votre saisie n’est pas interrompue. Aucune machine virtuelle n’est utilisée : pas de disque en plus, et seulement la mémoire du programme lui-même. Vous le regardez en direct dans l’onglet **Écran de l’IA**, amenez la fenêtre sur votre écran avec **Afficher la fenêtre** et l’arrêtez avec **Arrêter l’application** ; quitter RYTE le quitte aussi. Le chat IA demande une fois par chat. Dans l’Espace de travail IA, réglez l’**Accès** d’un agent sur **Compiler, lancer et jouer aux applications** : il exécute alors les commandes sans demander, reçoit ces outils via `ryte-mcp` (CLI Claude, Gemini et Codex) et doit lancer les programmes à fenêtre uniquement avec `win_start` ; ne l’utilisez que dans des dossiers de confiance. Le programme s’exécute sur cet ordinateur avec vos droits. macOS doit autoriser RYTE pour **Enregistrement de l’écran** et **Accessibilité** dans Réglages Système › Confidentialité et sécurité ; le premier essai ouvre les demandes. Un RYTE recompilé peut devoir être autorisé à nouveau. Pour Gemini, RYTE s’installe comme extension Gemini (`~/.gemini/extensions/ryte`) au démarrage d’un tel agent ; Gemini ne l’utilise que dans les dossiers de confiance, et supprimer ce dossier la retire. Si un tel agent lance lui-même un programme à fenêtre au lieu d’utiliser win_start, RYTE déplace aussi cette fenêtre vers l’écran invisible, donc elle n’apparaît jamais sur le vôtre. Sous Windows, RYTE déplace la fenêtre hors de tous les écrans au lieu d’ajouter un écran, et envoie les clics et les touches sous forme de messages de fenêtre : le pointeur ne saute pas et aucune autorisation supplémentaire n’est nécessaire ; la capture peut être noire pour certaines fenêtres de jeux GPU/DirectX, et les jeux qui lisent l’entrée brute peuvent ne pas recevoir les touches.

## Programmation en binôme WebRTC

Nécessite Qt WebEngine. Dans Collaborer ou le menu Lab à l’éclair, l’hôte ouvre un projet, choisit **Héberger une programmation en binôme WebRTC…**, démarre la session et clique sur **Créer l’invitation**. L’invité choisit **Rejoindre une programmation en binôme WebRTC…**, colle le jeton et clique sur **Créer la réponse**. Renvoyez la réponse en privé ; l’hôte la colle, choisit **Connecter avec la réponse** puis autorise l’invité. Fichiers, modifications simultanées et curseurs sont chiffrés. La liste partagée ouvre d’autres fichiers ; Quitter la session déconnecte. Fermer la fenêtre avant la connexion annule ; après, la session continue.

Aucun relais public n’est fourni. Derrière NAT, configurez STUN/TURN et les identifiants TURN avant de créer les jetons ; ils ne sont pas enregistrés. Les jetons contiennent adresses et accès au dossier : échangez-les en privé. Après cinq minutes sans connexion ou un échec, créez de nouveaux jetons. Un hôte et un invité ; aucun partage de terminal, audio ou vidéo. La collaboration TCP reste distincte et nécessite SSH/VPN sur un réseau non fiable.

## Ajouts au jeu et styles d’interface

- Enregistrez la scène, choisissez **Nouveau plugin de comportement…** dans le menu supplémentaire de la barre et modifiez `plugins/<nom>.js`. Enregistrez, puis choisissez son entrée **(plugin)** dans Ajouter un comportement. `RyteEngine.defineBehavior` définit les champs et les callbacks `update(entity, settings, dt, game)` / `collide(entity, settings, other, game)`. Relancez la lecture après modification. Les exports HTML et bureau incluent les plugins ; partagez aussi leur dossier avec la scène. API : `docs/GAME-ENGINE.md`, Plugins.
- Les réglages de scène contrôlent l’obscurité ; **Lumière** ajoute couleur, rayon et intensité, sans ombres des murs. La parallaxe règle le mouvement de caméra (0 = écran, 1 = normal) ; le pavage des sprites répète le fond. Verrouiller les calques empêche sélection et déplacement. La recherche de chemin suit un objet nommé en évitant les cases solides.
- Dans **Chronologie**, choisissez un temps, déplacez l’objet et ajoutez les clés des valeurs actuelles ; l’interpolation est linéaire. Glissez les images des **Ressources** vers la scène ou double-cliquez pour changer un sprite. L’export bureau inclut lecteur, scène et ressources ; sans Qt empaqueté par les outils de déploiement, Qt doit être installé sur la cible.
- **Copier le style** mémorise couleurs, bordure, coins, police et ombre. Sélectionnez les cibles et **Coller le style** ; une annulation restaure le tout.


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

## Workspace Home et projets .ryproj

- **Workspace Home** est la page d’accueil : Nouveau projet (modèles : vide, C++ avec CMake, Python, page web), Ouvrir un projet, ouvrir un dossier ou un fichier, Restaurer la dernière session, projets récents avec recherche, Paramètres et Extensions. *Aide › Bienvenue* la réaffiche.
- *Paramètres › Workbench › Démarrage* choisit ce qui s’affiche au démarrage : Workspace Home, Dernier projet (même si Restaurer la session est désactivé), Code Studio (éditeur vide) ou Projet choisi (*Projet de démarrage* : un .ryproj, un dossier ou un .code-workspace).
- Un fichier **.ryproj** décrit le projet pour tous les Studios : nom, type, identifiant, dossiers de sources, scènes, ressources et documents, réglages de compilation par plateforme, extensions et dépendances. C’est du JSON prévu pour le contrôle de version ; il ne contient ni disposition, ni conversations d’IA, ni sauvegardes, ni mots de passe, jetons ou clés d’API (ces clés sont ignorées). Double-cliquez dessus ou utilisez *Fichier › Ouvrir un projet…*. Les chemins doivent rester dans le projet ; un fichier d’un RYTE plus récent est refusé, un ancien est mis à jour en gardant l’original sous `.v0.bak`. Ouvrir un projet n’exécute et n’installe rien : les extensions indiquées sont seulement listées.
- *Fichier › Projet : créer un .ryproj pour ce dossier* transforme un dossier existant en projet ; seul le nouveau fichier est écrit.

## Studios

**Code**, **Dev** et **Designer** en haut changent de Studio (aussi *Affichage › Studio* et la palette de commandes). Le changement va au dernier onglet de ce Studio ; rien n’est fermé ni rechargé, donc curseurs, zoom et modifications non enregistrées restent. Le Studio en surbrillance suit l’onglet actif.
- **Code Studio** : l’éditeur et tout le reste de RYTE.
- **Espace de travail Dev Studio** : choisir **Dev** remplace les outils de code par la barre latérale propre à Dev Studio. Elle présente le dossier ouvert comme un projet — **Écrans** (`.ryui`), **Flux** (`.ryflow`), **Scènes** (`.ryscene`) et **Ressources** (images, sons, `plugins/*.js`) — avec **Exécuter** (lance l’écran ouvert comme application, exécute le flux ouvert ou joue la scène ouverte) et **+ Écran / + Flux / + Scène**, qui créent un fichier dans le dossier du projet et l’ouvrent. La page d’accueil demande *Que allez-vous créer ?* avec des tuiles pour un écran d’application, un flux et un jeu 2D, ainsi que vos fichiers Dev récents. Choisir **Code** rétablit la barre d’activité et les vues latérales.
- **Studio Hackable** (le bouton **Hackable**, *Studio : Studio Hackable*, Ctrl+Alt+4) : rétro-ingénierie et analyse de sécurité dans un seul espace, pour des logiciels qui vous appartiennent ou que vous pouvez analyser. Sa barre latérale liste les programmes du dossier ouvert (ELF, PE et Mach-O d’après leur en-tête, plus .jar, .class, .apk et .dex ; double-cliquez pour en analyser un) et les outils : **Rétro-ingénierie**, **Hex**, **Secrets**, **Vulnérabilités**, **Semgrep**, **Historique Git**, **Java / JAR** et **APK**. La page d’accueil demande *Qu’allez-vous décortiquer ?* avec des tuiles pour ces outils et les programmes récents. L’espace de rétro-ingénierie, les vues binaires et l’éditeur hexadécimal s’y ouvrent ; choisir **Code** rétablit les outils de code.
- **Dev Studio › Concepteur d’UI** (`.ryui`) : ajoutez texte, boutons, boîtes, champs et images ; faites-les glisser (aimantés à une grille de 8 pixels ; Alt pour un déplacement libre) ; modifiez à droite nom, texte, position, taille, police, couleurs, bordure, rayon des coins, opacité et rotation ; ordonnez les calques ; annuler et rétablir ; choisissez une taille d’écran ; **Aperçu** ou **Exporter en HTML…** écrit une page autonome à côté du fichier.
- **Designer Studio › Pixel Studio** (PNG) : crayon (B), gomme (E), ligne (L), remplissage (G) et pipette (I) ; le bouton droit efface ; palette et toute couleur avec transparence, dessin en miroir, grille de pixels, zoom (Ctrl+molette), annuler et rétablir. *Designer Studio : ouvrir une image dans Pixel Studio…* modifie l’image affichée.
  - **Calques et images** : la liste *Calques* à droite (cochez pour afficher ou masquer, double-cliquez pour renommer, + − ↑ ↓) ; sous le canevas, passez d'une image à l'autre, **+ Image** copie l'image courante, **Pelure d'oignon** affiche l'image précédente en transparence, **Lecture** au nombre d'i/s choisi, **Exporter la planche de sprites…** met toutes les images côte à côte dans un PNG. Calques et images sont enregistrés dans un fichier **.rypix** ; enregistrer une image à calques en PNG demande d'abord (*Enregistrer en .rypix* ou *Aplatir en PNG*). Jusqu'à 64 calques, 256 images et 12000×12000.
  - **Dessin et édition** : la case de taille de pinceau règle l'épaisseur du crayon et de la gomme ; avec une tablette, la pression l'affine. **Sélectionner** (M) trace un rectangle (un clic l'annule) ; **Déplacer** (V) fait glisser les pixels sélectionnés ou tout le calque. **Édition** regroupe Tout sélectionner (Ctrl+A), Désélectionner (Ctrl+Shift+A), Copier, Couper, Coller (les pixels collés arrivent sélectionnés, prêts à déplacer), Effacer les pixels, Retourner horizontalement / verticalement, Pivoter de 90° vers la droite (sélection ou canevas carré) et **Taille du canevas…** (l'image reste en haut à gauche ou centrée). Chaque calque a une **Opacité** et un mode de **Fusion** (Normal, Produit, Superposition, Incrustation, Addition, Obscurcir, Éclaircir). **Exporter en GIF…** écrit un GIF animé en boucle de toutes les images ; le GIF permet 255 couleurs par image, sans semi-transparence, et RYTE prévient quand des couleurs ont dû être fusionnées.
- **Ajouts du concepteur d'interface** : *Dégradé vers* (avec *Angle du dégradé*) donne au fond un dégradé linéaire, *Flou de l'ombre* une ombre douce ; les deux apparaissent dans l'aperçu et le HTML exporté.
- **Mise en page du concepteur d'interface** : Ctrl+clic (⌘+clic sur macOS) ou un glisser dans le vide sélectionne plusieurs éléments (Ctrl/Maj+clic dans la liste des calques aussi) ; ils se déplacent ensemble. **Aligner** les aligne (gauche, centres, droite, haut, milieu, bas ; un seul élément s'aligne sur l'écran) ou en répartit trois ou plus régulièrement ; **Disposer** les place en ligne, en colonne ou en grille avec l'espacement choisi. **Ancrage (horizontal / vertical)** indique ce qu'un élément garde quand la taille de l'écran change : sa marge gauche ou droite, sa position par rapport au centre ou les deux bords (étirer). Changer la taille de l'écran (y compris *Personnalisé…*) déplace les éléments ancrés ; le HTML exporté suit la fenêtre du navigateur dès qu'un élément est ancré, et **Exporter en QML…** (*Dev Studio : Exporter en QML…*) écrit un fichier Qt Quick avec les mêmes ancrages, dégradés et ombres, qui s'exécute avec `qml`. Faites glisser le carré en bas à droite d'un élément sélectionné pour le redimensionner (aligné sur la grille ; Alt redimensionne librement), et faites un clic droit sur le canevas pour Dupliquer, Supprimer, Au premier plan, À l'arrière-plan, Aligner et Disposer.
- **Chats IA par Studio** : le chat IA suit le Studio (son titre affiche *DEV STUDIO* ou *DESIGNER STUDIO*) et chaque Studio garde ses propres chats ; l'historique (🕘) liste ceux du Studio courant avec une recherche, *Renommer le chat…* et *Supprimer le chat*. Dans Dev Studio, l'IA voit l'interface ouverte et peut la modifier : elle montre les changements (éléments ajoutés, modifiés, supprimés) et ne les applique qu'avec votre accord (*Paramètres › IA › Autorisation : modifier des fichiers* sur *Tout autoriser* évite la question) ; le tout s'annule en une fois. Dans Designer Studio, l'IA voit la taille et les couleurs de l'image et donne des conseils ; elle ne dessine pas.
Les documents, tableurs, diapositives, modèles 3D, dessins CAO, sons, vidéos et scènes de jeu s’ouvrent dans leurs propres éditeurs (voir *Éditeurs* ci-dessous) ; avec *Paramètres › Bureautique, 3D et CAO › Modifier documents, feuilles, diapositives, 3D et CAO* désactivé, les documents, la 3D et les dessins s’ouvrent dans les visionneuses en lecture seule décrites sous *Flux, documents…*.

## Centre de récupération et .rypack

- Le **Centre de récupération** (*Fichier › Espace de travail : Centre de récupération*, ou le lien de Workspace Home) garde des **instantanés** de tout le projet. À l'ouverture d'un projet `.ryproj`, RYTE en enregistre un automatiquement (au plus une fois par heure ; *Paramètres › Workbench*) ; **Créer un point de contrôle…** en enregistre un sous le nom de votre choix, et les points de contrôle ne sont jamais supprimés automatiquement. Choisissez un instantané pour voir ce qui a été modifié, supprimé ou ajouté depuis ; double-cliquez sur un fichier pour voir les différences. **Restaurer les fichiers sélectionnés** ou **Restaurer tout le projet** enregistre d'abord l'état actuel en instantané, puis remet les fichiers ; les fichiers ajoutés ensuite ne sont jamais supprimés. **Vérifier l'intégrité** contrôle chaque fichier stocké. Les instantanés sont dans `.ryte/snapshots` au sein du projet (hors de Git), et chaque contenu n'est stocké qu'une fois.
- **.rypack** : *Fichier › Espace de travail : Exporter le projet en .rypack…* emballe le projet dans un seul fichier pour le déplacer ou le partager. La liste du contenu s'affiche d'abord ; les données Git, la sortie de compilation, les dossiers de dépendances, les liens, les instantanés et les fichiers qui ressemblent à des secrets (`.env`, clés, certificats) restent à l'écart. *Espace de travail : Importer un .rypack…* (ou ouvrir un .rypack) demande où le placer, indique les fichiers existants qui seraient remplacés, vérifie chaque chemin, taille et somme SHA-256 avant toute écriture et n'exécute rien ; le projet s'ouvre ensuite.
- **Modifications de l'IA et sauvegardes dans le Centre de récupération** : les fichiers que le chat IA a créés, modifiés ou supprimés dans ce projet apparaissent dans la même chronologie que les instantanés (marqués ✦) ; un double-clic montre l'avant et l'après, **Annuler la modification IA** remet le fichier (en demandant d'abord s'il a encore changé). **Sauvegarde › Sauvegarder…** copie les nouveaux instantanés dans un dossier de votre choix (un dossier synchronisé comme iCloud Drive, Dropbox ou OneDrive, un partage réseau ou un disque) ; ensuite chaque instantané automatique y est aussi copié. **Récupérer depuis la sauvegarde…** ramène des instantanés dans un projet après avoir vérifié le SHA-256 de chaque fichier.

## Log Center

- **Log Center** (*Fichier › Espace de travail : Log Center*, Ctrl+Alt+Shift+L) affiche ce que RYTE enregistre : commandes, studios et espaces de travail, compilations, enregistrements de fichiers, requêtes d'IA (jamais leur contenu), extensions, requêtes réseau, instantanés, messages Qt, mémoire et CPU, et plantages. Les événements arrivent en direct. **Pause** fige l'affichage, mais l'enregistrement continue. **Effacer** vide l'affichage ; les fichiers gardent tout. La liste des sessions ouvre les sessions précédentes et les archives.
- **Rechercher :** filtrez par niveau, catégorie, studio, projet et heure. Cherchez du texte ou une expression régulière (Ctrl+F), en respectant la casse ou non ; les correspondances sont surlignées. **Statistiques** compte les événements par niveau, catégorie, module et minute ; cliquez sur une barre pour filtrer. F2 ajoute un signet, F4 ouvre la source, et vous pouvez copier des événements en texte ou en JSON.
- **Détails :** les champs, les données structurées sous forme d'arbre, la pile d'appels (double-cliquez sur un cadre pour l'ouvrir) et les événements liés.
- **Journaux général et privé :** le journal général (activé) garde les mêmes événements en masquant votre nom d'utilisateur, les chemins, les adresses IP et e-mail, les noms de projet, les clés et les jetons. C'est celui à partager. Le journal privé complet (désactivé) garde tout. Seul votre compte peut le lire, et les parties anciennes sont archivées chiffrées avec une clé du trousseau du système. RYTE demande votre consentement avant de l'activer. **Comparer** affiche un événement dans les deux journaux. Les mots de passe et les clés ne sont jamais écrits, seulement leur longueur et leur forme.
- **Fichiers :** ils se trouvent dans le dossier des journaux (le bouton dossier, ou *Paramètres › Journalisation › Dossier des journaux*) : `full/general`, `full/private`, un fichier par catégorie et par projet, les rapports de plantage et les diagnostics. Les journaux changent de fichier selon la taille et le jour, les sessions terminées sont compressées, et les anciens journaux sont supprimés après la durée de conservation ou au-delà de la taille limite (*Paramètres › Journalisation*, appliqué aussitôt). **Exporter** enregistre ce que gardent les filtres en TXT, LOG, JSONL, JSON, CSV, HTML, ou en ZIP avec un rapport de diagnostic. RYTE n'envoie jamais les journaux nulle part ; un fichier à partager n'existe que si vous l'exportez.
- **Plantages :** un plantage laisse un rapport avec les derniers événements dans `crashes/`. Si RYTE s'est arrêté sans être quitté, le démarrage suivant note ce qui s'est passé en dernier. *⋯ › Rapports de plantage…* les ouvre.
- **Commandes :** `COMMAND.LOG.OPEN`, `COMMAND.LOG.SEARCH "texte" regex=true`, `COMMAND.LOG.FILTER WARNING`, `COMMAND.LOG.EXPORT log.html`, `COMMAND.LOG.SESSION.LIST`, `COMMAND.LOG.CRASH.OPEN` et d'autres ; `COMMAND.LOG.HELP` les liste toutes. Les extensions écrivent avec `ryte.log`.

## Flux, documents, 3D, dessins, son et Android

- **Studios** : **Ctrl+Alt+1 / 2 / 3** passent à Code, Dev et Designer ; *Studio : Ouvrir le Dev (Designer) Studio dans une nouvelle fenêtre* ouvre ce Studio à côté. Images, polices, sons, vidéos, modèles 3D et dessins s'ouvrent dans le Designer Studio, interfaces et flux dans le Dev Studio (*Paramètres › Workbench › Le Studio suit le fichier*). Cliquez sur le studio où vous êtes déjà pour ouvrir sa page d'accueil : ses boutons **Nouveau …** créent un fichier tout de suite (dans le dossier ouvert, ou Documents) — *Nouvelle scène de jeu*, *Nouveau dessin vectoriel (SVG)*, *Nouveau design d'interface*, *Nouveau pixel art*, etc.
- **Conteneurs et écrans du concepteur d'interface** : *Disposer › Grouper dans un conteneur en ligne / en colonne / à retour à la ligne* place les éléments sélectionnés dans une boîte qui les dispose dans l'ordre (*Disposition des enfants*, *Espacement*, *Marge intérieure*) ; déplacer la boîte déplace son contenu, et les conteneurs s'imbriquent. *Au clic, aller à* relie un élément à un autre `.ryui` du même dossier : l'aperçu et le HTML exporté ouvrent cet écran, React appelle `onNavigate(screen)`, QML émet `navigate(screen)`. **Exporter en React…** écrit un composant fonction `.jsx`.
- **Outils de Pixel Studio** : **Pinceau** (P) peint des traits doux et lissés ; **Lasso** (Q) sélectionne n'importe quelle forme ; **Baguette** (W) sélectionne une zone d'une couleur selon la *Tolérance* (sans *Contigu* : cette couleur partout) ; Maj ajoute à la sélection, *Édition › Inverser la sélection* l'inverse. *Édition › Transformer…* (Ctrl+T) met à l'échelle et fait pivoter la sélection à tout angle (net ou lissé), *Ajuster les couleurs…* change luminosité, contraste et saturation avec aperçu ; aussi *Inverser les couleurs*, *Niveaux de gris* et *Flouter…*. *Charger une palette…* lit les palettes GIMP `.gpl`, JASC `.pal` et `.hex`. Les GIF animés s'ouvrent avec toutes leurs images et s'enregistrent à nouveau en GIF.
- **Flux** (*Dev Studio : Nouveau flux*, `.ryflow`) : un programme dessiné en étapes — Afficher, Définir une variable, Si, Tant que, Fin — reliées en faisant glisser les points d'une étape vers la suivante. Les expressions sont en Python (`x + 1`, `'Salut ' + name`, `x % 2 == 0`, `len()`, `round()`…). **Exécuter** (F5), **Étape** (F10), **Point d'arrêt** (F9) et **Arrêter** l'exécutent ici ; l'onglet Exécuter montre ce qui a été affiché et chaque variable, et l'étape en cours est surlignée. **Blocs** montre le même programme en blocs imbriqués (si / alors / sinon, tant que) ; **Exporter en Python…** écrit un script qui affiche la même chose.
- **Shaders** (*Dev Studio : Nouveau shader*, `.ryshader`) : composez un fragment shader avec des nœuds — `uv`, `time`, `float`, `color`, des maths (`mix`, `add`, `mul`, `sin`, `fract`, `length`) et un `output` — en reliant la sortie d’un nœud à l’entrée d’un autre. Le graphe devient du GLSL et s’exécute en direct sur un quad pendant l’édition ; **Copier le GLSL** et **Exporter…** écrivent le fichier `.frag`.
- **Documents** (lecture seule) : **.docx**, **.hwpx** et **.hwp** (HWP 5, hors documents protégés ou de distribution) affichent texte, titres, gras / italique, listes et tableaux ; **.xlsx** chaque feuille en tableau ; **.pptx** le texte de chaque diapositive. **Exporter…** enregistre en Markdown, HTML ou CSV. Images, mise en page et design des diapositives ne sont pas affichés.
- **Modèles 3D** : **.obj**, **.stl** et **.ply** s'ouvrent dans une visionneuse : glissez pour tourner, molette pour zoomer, double-clic pour réinitialiser ; **Fil de fer** et **Exporter en PNG…**. Seule la forme est lue.
- **Dessins CAO** : **.dxf** (DXF texte) affiche lignes, cercles, arcs, polylignes, ellipses, points et texte dans les couleurs de calque ; glissez pour déplacer, molette pour zoomer vers la souris, cochez les calques, **Exporter…** en SVG ou PNG. Hachures, cotes et blocs sont signalés comme non dessinés.
- **Son et vidéo** : *Designer Studio : Afficher la forme d'onde* dessine un son ; faites glisser dessus puis **Extraire la sélection…** enregistre ce passage. *Designer Studio : Couper un son ou une vidéo…* coupe exactement n'importe quel son ou vidéo. Tous les formats (WAV, MP3, M4A, FLAC, OGG, Opus, MP4, MOV…) sont lus et écrits dans RYTE : rien à installer.
- **Android** (*Android : Appareils et Logcat*) : les appareils et émulateurs vus par adb, un logcat en direct avec niveau minimum et filtre de texte, **Installer un APK…** et **Capture d'écran** (enregistrée dans Images puis ouverte). Il faut adb des platform-tools du SDK Android.
- **Outils APK** (apktool) : clic droit sur un `.apk` › **Décoder l'APK (apktool)** le décompresse à côté (manifeste, ressources, smali) ; clic droit sur le dossier décodé › **Construire l'APK (apktool)** produit `dist/<nom>-unsigned.apk` et, si les build-tools du SDK Android (zipalign, apksigner) et `~/.android/debug.keystore` sont présents, l'aligne et le signe avec la clé de débogage en `dist/<nom>.apk`. Même chose avec *Android : Décoder l'APK (apktool)…* et *Android : Construire l'APK depuis le dossier décodé (apktool)…*. apktool vient d'apktool.org (`brew install apktool`).

## Éditeurs : documents, feuilles, diapositives, 3D, CAO, son, vidéo et jeux

Nouveaux fichiers : *Designer Studio : nouveau document… / nouveau classeur… / nouvelle présentation… / nouveau dessin CAO… / nouvelle scène 3D… / nouveau projet vidéo…* et *Dev Studio : nouvelle scène de jeu…*. Tous les éditeurs ont annuler et rétablir, et enregistrent avec Ctrl+S.
- **Documents** (.docx ; ouvre aussi .doc, .hwp, .hwpx, .odt, .rtf, .html, .md et .txt) : styles de paragraphe (Titre, Titre 1–6, Citation, Code), police et taille, gras, italique, souligné, barré, indice et exposant, couleur du texte et surlignage, alignement, interligne et espacement des paragraphes, listes à puces et numérotées, retrait, tableaux (lignes, colonnes, fusionner et scinder des cellules), images, liens, sauts de page, caractères spéciaux, rechercher et remplacer, nombre de mots. Enregistre en .docx et exporte en PDF, ODT, HTML, Markdown et texte. Les formats que RYTE ne sait pas écrire (.doc, .hwp, .hwpx, .rtf) demandent un nouveau fichier à l’enregistrement.
- **Tableurs** (.xlsx, .xlsm ; ouvre aussi .xls) : formules avec environ 140 fonctions (SUM, IF, VLOOKUP, XLOOKUP, SUMIFS, COUNTIFS, TEXT, dates, texte et statistiques), barre de formule avec zone de nom, formats de nombre, polices, couleurs, bordures, alignement, renvoi à la ligne, cellules fusionnées, largeur des colonnes, recopie vers le bas / à droite et séries, somme automatique, insertion et suppression de lignes et colonnes (les formules suivent), tri, filtre, rechercher et remplacer, graphiques (colonnes, courbes, secteurs, barres ; enregistrés en PNG) et plusieurs feuilles. Copier-coller décale les références relatives. Enregistre en .xlsx, CSV, TSV et HTML.
- **Présentations** (.pptx ; .ppt ouvre son texte) : diapositives avec dispositions et thèmes, zones de texte, formes et images ; glisser, redimensionner avec magnétisme, double-clic pour modifier le texte ; notes du présentateur ; **Présenter** (F5 depuis le début, Maj+F5 depuis cette diapositive) avec transitions fondu, poussée et balayage ; export PDF, images PNG de chaque diapositive et plan Markdown.
- **3D** (.glb, .gltf, .obj, .stl, .ply, .fbx et .ryscene3d) : objets avec position, rotation, échelle et couleur ; glisser pour tourner, clic droit glissé pour déplacer la vue, molette pour zoomer ; **G / R / S** déplacent, font pivoter et mettent à l’échelle la sélection en glissant, **X / Y / Z** verrouillent un axe, F ajuste ; primitives (cube, sphère, cylindre, cône, tore, plan) ; importer des modèles ; outils de maillage (fusionner, inverser les normales, origine au centre, poser au sol, appliquer la transformation). Enregistre en GLB, glTF, OBJ (avec MTL), STL, PLY et .ryscene3d ; le FBX est en lecture seule.
- **CAO** (.dxf ; .dwg via le gratuit ODA File Converter ou LibreDWG, réglé dans *Paramètres › Bureautique, 3D et CAO › Convertisseur DWG*) : dessiner lignes, polylignes, rectangles, cercles, arcs, texte et points ; accrochage à la grille et aux extrémités, milieux et centres, ortho (F8), points saisis (`x,y` ou `@dx,dy`), mesure ; sélection par clic ou cadre et glisser pour déplacer (Ctrl copie) ; déplacer, copier, pivoter, mettre à l’échelle, miroir et réseau rectangulaire ; calques (affichage, couleur, courant). Exporte en DXF R12, DWG, SVG, PNG et PDF.
- **Éditeur audio** (WAV, MP3, M4A/AAC, FLAC, OGG Vorbis, Opus, WMA, WavPack et le son des vidéos, tous lus dans RYTE ; *Paramètres › Audio et vidéo › Ouvrir le son dans l’éditeur audio*) : vues forme d’onde et spectrale, zoom, sélections et marqueurs, enregistrement au micro, couper, copier, coller, coller en mixant, silence et rognage ; effets avec aperçu : amplifier, normaliser (crête ou RMS), fondus, inverser le temps, inverser la phase, supprimer le décalage DC, vitesse, étirement temporel et changement de hauteur qui gardent l’autre, égaliseur paramétrique, compresseur, limiteur dur, noise gate, réduction du bruit (capturez d’abord une empreinte du bruit), réverbération, écho, panoramique, largeur stéréo, mono, permuter les canaux et conversion de fréquence d’échantillonnage ; générateurs de tonalités et de bruit ; statistiques avec sonie LUFS et analyse de fréquence. Enregistre en WAV, MP3, M4A (AAC) et FLAC ; un format qu’il ne sait pas écrire (Opus, WMA…) est enregistré dans un nouveau fichier.
- **Éditeur vidéo** (.ryvideo ; *Designer Studio : modifier cette vidéo dans l’éditeur vidéo* en démarre un depuis une vidéo) : pistes vidéo et audio, clips de la liste des médias, déplacer, rogner, scinder (S), combler les vides, magnétisme, couper le son et masquer des pistes, titres et fonds de couleur, fondus, luminosité, contraste, saturation, vitesse, volume et transitions ; aperçu des images et aperçu rapide depuis la tête de lecture ; export MP4 (H.264 avec son AAC), GIF animé, PNG d’une image, ou le son seul (WAV, MP3, M4A, FLAC).
- **Pixel Studio › Photo** : flou, masque flou, bruit, médiane, estampage, contours, pixellisation, vignettage, flou de mouvement et peinture à l’huile ; niveaux, courbes, teinte / saturation, balance des couleurs, exposition, vibrance, température / teinte, seuil, postérisation, sépia et niveaux automatiques ; dégradés, correction, texte, taille d’image et recadrage sur la sélection. Images jusqu’à 12000×12000.

**Compatibilité multimédia.** Les éditeurs utilisent le module FFmpeg de Qt lorsqu’il est disponible. Avec un moteur Qt uniquement natif, `ffmpeg` et `ffprobe` doivent être dans le PATH pour l’exportation, les métadonnées et la lecture des images vidéo (macOS vérifie aussi Homebrew). L’édition WAV et l’exportation GIF/PNG sont intégrées. La solution de secours lit la vidéo par une connexion locale à tampon limité et utilise de l’espace disque temporaire pour le son des vidéos exportées. Une annulation ou une erreur d’encodage préserve le fichier de destination existant.

- **Éditeur vectoriel** (SVG) : clic droit sur un `.svg` › **Modifier dans l'éditeur vectoriel**, *Designer Studio : Modifier le SVG dans l'éditeur vectoriel…* ou *Designer Studio : Nouveau dessin vectoriel…*. **Sélection** (V) d'une forme, puis glissez-la, ses nœuds (carrés) ou poignées de courbe (ronds) ; Suppr efface le nœud choisi, ou la forme si aucun nœud n'est choisi. **Plume** (P) : clic pour un angle, glisser pour une courbe lisse, clic sur le premier nœud pour fermer, Entrée ou double-clic termine. **Remplissage…**, **Sans remplissage**, **Contour…** et l'épaisseur stylent la sélection ; la molette zoome, le bouton du milieu déplace, et tout changement s'annule. Rectangles, cercles, ellipses, lignes et polygones deviennent des chemins quand on les modifie ; groupes et transformations, dégradés, texte et styles restent tels quels. L'IA et les extensions le modifient aussi (kind `vector`). Maj+clic ajoute des formes : faites-en glisser une pour toutes les déplacer, **Combiner** (*Unir*, *Soustraire l'avant de l'arrière*, *Garder l'intersection* ; les courbes deviennent de nombreux petits segments) ou **Align** (aligner ; une seule s'aligne sur la page). Les formes dans des `<svg>` imbriqués se modifient sur place. **Texte** (T) place un texte d'un clic ; faites-le glisser pour le déplacer, double-cliquez (ou cliquez avec l'outil Texte) pour changer les mots. **Layers** (calques), à droite, liste les formes depuis le haut : choisissez-en une, avancez-la, reculez-la ou masquez-la.
- **Scènes de jeu** (Dev Studio, `.ryscene`) : le moteur de jeu 2D propre à RYTE. Placez des objets (formes, sprites, texte) et donnez-leur des composants : un corps avec gravité, un collisionneur, une caméra, ou *fixe à l’écran* pour un HUD. Ajoutez des comportements tout faits (joueur de plateforme ou vue de dessus, rotation, déplacement, suivre, traverser l’écran, détruire hors écran, clignoter, générateur, à ramasser, dégâts), écrivez des événements sans code — au *démarrage*, *à chaque image*, *touche pressée / maintenue*, *collision avec une étiquette*, *clic* ou *toutes les N secondes*, éventuellement *seulement si* une expression est vraie, faire *définir / ajouter à une variable, déplacer, déplacer vers, définir la vitesse, impulsion, pivoter, générer depuis un modèle, détruire, jouer un son, définir le texte, afficher, masquer, changer de scène, recommencer* — ou écrivez du JavaScript par objet (`onStart`, `onUpdate`, `onCollide`, `onKey`, `onClick`). **Jouer** (F5) le lance dans RYTE, Échap l’arrête ; **Exporter le jeu…** crée une page HTML5 avec le jeu, le moteur et toutes les ressources, un dossier d'application web (PWA) que les joueurs peuvent installer et utiliser hors ligne une fois sur un serveur HTTPS, ou un zip pour itch.io ; il vérifie d'abord qu'aucune ressource ne manque. Une planche de sprites peut contenir des animations nommées (*Animations* : `idle 0-3, run 4-9@12, jump 10-12 once`) ; *Animation de départ* choisit la première et l'action *Jouer l'animation* change de clip. Une **Carte de tuiles** dessine un niveau à partir de lignes de caractères (les murs `#` bloquent ; une couleur par caractère), les **Particules** font du feu, de la fumée ou des étincelles (*Salve de particules* en lance beaucoup d'un coup), et *Jouer la musique*, *Arrêter la musique* et *Régler le volume de la musique* gèrent une musique de fond en boucle. *Animer une valeur (tween)* déplace, agrandit, tourne ou estompe un objet en douceur pendant les secondes données, avec une courbe (ease in / out, rebond, back). *Secouer l’écran* secoue la caméra, *Régler la vitesse du jeu* donne un ralenti ou une pause (0), et *Enregistrer la partie* / *Charger la partie enregistrée* gardent les variables d’une exécution à l’autre (dans les données de RYTE ; dans un jeu exporté, dans le stockage du navigateur). Les expressions peuvent appeler `random(a, b)`, `randint(a, b)`, `min`, `max`, `abs`, `floor`, `ceil`, `round`, `sqrt`, `clamp(v, a, b)`, `sin` et `cos` (degrés), `atan2(y, x)`, `distance(x1, y1, x2, y2)` et `count("étiquette")`.
- **Déboguer un jeu** : pendant la partie, **Pause** (F6) et **Image suivante** (F10, 1/60 s) l'arrêtent. Choisissez un événement et appuyez sur **● Point d'arrêt** pour mettre le jeu en pause quand cet événement s'exécute (aussi en cours de partie) ; les événements exécutés à la dernière image sont surlignés et l'onglet **Espions** montre les variables, la position et la vitesse de l'objet choisi. Le chat IA peut lire le jeu en cours (temps, variables, positions, événements exécutés) et le mettre en pause ou l'avancer image par image. *Paramètres › IA › Autorisation : modifier les éditeurs du Studio* (aussi dans ⋯ › Autorisations du chat) fixe ce que l'IA peut faire à une scène de jeu, une maquette d'interface ou un autre éditeur du Studio ouvert : *Lecture seule*, *Demander à chaque fois* ou *Tout autoriser* ; chaque modification est inscrite dans le Centre des journaux (catégorie AI).
- **Peindre une carte de tuiles** : *Ajouter › Carte de tuiles (niveau)* place un niveau ; sélectionnez-le et ouvrez l'onglet **Tuiles**. Choisissez une tuile, activez **Peindre les tuiles** et cliquez ou faites glisser dans la scène : **Pinceau** peint tuile par tuile, **Remplissage** remplit la zone contiguë de la même tuile, **Effacer** les retire ; un trait est une étape d'annulation, et le glisser droit déplace toujours la vue. **+ Tuile de couleur…** ajoute une tuile colorée, **Solide (bloque)** fait arrêter les corps par la tuile choisie. Avec une *Image du jeu de tuiles* dans Propriétés, **Découper en … tuiles** la découpe selon la taille des tuiles, et chacune peut être peinte.
- **Animateur (états d'animation)** : un sprite avec des *Animations* peut changer de clip tout seul depuis l'onglet **Animateur** : chaque ligne indique *From* (ou *Tous*), *To* et *When* (une condition comme `speed > 10`, `!grounded` ou `hurt == 1` ; vide, elle attend la fin d'un clip joué une fois). Les lignes sont vérifiées de haut en bas à chaque image et la première qui correspond l'emporte. Le schéma montre les états et les flèches, et pendant la partie il met en évidence l'animation en cours.
- **Lumières, parallaxe, chemins, images clés et ressources** : *Scène › Réglages de la scène…* propose *Obscurité pour les lumières* ; les objets dotés d'un composant **Lumière** éclairent alors l'obscurité autour d'eux (couleur, rayon, luminosité), dans RYTE comme dans les jeux exportés. *Parallaxe* dans les propriétés déplace un objet plus lentement que la caméra (0 reste à l'écran, 0,5 à mi-vitesse) et *Répéter horizontalement* sur un sprite crée un fond infini. Le comportement **Trouver un chemin vers** rejoint un objet nommé en contournant les tuiles solides d'une carte ; les scripts peuvent appeler `game.findPath(x1, y1, x2, y2)`. *Scène › Verrouiller des calques…* empêche de sélectionner ou de faire glisser dans la scène les objets de ces calques (la liste les sélectionne toujours). L'onglet **Chronologie** pose des clés sur la position, la rotation, la taille et le fondu : cliquez sur la bande pour choisir un instant, déplacez ou modifiez l'objet, puis *Clé sur les valeurs actuelles* ; *Longueur* et *Boucle* règlent la lecture. L'onglet **Ressources** montre les images et sons de la scène : faites glisser une image sur la scène pour la placer, double-cliquez pour la donner au sprite sélectionné.
- **Programme de bureau** : *Exporter le jeu… › Programme de bureau* crée un programme qui lance le jeu dans sa propre fenêtre (F11 plein écran) — un `.app` sur macOS, ailleurs un dossier avec le programme et un dossier `game`. Si `macdeployqt` ou `windeployqt` est trouvé, les bibliothèques Qt sont copiées pour qu'il fonctionne sur d'autres ordinateurs ; sinon (et sous Linux), Qt 6 doit être installé.
- **Conceptions d’UI en applications** : *Dev Studio : lancer l’app* ouvre le `.ryui` dans une vraie fenêtre. *Dev Studio : réglages de la fenêtre de l’app…* choisit une fenêtre sans cadre, une barre de titre propre, la couleur et l’épaisseur de la bordure, les coins arrondis, le redimensionnement, le premier plan et l’opacité ; *Modifier le script de l’app…* et *Modifier le script de clic de la sélection…* ajoutent du JavaScript (`app.text`, `app.setText`, `app.value`, `app.show` / `hide`, `app.navigate`, `app.message`, `app.setTitle`, `app.close`, `app.vars`).

## Fenêtres, projets et lanceur

- **Nouvelle fenêtre** : *Fichier › Nouvelle fenêtre* (**Ctrl+Shift+N**) ou, sur macOS, clic droit sur RYTE dans le Dock › **Nouvelle fenêtre**. Chaque fenêtre est indépendante et s’ouvre sur la page d’accueil, où **Nouveau projet…** demande un emplacement et un nom puis ouvre le nouveau dossier.
- **Mode fichier unique** : ouvrir un fichier seul (double-clic, *Ouvrir avec › RYTE*, `ryte --gui file.html`) sans dossier ouvert fait de la fenêtre un *Projet non défini* : seul ce fichier y est modifié, et ouvrir, déposer ou ouvrir rapidement autre chose est refusé, avec le choix de quitter le mode ou d’ouvrir dans une nouvelle fenêtre. *Fichier › Quitter le mode fichier unique* y met fin ; *Paramètres › Workbench › Mode fichier unique* le désactive.
- **Assistant de configuration** : au tout premier démarrage, RYTE demande la langue, le thème, la police et la taille de l’éditeur et les raccourcis clavier (VS Code, JetBrains ou Sublime Text). *Aide › Assistant de configuration…* le relance.
- **Lanceur** (le bouton ⚡ à côté de la zone de recherche, **Ctrl+Alt+Shift+T**) : une seule recherche parmi tous les réglages, thèmes, le Studio de thèmes, les commandes et les éditeurs ouverts ; le reste devient une recherche Google. La recherche dans le texte des fichiers du projet reste **Ctrl+Shift+F**.

## Vérification des ressources et aperçu des shaders

- À l’ouverture du dossier, ses images et sons sont vérifiés (*Affichage › Ressources : vérifier tailles et résolutions* le refait) : fichiers au-delà de la taille recommandée pour le mobile et le web, images de plus de 2048 pixels de côté et, dans les projets Unity, Godot ou Unreal et les dossiers textures / sprites, textures dont les côtés ne sont pas une puissance de deux. Ils apparaissent dans Problèmes avec un bouton **Compresser** : les images sont réduites (en puissances de deux si c’était signalé) et réencodées ; les sons sont réencodés dans RYTE (WAV en 16 bits 44,1 kHz, MP3 et M4A à 128 kbit/s). L’original est conservé dans le dossier de données de RYTE (asset-backups). Les limites sont dans *Paramètres › Ressources*.
- **Aperçu des shaders** : ▶ sur un fichier .frag, .glsl, .hlsl, .fx ou .shader Unity (ou *Affichage › Shader : ouvrir l’aperçu en direct*) le dessine à côté de l’éditeur et le redessine pendant la frappe. Choisissez sphère, cube ou sprite, une texture damier, UV ou alpha (ou votre image), une lumière d’aperçu, la rotation et le fond ; les erreurs de compilation s’affichent par-dessus. GLSL, `mainImage` de Shadertoy, HLSL et programmes de fragments ShaderLab fonctionnent : HLSL et ShaderLab sont traduits en GLSL, avec les valeurs par défaut des Properties, `_Time` et la texture reliés. Les fichiers include du moteur (fonctions UnityCG, etc.) ne sont pas disponibles et toutes les textures utilisent celle de l’aperçu.

# Workbench et disposition

La fenêtre est composée de panneaux arrondis :

- **Barre d’activité** (à gauche) : Explorateur, Recherche, Contrôle de code source, Projet, Exécuter et déboguer, et en bas le Theme Studio et les Paramètres. Cliquez à nouveau sur l’icône active pour masquer la barre latérale.
- **Outils de développement** (le bouton `</>` à gauche du champ de recherche, en haut) : un menu avec *Encoder / décoder* (Base64, URL, hex, JWT…), Jupyter, le profileur, la couverture, le client de base de données, Docker, les dev containers, le développement distant, la collaboration, l’émulateur de rétro-ingénierie et l’analyseur de paquets.
- **Kits de développement** (les sept boutons à droite de `</>`) : atelier API, carte du code, test de charge, éditeur de traductions, tâches planifiées, dépendances et enregistrement de l'écran. Chacun est aussi une commande de la palette de commandes.
- **Barre latérale principale** : la vue choisie dans la barre d’activité.
- **Zone d’édition** : les onglets des fichiers ouverts. Fractionnez-la avec Ctrl+\ pour voir des fichiers côte à côte ; chaque partie est un *groupe d’éditeurs*. Faites glisser un onglet ou des fichiers vers le bord gauche, droit, haut ou bas d’un éditeur pour le fractionner de ce côté.
- **Barre latérale secondaire** : le plan du fichier actuel.
- **Panneau** : Terminal, Sortie, Problèmes, Références et Console de débogage.
- **Barre d’état** : branche Git, problèmes, position du curseur, retrait, encodage, langage, interpréteur Python, état du serveur de langage et thème. Cliquez sur un élément pour agir.

## Boutons de disposition

Les quatre boutons en haut à droite affichent ou masquent la barre latérale principale (Ctrl+B), le panneau (Ctrl+J) et la barre latérale secondaire (Ctrl+Alt+B). Le premier ouvre **Personnaliser la disposition** : afficher ou masquer chaque partie, barre latérale à gauche ou à droite, panneau en bas, à gauche ou à droite, mode Zen (Ctrl+K Z) et plein écran (F11).

## Onglets

Glissez les onglets pour les réorganiser ; sortis de la barre et déposés sur un autre groupe ils y sont déplacés, déposés sur le bord d’un éditeur ils le fractionnent. Clic droit : Fermer, Fermer les autres, Fractionner à droite, Copier le chemin et Révéler dans l’explorateur. Un point (●) signale des modifications non enregistrées. Ctrl+PgDown et Ctrl+PgUp changent d’onglet ; Ctrl+W en ferme un.

S’il y a plus d’onglets que de place, la barre défile (molette ou flèches) et les onglets gardent leur titre complet ; les bords s’estompent là où d’autres onglets sont cachés, et ▾ à droite liste tous les éditeurs ouverts. *Espace de travail › Largeur des onglets › Réduire si l’espace manque* les rétrécit d’abord.

Ctrl+K Ctrl+W ferme tous les éditeurs et Ctrl+K U ferme ceux qui sont enregistrés. **Ctrl+Shift+T** rouvre le dernier éditeur fermé. **Ctrl+R** (Ouvrir les éléments récents) liste les dossiers et fichiers récents ; Fichier › Nouvelle fenêtre (Ctrl+Shift+N) ouvre une autre fenêtre.

## Emplacements récents, onglets de notes et modifications non enregistrées

- **Ctrl+Tab** (Contrôle+Tab sur macOS) affiche les derniers endroits modifiés avec un aperçu du code. Gardez Ctrl enfoncé et appuyez sur Tab pour descendre (Maj+Tab pour monter) ; relâchez pour y aller.
- Les **onglets de notes** (Fichier › Nouvel onglet de notes…) sont des notes que RYTE garde pour vous sans fichier. Choisissez un langage pour la coloration ; elles reviennent après un redémarrage. *Ouvrir un onglet de notes…* les liste et *Supprimer l’onglet de notes* en efface un.
- **Hot exit** : RYTE se ferme sans demander pour les modifications non enregistrées et les restaure au prochain démarrage, fichiers sans titre compris (*Fichiers › Hot Exit*).
- **Glisser-déposer** : déposez des fichiers sur un éditeur pour les ouvrir, sur un bord pour les ouvrir dans un nouveau fractionnement. Avec **Maj** enfoncée, leurs chemins (relatifs au fichier) sont insérés à cet endroit ; déposés sur le terminal, leurs chemins sont saisis entre guillemets.

## Palette de commandes et ouverture rapide

- **Ctrl+P** — trouver un fichier par son nom. Tapez `:` suivi d’un nombre pour aller à une ligne.
- **Ctrl+Shift+P** — exécuter n’importe quelle commande.
- **Ctrl+Shift+O** — aller à un symbole (fonction, classe…) du fichier actuel.
- **Ctrl+G** — aller à une ligne.
- Le coréen se cherche avec les seules consonnes initiales : `ㅍㅇㅇㄱ` trouve *파일 열기* (palette de commandes, ouverture rapide et paramètres).
- Pendant l’enregistrement d’un raccourci, et dans la palette de commandes quand l’interface n’est pas en coréen, la méthode de saisie passe en anglais puis revient (*Workbench › Passer en saisie anglaise*).

La zone de recherche en haut de la fenêtre (*centre de commandes*) ouvre aussi l’ouverture rapide.

## Console de commandes : tout au clavier

- **Ctrl+Alt+;** ouvre la console de commandes (*Affichage › Console de commandes*), même par-dessus une boîte de dialogue ouverte. Tapez `COMMAND.HELP` pour les groupes de commandes, `COMMAND.SEARCH "save all"` pour en trouver une, **Tab** pour compléter noms et arguments, **↑ ↓** pour l'historique.
- Chaque commande de menu a un nom : *Fichier › Tout enregistrer* est `COMMAND.FILE.SAVE_ALL`, *Git: Pull* est `COMMAND.GIT.PULL`. Les noms ignorent la casse, et la fin d'un nom suffit quand elle est unique (`COMMAND.SAVE_ALL`). Les arguments prennent des guillemets pour les espaces et la forme `nom=valeur`.
- **Ctrl+Shift+Alt+;** (ou `COMMAND.GUI.INSPECT`) met un numéro sur tout ce qui est utilisable à l'écran. Ensuite `COMMAND.CLICK 12`, `COMMAND.INPUT 23 "texte"`, `COMMAND.SETVALUE 31 75`, `COMMAND.TOGGLE 42`, `COMMAND.FOCUS 5` et `COMMAND.INSPECT 15` agissent dessus. Si l'écran a changé, le numéro refuse au lieu de toucher autre chose.
- Les boutons des boîtes de dialogue se désignent par leur rôle, pas par leur texte : `COMMAND.CLICK.OK`, `COMMAND.CLICK.CANCEL`, `COMMAND.CLICK.YES`. `COMMAND.GUICLOSE.CURRENT` ferme la boîte de dialogue ou la fenêtre surgissante au premier plan comme Annuler.
- `COMMAND.CURSOR.MOVE`, `COMMAND.CURSOR.CLICK`, `COMMAND.CURSOR.DRAG` et `COMMAND.CURSOR.SCROLL` déplacent un pointeur à part, à l'intérieur des fenêtres de RYTE (jamais ailleurs à l'écran), pour les canevas et les vues. `COMMAND.INPUT.TEXT` et `COMMAND.INPUT.KEY CTRL+S` tapent du texte et appuient sur des touches.
- Plusieurs lignes entre `COMMAND.BEGIN` et `COMMAND.END`, ou collées d'un coup, s'exécutent comme une macro, une étape à la fois (**Échap** arrête). `COMMAND.MACRO.RECORD nom` note ce que vous exécutez, menus et raccourcis compris ; `MACRO.RUN`, `MACRO.PREVIEW`, `MACRO.DEBUG` et `MACRO.EDIT` s'en servent. Les macros connaissent `SET`, `$variables`, `REPEAT`, `IF`, `FUNCTION`/`CALL`, `WAIT` et `ON.ERROR CONTINUE`.
- `COMMAND.ALIAS`, `COMMAND.FAVORITE` et `COMMAND.HISTORY` gardent vos noms courts et vos lignes. *Aide › Aide des commandes* parcourt toutes les commandes, et `COMMAND.HELP.EXPORT fichier.md` écrit toute la référence. `COMMAND.SYSTEM.COVERAGE` indique ce que les commandes atteignent.
- Les commandes de menu s'exécutent exactement comme depuis le menu, avec les mêmes questions et le même Annuler. Le texte tapé et les valeurs des réglages ne vont ni dans l'historique enregistré ni dans le journal.

# Explorateur

- Cliquez sur un dossier pour l’ouvrir — sa flèche pivote vers le bas — et cliquez à nouveau pour le fermer.
- Un clic ouvre un fichier (ou un double-clic, voir *Explorateur › Ouvrir d’un simple clic*).
- Clic droit : Nouveau fichier, Nouveau dossier, Renommer, Mettre à la corbeille, Copier le chemin, Copier le chemin relatif, Afficher dans l’Explorateur de fichiers/Finder et Ouvrir dans le terminal.
- Glissez fichiers et dossiers pour les déplacer (avec une confirmation désactivable).
- Les noms de fichiers indiquent leur état comme dans VS Code : **rouge** si le fichier contient des erreurs, **jaune** s'il contient des avertissements, sinon la couleur Git. Un badge après le nom affiche le nombre de problèmes et la lettre Git — **M** modifié, **U** non suivi, **A** ajouté, **D** supprimé, **R** renommé, **!** conflit (par ex. `2, M`). Les dossiers reçoivent un point et la couleur de leur contenu. Les éditeurs ouverts et les onglets utilisent les mêmes couleurs (*Explorateur › Badges de décoration*, *Problèmes › Problèmes sur les noms de fichiers*, *Espace de travail › Couleurs / Badges de décoration des onglets*).
- Fichiers cachés, noms exclus (*Fichiers › Exclure*, caractères génériques acceptés), tri, icônes, retrait et espacement : Paramètres › Explorateur.

- **ÉDITEURS OUVERTS** (au-dessus du dossier) liste les fichiers ouverts par groupe d'éditeurs ; ● marque ceux non enregistrés et × les ferme.
- **CHRONOLOGIE** (sous le dossier) affiche l'historique local et les commits Git du fichier actif. Cliquez sur une entrée pour la comparer au fichier actuel ; clic droit pour la restaurer.
- Clic droit sur un fichier › **Sélectionner pour comparer**, puis clic droit sur un autre › **Comparer avec '…'** pour les ouvrir dans l'éditeur de différences.

**Espaces de travail multi-racines** : *Fichier › Ajouter un dossier à l'espace de travail…* met plusieurs dossiers dans une fenêtre (ou ouvrez plusieurs dossiers à la fois, ou un fichier `.code-workspace` de VS Code avec *Ouvrir l'espace de travail à partir d'un fichier…*). Chaque dossier a son arbre avec un en-tête ; clic droit sur l'en-tête pour ajouter ou supprimer des dossiers, rechercher dans le dossier ou ouvrir un terminal. *Enregistrer l'espace de travail sous…* écrit un fichier `.code-workspace` ; la recherche, l'ouverture rapide et l'éditeur de recherche couvrent tous les dossiers.
- **Tout développer et captures** : le bouton ⌄ (ou *Explorateur : développer tous les dossiers*) ouvre tous les dossiers sauf ceux de *Garder fermés avec « tout développer »* (`node_modules`, `.git`, `build`… par défaut ; clic droit sur un dossier › *Exclure de « tout développer »*). Clic droit › *Masquer en mode capture* marque les fichiers et dossiers que *Affichage : basculer le mode capture* masque (estompés quand le mode est désactivé). Le bouton image ouvre *Capture de l’arborescence* : décochez des entrées, développez ou réduisez des dossiers, regardez l’aperçu, puis copiez-le ou enregistrez-le en PNG.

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

## Sélections, lignes et crochets

- **Développer / Réduire la sélection** (Shift+Alt+Right / Left) étend la sélection au mot, à la chaîne, aux crochets, à la ligne et au bloc. **Sélectionner la ligne** : Ctrl+L.
- **Copier la ligne au-dessus / en dessous** (Shift+Alt+Up / Down), **Insérer une ligne en dessous / au-dessus** (Ctrl+Enter / Ctrl+Shift+Enter), **Joindre les lignes**, **Dupliquer la sélection**.
- Édition › **Lignes** : trier par ordre croissant ou décroissant, inverser, supprimer les doublons, supprimer les espaces de fin, convertir la mise en retrait en espaces ou en tabulations.
- Édition › **Transformer** : MAJUSCULES, minuscules, Titre, snake_case, camelCase, PascalCase et kebab-case.
- **Atteindre le crochet** (Ctrl+Shift+\) saute au crochet correspondant ; *Sélectionner jusqu'au crochet* sélectionne son contenu. *Mode de sélection de colonne* rend rectangulaires les sélections à la souris et avec Maj+flèches.

## Emmet

Dans les fichiers HTML, CSS et similaires, tapez une abréviation puis **Tab** : `ul>li.item$*3` devient une liste de trois éléments, `!` une page HTML, `.box` un div, `m10` `margin: 10px;`. Prend en charge `>`, `+`, `^`, `*N`, la numérotation `$`, `#id`, `.class`, `[attr]`, `{text}`, les groupes et `lorem`. Désactivez-le avec *Emmet : Développer avec Tab*.

## Défilement adhérent et couleurs des crochets

Pendant le défilement, les lignes qui ouvrent la classe, la fonction et les blocs actuels restent en haut de l'éditeur ; cliquez sur l'une pour y aller (*Défilement adhérent*). Les crochets sont colorés selon leur imbrication et les crochets fermants sans paire sont signalés comme erreurs (*Colorisation des paires de crochets*).

## Encodages, fins de ligne et EditorConfig

- Cliquez sur l'encodage dans la barre d'état pour **Rouvrir avec l'encodage** ou **Enregistrer avec l'encodage** : UTF-8, UTF-8 avec BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 et d'autres. Avec *Deviner l'encodage*, un fichier qui n'est pas de l'UTF-8 valide s'ouvre dans l'encodage qui correspond le mieux à ses octets, et un avis l'indique.
- Cliquez sur LF/CRLF pour changer les fins de ligne et sur la mise en retrait pour passer des tabulations aux espaces, changer la taille ou la redétecter.
- Les fichiers **.editorconfig** sont respectés : `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` et `insert_final_newline` (*Fichiers › EditorConfig*).

# Petits conforts

## Onglets et groupes

- Un clic dans l’explorateur ouvre un **onglet d’aperçu** (titre en italique) que le clic suivant réutilise ; double-cliquez, modifiez ou appuyez sur Ctrl+K Entrée pour le garder (*Workbench › Onglets d’aperçu*).
- Le clic du milieu ferme un onglet ; un double-clic ou clic du milieu sur la zone vide de la barre crée un fichier. Ctrl/⌘+clic et Maj+clic sélectionnent plusieurs onglets à fermer ou glisser ensemble.
- Les fichiers de même nom affichent le dossier qui les distingue (`index.ts · src`). Survolez un onglet pour voir les premières lignes du fichier.
- Clic droit sur un onglet : **couleur d’onglet**, *Verrouiller le groupe* (les nouveaux éditeurs s’ouvrent ailleurs), *Ouvrir dans une nouvelle fenêtre* (ou faites glisser l’onglet hors de la fenêtre) et *Fractionner vers le bas*. Les onglets épinglés n’affichent que leur icône.
- Le bouton ▾ liste les onglets d’un groupe. Ctrl+1…9 vont à un onglet (9 est le dernier). Double-cliquez sur la ligne entre groupes pour les égaliser ; *Inverser la disposition de l’éditeur* (Maj+Alt+0) échange lignes et colonnes.
- Paramètres *Workbench* : onglets sur plusieurs lignes, onglets de même largeur, limite d’éditeurs ouverts, agrandir le groupe actif. La disposition revient après un redémarrage et Ctrl+Maj+T rouvre un groupe fermé.

## Aides à la saisie

- Les parenthèses et guillemets fermés pour vous restent pâles jusqu’à ce que vous les dépassiez ; le bouton { } de la barre d’état active ou désactive la fermeture automatique.
- Entrée dans une chaîne la coupe comme le langage joint les chaînes ; Entrée dans un commentaire le prolonge. Les lignes vides perdent l’indentation laissée dessus.
- Ctrl+; ajoute ou retire `;` en fin de ligne. *Ranger les virgules finales* et *Réindenter la sélection* rangent listes et blocs collés.
- Les fautes de frappe courantes sont corrigées pendant la saisie (`teh` → `the`) ; Annuler rend ce que vous avez tapé. Ajoutez les vôtres dans *Éditeur › Corrections personnelles*.
- *Éditeur › Étapes d’annulation* annule mot par mot ou par pause ; *Fichier › Historique d’annulation…* revient à n’importe quelle étape. *Rétablir le fichier* peut lui-même être annulé.
- Le bouton **AB** du remplacement conserve la casse : `foo` → `bar`, `Foo` → `Bar`, `FOO` → `BAR`.

## Copier et coller

- Ctrl+C sans sélection fait clignoter la ligne copiée. Le code copié garde ses couleurs syntaxiques dans les documents et les mails. *Copier sans indentation* et *Copier une référence…* (chemin:ligne, Markdown, lien distant) sont dans Outils › Fichiers.
- Après un collage, un petit bouton propose : texte brut, indentation ajustée ou d’origine, en chaîne ou **JSON en types** (TypeScript, Python, Go, Rust, C#, Java, Kotlin, Swift, C++).
- En Markdown, coller un lien sur du texte sélectionné donne `[texte](lien)`, les cellules de tableur deviennent un tableau et le texte mis en forme du web devient du Markdown.
- Les fichiers copiés dans le gestionnaire de fichiers se collent comme chemins relatifs dans l’éditeur et comme fichiers dans l’explorateur (Ctrl+C / Ctrl+V y copient des fichiers).

## Copier, coller et glisser : la suite

- Avec plusieurs curseurs, coller autant de lignes que de curseurs donne une ligne à chacun. Une capture collée dans Markdown demande un nom de fichier ; un texte collé qui ressemble à un mot de passe ou une clé d’API déclenche un avertissement.
- **Alt+déposer** un fichier source sur du code insère sa ligne `#include` / `import` / `require` ; des images déposées sur du HTML ou du CSS deviennent `<img>` / `url()`. Glisser du texte sélectionné montre où il atterrit ; avec Alt il est copié au lieu d’être déplacé. Un onglet déposé sur le terminal tape son chemin, sur le Finder / l’Explorateur il copie le fichier. Du texte glissé sur un dossier de l’explorateur devient un nouveau fichier.
- Les **codes couleur** (`#e53935`, `rgb()`, `hsl()`) ont une petite pastille devant ; un clic choisit une couleur et le code suit dans la même notation (*Éditeur › Pastilles de couleur*).

## S’y retrouver

- Ctrl+F avec plusieurs lignes sélectionnées ne cherche que dedans (≡). La barre de recherche affiche `3 / 27`, la barre de défilement marque les résultats et les problèmes et montre au survol le code à cet endroit. La barre de recherche se déplace et garde ses options par fichier. Deux fois Échap efface les surlignages.
- Après « Aller à la définition », `← fichier:ligne` dans la barre d’état ramène en arrière ; un clic sur `Ligne, Col` ouvre Aller à la ligne. F8 / Maj+F8 affichent le problème sous sa ligne. Alt+F3 / Maj+Alt+F3 vont à l’occurrence suivante / précédente du mot.
- Ctrl+P liste d’abord les fichiers récents et comprend `main.cpp:42`, `main.cpp@run` et des bouts de chemin comme `ui/main`. Dans Aller au symbole (Ctrl+Maj+O), `:` regroupe par type. Ctrl+Maj+; place le clavier dans le fil d’Ariane. Un clic sur une ligne figée va à la fin du bloc, Ctrl+clic à son début.
- La recherche (Ctrl+Maj+F) a des puces pour les fichiers ouverts, les fichiers modifiés et le dossier actuel ; un double-clic sur un résultat modifie la ligne sur place. Les lignes modifiées depuis l’ouverture du fichier ont une fine marque dans la marge.

## Fichiers

- Dans l’explorateur, tapez pour aller à un nom (consonnes initiales coréennes comprises) et appuyez sur **Espace** pour un aperçu sans onglet. Les nouveaux fichiers proposent l’extension habituelle du dossier ; renommer sélectionne le nom sans l’extension. Clic droit : *Dupliquer*, *Tout déplier / replier*, *Ajouter aux favoris*, *Convertir* fins de ligne ou encodage. Les boutons du haut replient les dossiers, montrent les fichiers cachés et exclus, suivent le fichier actif et changent le tri (aussi par taille). Plusieurs fichiers sélectionnés font apparaître une barre Copier, Comparer, Indexer et Corbeille. Les fichiers modifiés depuis peu ont un point.
- Renommer un fichier propose de mettre à jour les lignes d’import qui le nomment. Ouvrir un fichier hors de l’espace de travail propose d’ajouter son dossier. Les gros fichiers peuvent s’ouvrir en lecture seule. Les fichiers en lecture seule montrent 🔒 et s’enregistrent avec *Enregistrer sous*. Si un fichier change sur le disque alors que vous avez des modifications non enregistrées, une barre propose Comparer, Garder les miennes et Prendre la version du disque. L’enregistrement recrée un dossier supprimé.

## Plus d’aides à l’édition

- **Ctrl+Alt+'** fait tourner les guillemets de la chaîne sous le curseur (' → " → `) en corrigeant les échappements. *Changer les crochets ou guillemets autour…* remplace `( )` par `[ ]`, `" "`, etc. ; *Retirer les crochets ou guillemets autour* les supprime. **Ctrl+Alt+I** sélectionne l’intérieur des crochets ou guillemets les plus proches, et une seconde fois les inclut.
- **Ctrl+Alt+T** (*Basculer la valeur*) inverse la valeur sous le curseur : `true` ↔ `false`, `on` ↔ `off`, `left` ↔ `right`, `==` ↔ `!=`, `&&` ↔ `||` … (ajoutez les vôtres dans *Éditeur › Valeurs à basculer personnelles*). *Dupliquer et commenter l’original* garde une copie commentée au-dessus. *Entourer avec…* encadre les lignes sélectionnées par `if`, `for`, `try`, une région ou une balise selon le langage du fichier.
- **Macros** : Ctrl+Alt+R démarre et arrête l’enregistrement de la saisie dans l’éditeur (la barre d’état affiche ● pendant l’enregistrement), Ctrl+Alt+P la rejoue en une seule étape d’annulation.
- Déplacements : Ctrl+Alt+← / → (⌃⌥ sur macOS) avancent par parties de mots camelCase et snake_case ; avec Maj ils sélectionnent, avec Retour arrière / Suppr ils effacent. Ctrl+↑ / ↓ (⌃Page préc. / ⌃Page suiv. sur macOS) font défiler d’une ligne sans bouger le curseur. Ctrl+K L place la ligne du curseur au centre, en haut puis en bas. Atteindre la ligne (Ctrl+G) accepte aussi `50%`, `+10`, `-5` et `$`.
- Repli : Ctrl+K Ctrl+1 … 5 replient ce niveau, Ctrl+K Ctrl+/ replie les commentaires de bloc, Ctrl+K Ctrl+- replie tout sauf autour du curseur, Ctrl+K Ctrl+L bascule le repli sous le curseur. Ctrl+K Ctrl+P va à la ligne qui ouvre le bloc englobant.
- Atteindre : Alt+F5 / Maj+Alt+F5 vers la modification suivante / précédente (Git), Ctrl+F8 / Ctrl+Maj+F8 vers l’erreur suivante / précédente seulement, **Alt+O** entre en-tête et source C/C++, *Atteindre le fichier de test ou d’implémentation* entre `foo.ts` et `foo.test.ts`, `util.py` et `test_util.py` …
- Paramètres : *Descendre après avoir commenté*, *Mettre en forme au collage*, *Nettoyer uniquement les lignes modifiées*, *Conversions de nombres au survol* (hexadécimal, binaire, octal et caractère), *Mode concentration* (assombrit tout sauf le bloc du curseur).

## Éléments numérotés, mosaïque et captures de code

- **Éléments numérotés** (*Outils › Éléments numérotés*, sur les lignes sélectionnées ou tout le fichier) : *Renuméroter à partir de 1* corrige une liste après la suppression ou le déplacement d'un élément (1. 3. 4. devient 1. 2. 3., et une liste qui commence à 123 commence à 1) ; *Renuméroter en gardant le premier numéro* compte à partir du début de la liste. Les listes imbriquées comptent à part. *Vérifier la numérotation* liste les numéros sautés, répétés ou dans le désordre sans rien changer ; *Changer le style…* passe entre 1. 1) (1) a. A. i. I. 가. ① 1번 ; *Inverser l'ordre* retourne les éléments (avec leurs lignes). En Markdown et en texte brut, toutes les lignes sont concernées ; dans le code, seuls les commentaires et le texte d'une chaîne comme `print("2. …")` changent, le code lui-même n'est jamais touché. Les dates comme `2024. 3. 15.`, les titres, les blocs de code et les listes d'un seul élément restent tels quels.
- **Mosaïque** (*Mosaïque sur la sélection* dans le menu contextuel de l'éditeur ou la palette) : cache le code sélectionné à l'écran pour les captures, les directs et le partage d'écran. Le texte reste dans le fichier et peut être modifié ; la mosaïque suit les modifications. Clic droit à nouveau pour *Retirer la mosaïque*, ou *Retirer toutes les mosaïques*.
- **Captures de code** (*Capture de code…*) : les lignes sélectionnées (ou le fichier) en image avec leurs couleurs, numéros de ligne et un cadre de fenêtre. Dessinez dessus au crayon, au stylo, au pinceau, au surligneur, avec rectangle, ellipse, flèche et texte, et faites glisser une mosaïque sur ce qu'il faut cacher ; Ctrl+Z annule. Les mosaïques et secrets masqués de l'éditeur restent cachés dans l'image. **Copier** la met dans le presse-papiers, **Enregistrer en PNG…** l'enregistre.

## Archives et programmes

- **Convertir le son et la vidéo** (*Designer Studio : Convertir un son ou une vidéo…*, ou *Convertir…* sur des fichiers et dossiers dans l'explorateur) : déposez ou ajoutez des fichiers, choisissez le format — MP3, M4A, OGG, Opus, FLAC, WAV, AIFF, WMA, MP4, MOV, MKV, WebM, AVI, M4V ou GIF — et la qualité, puis **Convertir**. *Garder les flux* réempaquette MP4 / MOV / MKV / M4V sans réencoder (rapide, sans perte). Les fichiers existants ne sont jamais écrasés ; double-cliquez sur un fichier terminé pour l'afficher. ffmpeg est utilisé s'il est installé (tous les formats), avec les encodeurs dont il dispose ; sans ffmpeg, le son passe par le codec de RYTE.
- **Archives** (.zip, .7z, .rar, .tar, .tar.gz, .tar.xz, .tar.bz2, .tar.zst, .iso, .cab, .xar, .cpio, .lzh, .deb, .rpm) : elles s'ouvrent comme une liste de leurs fichiers : **Tout extraire…**, **Extraire la sélection…**, et double-clic pour ouvrir un fichier dans RYTE. Dans l'explorateur, clic droit sur une archive pour *Extraire ici* ou *Extraire vers…*, et sur des fichiers ou dossiers pour *Compresser…* (ZIP, 7z, tar.gz, tar.xz, tar.bz2, tar ou ISO). Un ZIP peut avoir un mot de passe : **AES-256** (ouvert par 7-Zip, WinZip, Keka et RYTE) ou **ZipCrypto** (faible, mais ouvert par tout outil). RYTE demande le mot de passe quand un ZIP en a besoin. L'extraction n'écrit jamais hors du dossier choisi. Les formats autres que ZIP utilisent bsdtar, fourni avec macOS et Windows 10 et suivants ; sous Linux, installez libarchive-tools.
- **Lancer et Ouvrir avec** : clic droit sur un programme ou un installeur dans l'explorateur pour **Lancer** (.app, .pkg, .dmg sous macOS ; .exe, .msi, .bat sous Windows ; .AppImage, .deb, .run et exécutables sous Linux ; scripts ; un programme Windows via Wine s'il est installé). RYTE demande avant de lancer quoi que ce soit. **Ouvrir avec…** (explorateur, ou palette pour le fichier ouvert) ouvre le fichier dans un autre programme ; *Lancer un programme…* en choisit un à lancer.
- **Empaqueter un programme** : *Empaqueter le programme en app ou installeur…* (ou clic droit sur un programme ou son dossier › **Empaqueter en app ou installeur…**) crée à partir d'un programme compilé une **.app** et un **.dmg** macOS, un **.deb** Debian/Ubuntu, un **.pkg.tar.zst** Arch ou un installeur Windows **.exe**. Choisissez le fichier, ou le dossier et le programme à y lancer, puis le nom, la version, l'identifiant, la description, le mainteneur et une icône PNG facultative. Les paquets Linux s'installent dans `/opt/<nom>` avec une commande dans `/usr/bin` et une entrée de menu. Le .dmg nécessite macOS (hdiutil), le .pkg.tar.zst nécessite zstd et le .exe nécessite NSIS (`makensis`). Un programme ne tourne que sur le système pour lequel il a été compilé.

## Plus pour les fichiers, le terminal et Git

- Menu Fichier : *Nouveau fichier depuis le presse-papiers* (le langage est deviné), *Nouveau fichier à côté du fichier actif…*, *Rouvrir un éditeur fermé…* (une liste), *Ouvrir avec l’application par défaut*, *Copier le contenu du fichier* (aussi sur les onglets et dans l’Explorateur), *Comparer la sélection avec le presse-papiers*, *Imprimer…* et *Exporter en HTML…*. Enregistrer un fichier sans titre propose un nom tiré de son premier titre, de sa classe ou de sa première ligne.
- Édition › *Copier le code comme image* / *Enregistrer le code comme image…* dessinent la sélection (ou un fichier court) avec ses couleurs. Affichage › *Basculer toujours au premier plan*, *Basculer le panneau agrandi* (ou double-clic sur un onglet du panneau).
- Dans le terminal, **Ctrl+F** recherche dans la sortie, historique compris. *Terminal : ouvrir la sortie dans l’éditeur*, *enregistrer la sortie sous…* et *insérer le chemin du fichier actif* sont dans le menu Terminal.
- La barre d’état indique qui a modifié en dernier la ligne du curseur et quand (cliquez pour voir le commit). Menu Git : *afficher le commit de la ligne actuelle*, *copier le hash du commit*, *indexer / retirer de l’index le fichier actuel*, *abandonner les modifications du fichier actuel*, *indexer les lignes sélectionnées* (seulement les modifications touchant la sélection), *comparer le fichier avec une branche…*. Édition › *Tout corriger* demande au serveur de langage ses corrections automatiques.

## Barre d’état, palette et panneaux

- Sélectionner un mot affiche combien de fois il apparaît dans le fichier. *Minuteur de concentration : démarrer / arrêter* décompte 25 minutes de concentration puis une pause (durées dans *Workbench*) ; cliquez sur le temps pour les options.
- Dans la palette de commandes, `=` suivi d’un calcul (`=1920/3`) affiche le résultat ; Entrée le copie.
- Rechercher (Ctrl+F) : **Alt+Entrée** place un curseur sur chaque occurrence ; ⋯ copie les occurrences ou les lignes correspondantes. Le panneau Problèmes a un filtre, un bouton erreurs seulement et *Copier tous les problèmes* ; le menu contextuel du panneau Sortie l’ouvre dans un éditeur, copie tout, active le retour à la ligne ou l’efface.
- *Atteindre › Nommer ce signet…* donne au signet un nom affiché dans la liste des signets.

# Données, HTTP, tests et sessions

## Tableaux, arbres JSON, octets et bases de données

- *Affichage › Ouvrir comme tableau (CSV / TSV)* affiche le fichier actif en tableau à côté. Triez en cliquant sur un en-tête (les nombres sont triés comme des nombres), filtrez toutes les colonnes ou une seule, changez le séparateur et le fait que la première ligne soit un en-tête. Modifier une cellule ne change que ce champ dans le fichier ; l’état affiche la somme et la moyenne des nombres sélectionnés. *Copier en TSV* et *Afficher la ligne dans la source* sont dans le menu contextuel.
- *Affichage › Ouvrir comme arbre (JSON)* affiche le JSON (commentaires et virgules finales acceptés) en arbre. Recherchez avec suivant / précédent, copiez le chemin (`$.items[0].name`), la valeur ou la clé, modifiez une valeur ou allez-y dans la source. Tant que le texte est invalide, le dernier arbre valide reste affiché avec l’erreur.
- Les fichiers binaires s’ouvrent dans l’**éditeur hexa** (aussi *Ouvrir dans l’éditeur hexa* sur tout fichier). Tapez des chiffres hexa ou, après **Tab**, du texte ; les octets modifiés sont colorés jusqu’à l’enregistrement. Ctrl+F cherche de l’hexa ou du texte, Ctrl+G va à un décalage ; l’inspecteur lit les octets au curseur en entiers, flottants et UTF-8, petit ou gros boutiste. Les fichiers de plus de 512 Mo s’ouvrent en lecture seule.
- Les exécutables et bibliothèques (**ELF**, **PE** .exe / .dll, **Mach-O** y compris universels) s’ouvrent dans l’**inspecteur de binaires** : format, architecture, point d’entrée et SHA-256 en haut, puis des onglets sections (avec l’entropie ; en rouge au-dessus de 7,2, signe de données empaquetées, compressées ou chiffrées), symboles, imports, exports, bibliothèques liées et chaînes (ASCII et UTF-16). Chaque onglet a un filtre, trie par n’importe quelle colonne et copie les lignes sélectionnées ; un double-clic sur une ligne montre ses octets dans l’éditeur hexa. *Ouvrir pour la rétro-ingénierie…* en haut l’ouvre dans l’espace de rétro-ingénierie (ci-dessous).
- Les fichiers `.db`, `.sqlite` et `.sqlite3` s’ouvrent comme **base de données** : tables, vues et index avec le nombre de lignes ; l’onglet Données filtre par clause WHERE et modifie les lignes (*Enregistrer les modifications* / *Rétablir*), Structure montre les colonnes et le SQL, et l’onglet SQL exécute l’instruction au curseur avec **Ctrl+Entrée**.

## Notebooks Jupyter

- Les fichiers `.ipynb` s'ouvrent comme **notebook** : cellules de code, Markdown et brutes, chacune avec son propre éditeur. Un fichier `.ipynb` vide devient un nouveau notebook avec une cellule de code.
- **Maj+Entrée** exécute la cellule et passe à la suivante (en ajoutant une cellule à la fin), **Ctrl+Entrée** l'exécute sans bouger, **Alt+Entrée** l'exécute et ajoute une cellule dessous. *Tout exécuter*, *Interrompre*, *Redémarrer* et *Effacer les sorties* sont en haut ; ▶ ↑ ↓ et la corbeille de chaque cellule l'exécutent, la déplacent et la suppriment, et le menu change son type.
- Les cellules s'exécutent dans un seul processus Python qui garde ses variables, avec l'interpréteur choisi par *Python: Select Interpreter*. RYTE apporte son propre petit noyau : inutile d'installer Jupyter ; seuls les notebooks Python s'exécutent.
- Sous chaque cellule : le texte affiché, les erreurs avec la ligne de la cellule, les résultats (tableaux HTML comme ceux de pandas, Markdown, images PNG / JPEG / SVG) et les figures matplotlib. `input()` demande dans une boîte de dialogue, `display()` affiche plusieurs résultats. Les sorties sont enregistrées dans le fichier au format Jupyter.
- Les cellules Markdown s'affichent rendues après Maj+Entrée ou Échap ; double-cliquez pour les modifier à nouveau.

## Client de bases de données

- *Outils › Base de données : ouvrir le client de base de données* ouvre un onglet **Base de données** pour les serveurs **PostgreSQL** et **MySQL / MariaDB**. *Nouvelle connexion…* demande l'hôte, le port, l'utilisateur, le mot de passe et la base ; le mot de passe va dans le trousseau du système (Trousseau macOS, Gestionnaire d'identification Windows, Secret Service), le reste dans `databases.json` du dossier de données de RYTE.
- RYTE dialogue avec le serveur via son propre client en ligne de commande, `psql` ou `mysql` / `mariadb` : leurs méthodes d'authentification (SCRAM, TLS, `~/.pgpass`, fichiers d'options) fonctionnent. Installez les outils client s'ils manquent (sur macOS : `brew install libpq` ou `brew install mysql-client`).
- À gauche s'affichent les schémas, les tables (les vues ont un œil) et les colonnes avec leur type ; double-cliquez sur une table pour voir ses 1000 premières lignes.
- L'éditeur SQL a la coloration ; **Ctrl+Entrée** exécute l'instruction sous le curseur ou la sélection (les `;` dans les chaînes, commentaires et corps `$$` sont compris). Les résultats affichent jusqu'à 10 000 lignes ; NULL apparaît en italique. *Exporter en CSV…* enregistre la grille.
- Les lignes d'une table avec clé primaire se modifient : double-cliquez sur une cellule, ou clic droit › *Mettre à NULL* ; les cellules modifiées sont surlignées et *Enregistrer les modifications* (Ctrl+S) les écrit en une transaction (*Rétablir* les annule).

## Docker

- *Outils › Docker : ouvrir les conteneurs et les images* ouvre un onglet **Docker**. Il utilise la commande `docker`, donc tout ce pour quoi elle est configurée fonctionne : Docker Desktop, OrbStack, Colima, un `DOCKER_HOST` distant ou un contexte.
- **Conteneurs** liste chaque conteneur avec son image, son état et ses ports, regroupés par projet Compose ; ceux en cours d'exécution ont une marque de lecture verte. Sélectionnez-en un ou plusieurs pour les *Démarrer*, *Arrêter*, *Redémarrer* ou *Supprimer* (la suppression demande confirmation). *Journaux* suit le journal dans un terminal, *Shell* (ou un double-clic) ouvre bash, ou sh, dans un conteneur en cours d'exécution.
- **Images** liste les images avec leur taille ; *Supprimer* efface celles sélectionnées.
- *Compose up* (`up -d --build`) et *Compose down* s'exécutent dans un terminal avec le `compose.yaml` / `docker-compose.yml` de l'espace de travail.
- Les listes se rafraîchissent toutes les 3 secondes tant que l'onglet est visible.

## Captures de paquets

- Ouvrir un fichier `.pcap` ou `.pcapng` (de tcpdump ou Wireshark) affiche ses paquets : heure, source, destination, protocole, longueur et résumé. RYTE décode les trames Ethernet, VLAN, loopback et Linux cooked, IPv4, IPv6, ARP, TCP, UDP, ICMP, les questions et réponses DNS, les lignes de requête et de statut HTTP, et le nom du serveur dans un Client Hello TLS.
- Le filtre prend des mots qui doivent tous correspondre : un protocole (`tcp`, `dns`, `tls` …), `ip.addr==`, `ip.src==`, `ip.dst==`, `tcp.port==`, `udp.port==`, `port==` ou n’importe quel texte ; `!` devant un mot l’inverse (`tcp !http`).
- Sélectionner un paquet affiche ses couches et champs ; sélectionner un champ surligne ses octets dans le vidage hexadécimal.
- **Suivre le flux TCP** affiche la conversation TCP du paquet sélectionné en texte, les deux sens dans l’ordre, sans les retransmissions. RYTE lit les captures ; il ne capture pas.

## Ports, profils d'environnement, journaux et plus

- **Ports** : *Ports : afficher les ports en écoute et les processus* liste les ports TCP sur lesquels écoutent les programmes de cet ordinateur (3000, 8080 …) avec le processus, le PID et l'utilisateur, actualisée toutes les 3 secondes. Filtrez par port, processus ou PID ; **Arrêter le processus** demande au programme de quitter, **Forcer à quitter** l'arrête aussitôt (les deux demandent d'abord). Utile quand un port est « déjà utilisé ».
- **Profils d'environnement** : placez `.env.dev`, `.env.staging`, `.env.prod` … dans le dossier du projet et choisissez-en un avec *Environnement : changer de profil…* ou l'élément `env:` de la barre d'état. Les terminaux, compilations, tests et débogages lancés ensuite reçoivent `.env` plus le fichier choisi ; les outils d'IA et Git non. Un profil nommé prod, production ou live s'affiche en rouge et demande confirmation avant d'y passer. `{{$dotenv NAME}}` dans les requêtes .http utilise aussi le profil choisi.
- **Journaux filtrés** : *Affichage › Ouvrir comme journal filtré* affiche un journal ou tout gros fichier texte en lecture seule, avec seulement les lignes voulues : mots à afficher et à masquer (séparés par des virgules), ou erreurs et avertissements seulement, colorés. Double-cliquez sur une ligne pour l'ouvrir dans l'éditeur. Le fichier n'est pas modifié.
- **Éléments épinglés du presse-papiers** : *Épingler un élément du presse-papiers…* garde un extrait copié en haut de *Coller depuis l'historique du presse-papiers* (Ctrl+Alt+V), même après un redémarrage ; *Désépingler un élément du presse-papiers…* le retire.
- **Restes avant un commit** : quand les lignes indexées ajoutent des notes TODO / FIXME ou des sorties de débogage (console.log, debugger, print(, dbg!, var_dump, breakpoint()), RYTE les liste et demande avant de committer. Désactivez-le avec `git.checkLeftovers`.
- **WebSocket** : dans l'atelier API, choisissez *WebSocket* (ou saisissez une adresse `ws://` / `wss://` et appuyez sur Charger), connectez-vous, écrivez un message dans Corps et appuyez sur Envoyer ; les messages envoyés et reçus sont listés avec l'heure.
- **Le bouton en forme de boîte**, au bout de la barre du haut, regroupe tout cela dans un menu, avec *Vérifier les restes dans les commits* pour activer ou désactiver la vérification.

## Labo : bac à sable de tracés, retour dans le temps et appels en 3D

Le bouton éclair, au bout de la barre du haut, regroupe ces outils ainsi que *Collaborer* pour la programmation en binôme.

- **Bac à sable de tracés** (*Tracés : ouvrir le bac à sable de tracés*) : écrivez une formule en x par ligne (`y = a*sin(k*x - w*t)`). Les autres noms deviennent des curseurs de -10 à 10, et ▶ fait compter les secondes à `t` pour animer la courbe. Glisser pour déplacer, molette pour zoomer autour de la souris, double-clic pour réinitialiser. La trigonométrie est en radians.
- **Retour dans le temps pour Python** (*Retour dans le temps : enregistrer ce fichier Python*) : lance le fichier `.py` ouvert et enregistre chaque ligne exécutée avec ses variables locales. L'onglet s'ouvre sous le code ; faites glisser le curseur ou utilisez les flèches pour avancer et reculer, l'éditeur suit la ligne. Les valeurs modifiées sont colorées ; double-cliquez sur une variable pour aller à la ligne qui l'a modifiée en dernier ; ↑ revient à l'appel de la fonction. Si le programme a planté, on démarre à la ligne qui a levé l'exception. *Enregistrer la trace…* garde l'exécution dans un fichier `.trace`, *Retour dans le temps : ouvrir une trace…* la rouvre. Seuls vos fichiers sont enregistrés (pas les bibliothèques), les valeurs sont du texte (`repr`) et l'enregistrement s'arrête après 100 000 lignes.
- **Appels en 3D** (un onglet de la **Carte du code**) : les 300 fonctions les plus connectées en nuage de points ; celles qui s'appellent se regroupent et la couleur indique le fichier. Glisser pour tourner, molette pour zoomer, clic sur une fonction pour voir ce qu'elle appelle (orange) et qui l'appelle (bleu), double-clic pour l'ouvrir.

## Requêtes HTTP

- Dans un fichier `.http` ou `.rest`, écrivez `MÉTHODE URL`, les en-têtes, une ligne vide et le corps ; séparez les requêtes par `###`. `@nom = valeur` définit une variable utilisée comme `{{nom}}` ; `{{$uuid}}`, `{{$timestamp}}`, `{{$randomInt}}`, `{{$processEnv NOM}}` et `{{$dotenv NOM}}` sont intégrés, et `< fichier.json` envoie un fichier comme corps.
- Cliquez sur ▶ en haut à droite de l’éditeur ou appuyez sur **Ctrl+Alt+Entrée** pour envoyer la requête au curseur. La réponse s’ouvre à côté avec statut, durée et taille ; le JSON est mis en forme et les images sont affichées. *Copier la requête en curl* et *Coller curl comme requête* convertissent dans les deux sens.

## Graphe Git et rebase interactif

- *Git › Afficher le graphe* dessine les branches en couloirs avec les étiquettes de branches et de tags. Recherchez, affichez toutes les branches ou seulement la courante, et choisissez un commit pour voir son message et ses fichiers modifiés (double-clic sur un fichier pour le diff). Clic droit sur un commit pour le checkout, créer une branche ou un tag, cherry-pick, revert, reset (soft / mixed / hard) ou lancer un rebase depuis là.
- *Git › Rebase interactif…* liste les commits après la base choisie. Changez chaque action (pick, reword, squash, fixup, drop) avec la liste ou les touches p r s f d, et déplacez les commits avec **Alt+↑ / ↓**. Les modifications non commitées sont mises de côté puis restaurées. Si un conflit arrête le rebase, résolvez-le puis utilisez *Continuer le rebase*, *Ignorer le commit du rebase* ou *Abandonner le rebase*.

## Scripts et tests

- La section **SCRIPTS** de l’Explorateur liste les scripts de package.json (lancés avec npm, pnpm, yarn ou bun selon le fichier de verrouillage), Makefile, justfile, Taskfile, composer.json et deno.json, plus les commandes cargo et go. Double-cliquez pour lancer dans le terminal ; *Exécuter un script…* en choisit un dans la palette.
- Le panneau **Tests** trouve les tests pytest, Go, Rust, Jest / Vitest et CTest. Lancez tout, un fichier ou un test, relancez avec *Relancer les tests en échec*, et sélectionnez un test pour voir sa sortie. À la fin, une notification donne les totaux.
- **Java et Kotlin :** le panneau Tests trouve aussi les tests JUnit (`@Test`, `@ParameterizedTest`) et les lance par module avec le wrapper Gradle ou Maven du projet ; les résultats viennent des rapports XML JUnit. Les erreurs de Maven et du compilateur Kotlin vont dans le panneau Problèmes. *Java : Tâches Gradle ou Maven…* liste les tâches ou objectifs à lancer, et *Java : Afficher l'arbre des dépendances* affiche les dépendances dans un terminal.

## Sessions

- *Fichier › Sessions › Enregistrer les onglets sous…* enregistre les onglets ouverts et la disposition sous un nom ; *Changer…* ferme les onglets et ouvre ceux de la session, *Supprimer…* en efface une.
- Avec *Les onglets suivent la branche Git* (activé par défaut), changer de branche garde les onglets de la branche quittée et rouvre ceux que vous aviez sur l’autre.

# Débogage, sécurité et GitHub

## Points d’arrêt, de journalisation et valeurs en ligne

- Clic droit dans la marge des points d’arrêt (à gauche des numéros de ligne) pour *Ajouter un point d’arrêt conditionnel…*, *Ajouter un point de journalisation…*, *Modifier*, *Désactiver* et *Supprimer*. Une condition n’arrête que si l’expression est vraie, un nombre de passages qu’à certains passages (`5`, `>= 10`, `% 3`), et un point de journalisation écrit son message dans la console de débogage sans s’arrêter, avec les `{expressions}` remplacées. Les points de journalisation sont des losanges, les conditionnels portent une barre et les désactivés sont creux.
- En pause, les valeurs des variables locales s’affichent au bout des lignes de la fonction courante qui les utilisent (réglage *Valeurs en ligne*).

## Couverture de code

- *Exécuter › Couverture : charger un rapport…* lit le rapport de couverture écrit par vos tests : **LCOV** (`lcov.info` : lcov, `llvm-cov export -format=lcov`, gcovr, Jest, c8, nyc, cargo llvm-cov), **Cobertura XML** (`coverage.xml` : pytest-cov, coverage.py, gcovr, .NET coverlet) ou un profil **Go** (`go test -coverprofile=coverage.out`). Les rapports trouvés dans l'espace de travail sont proposés du plus récent au plus ancien.
- *Couverture : exécuter le fichier Python actuel* et *Couverture : exécuter les tests Python (pytest)* lancent Python avec le traceur de lignes de RYTE : rien à installer. Seuls les fichiers de l'espace de travail comptent, pas les environnements virtuels ni site-packages.
- L'onglet **Couverture** liste chaque fichier avec son pourcentage, ses lignes couvertes et ses lignes de code (triable, avec filtre) ; double-cliquez sur un fichier pour l'ouvrir à sa première ligne jamais exécutée. Dans les éditeurs, les lignes exécutées sont teintées en vert et celles jamais exécutées en rouge ; *Afficher dans les éditeurs* le désactive, fermer l'onglet le retire.
- Le rapport est surveillé : relancez les tests dans le terminal et l'onglet comme les éditeurs se mettent à jour.

## Profilage

- *Exécuter › Profiler le fichier Python actuel* lance le fichier `.py` ouvert avec l'échantillonneur de RYTE, qui relève la pile environ toutes les millisecondes (moins en pratique à cause du verrou de Python entre threads) ; rien à installer. *Exécuter › Profiler un programme…* demande un programme et ses arguments et l'échantillonne avec `/usr/bin/sample` sous macOS ou `perf` sous Linux ; compilez-le avec les informations de débogage (`-g`) pour voir les fichiers et les lignes.
- Le résultat s'ouvre dans un onglet. **Flame graph** : chaque case est une fonction, aussi large que sa part des échantillons, avec ce qu'elle appelle en dessous. Cliquez sur une case pour zoomer, à nouveau ou Échap (ou *Réinitialiser le zoom*) pour dézoomer, double-cliquez pour ouvrir la source ; l'infobulle donne les échantillons totaux et propres. **Fonctions** liste chaque fonction par temps propre (*Propre*) et en incluant ce qu'elle appelle (*Total*) ; double-cliquez sur une ligne pour l'ouvrir. **Sortie** montre ce que le programme a affiché.
- *Rechercher une fonction* met en évidence les cases correspondantes et filtre la liste. *Arrêter* termine le programme et montre ce qui a été échantillonné jusque-là. Les programmes natifs ne peuvent pas être profilés sous Windows.

## launch.json

- *Exécuter › Déboguer : choisir et démarrer le débogage…* liste les configurations de `.vscode/launch.json` : `debugpy` / `python`, `lldb-dap` / `cppdbg` / `gdb` et `coreclr`, en `launch` ou `attach`, avec les surcharges par système et des variables comme `${workspaceFolder}` et `${file}`. Un `preLaunchTask` de tasks.json s’exécute d’abord ; le débogage démarre s’il réussit. F5 démarre la dernière configuration choisie dans le dossier ; choisissez *Fichier actuel* pour revenir.
- *Déboguer : ouvrir launch.json* en crée un pour le langage du fichier actif.

## GitHub

- *Git › GitHub › Pull requests…* et *Issues…* listent celles ouvertes du dépôt `origin`. Un onglet montre la description, les commentaires, les branches et les étiquettes, avec *Ouvrir dans le navigateur*, *Extraire* (dans une branche locale `pr-N`) et *Copier le lien*. *Créer une pull request…* pousse la branche si besoin et ouvre la page de comparaison de GitHub.
- Les dépôts publics ne demandent rien. Pour les privés, définissez `GH_TOKEN` (ou `GITHUB_TOKEN`) ou connectez-vous avec la CLI GitHub (`gh auth login`) ; RYTE n’enregistre jamais le jeton.

## Sécurité

- **Secrets** : clés d’API, jetons, clés privées et mots de passe dans le code sont signalés et affichés en points tant que le curseur ou la souris n’est pas sur leur ligne. Avant un commit, les lignes indexées sont vérifiées et RYTE demande avant qu’un secret entre dans l’historique. *Outils › Sécurité › Déplacer le secret dans .env* réécrit la ligne pour lire une variable d’environnement et ajoute `.env` à `.gitignore` ; *Chercher des secrets dans l’espace de travail* et *dans l’historique Git* vont plus loin. Marquez une fausse alerte avec `ryte:ignore-secret` ou listez des chemins dans `.ryte/secrets-ignore`.
- **Code risqué** : des règles intégrées signalent le SQL construit à partir de chaînes, `eval`, `pickle`, `yaml.load`, `shell=True`, `innerHTML`, `strcpy`, les hachages rapides de mots de passe et les vérifications de certificats désactivées, avec le risque et un exemple sûr. Avec Semgrep installé, *Lancer Semgrep* vérifie davantage (réglage *Règles Semgrep*). Ajoutez `ryte:ignore-security` à une ligne pour l’ignorer.
- **Dépendances** : *Vérifier les vulnérabilités des dépendances* lit les fichiers de verrouillage (npm, pnpm, yarn, pip, Poetry, Pipenv, Cargo, Go, Composer) et recherche les versions exactes sur OSV.dev. Le rapport regroupe les avis par gravité avec les versions corrigées ; le menu lance la mise à niveau dans le terminal. Seuls les noms et versions de paquets sont envoyés.

## Édition terminal (ryte)

`ryte` est RYTE dans le terminal, pour les sessions SSH, les serveurs et ceux qui ne veulent jamais toucher la souris. `ryte` ou `ryte fichier:ligne` ouvre un IDE au clavier seul : explorateur, recherche dans les fichiers, Git, plan, onglets, éditeurs scindés, rechercher et remplacer, terminal intégré, coloration syntaxique et le même settings.json que cette app. Les images sont dessinées en cellules colorées ou décrites en mots.

**F1** affiche toutes les commandes, **F10** ouvre les menus, **Ctrl+P** va à un fichier, **F6** passe entre barre latérale, éditeur et panneau, **Ctrl+J** affiche le terminal. Les tailles se règlent aussi au clavier : Alt+Maj+←/→ pour la barre latérale, Ctrl+Alt+↑/↓ pour le panneau.

Avec une sous-commande, c’est une boîte à outils pour les scripts : `ryte settings get/set`, `hex`, `inspect` (ELF / PE / Mach-O), `strings`, `hash`, `json`, `csv`, `search --replace`, `diff`, `git`, `image`, `run`, `tasks` et plus. `ryte --help` les liste ; `ryte --list-args` affiche les 298 arguments.

Installation : l’installateur Windows peut l’ajouter au PATH ; le paquet Debian installe `ryte` et `ryte-gui` ; sur macOS, lancez *Aide › Commande shell : installer la commande 'ryte' dans le PATH*. `ryte --gui` ouvre cette app.

## Chat d’IA

Le bouton ✦ de la barre d’activité (**Ctrl+Alt+A**, menu **IA**) ouvre une conversation avec le service d’IA de votre choix : Anthropic (Claude), OpenAI, Google AI Studio (Gemini), OpenRouter, NVIDIA NIM, xAI (Grok), Ollama sur cet ordinateur ou tout serveur compatible OpenAI ajouté dans *Paramètres › IA › Fournisseurs d’IA*. Tapez vous-même le nom du modèle ou appuyez sur le bouton de liste pour demander au service ses modèles. *IA : Définir la clé d’API…* garde les clés dans le trousseau du système (Trousseau macOS, Gestionnaire d’identification Windows, Secret Service sous Linux), jamais dans settings.json ; la variable d’environnement du fournisseur fonctionne aussi.

Les réponses arrivent au fil de l’eau. L’IA peut lire, lister et chercher les fichiers du dossier ouvert, charger des skills et appeler des outils MCP ; elle demande avant d’écrire un fichier, de lancer une commande ou de lire hors du dossier. Les conversations sont enregistrées et reviennent depuis l’historique (bouton horloge). *IA : Expliquer la sélection* et *IA : Corriger la sélection* envoient le code sélectionné.

**/** liste les commandes : /new, /history, /model, /provider, /system (le prompt système dans Paramètres › IA), /skills, /mcp, /key, /export et /help. Vos commandes et skills suivent la structure de Claude Code, donc les existants fonctionnent tels quels : les commandes sont des fichiers Markdown dans `.claude/commands` (ou *IA : Ouvrir le dossier des commandes*) où `$ARGUMENTS` est remplacé ; les skills sont des dossiers avec un `SKILL.md` dans `.claude/skills`, `~/.claude/skills` ou *IA : Ouvrir le dossier des skills*. Les serveurs MCP se placent dans *Paramètres › IA › Serveurs MCP* sous la même forme que dans Claude Desktop.

*IA : Ouvrir Claude Code / Gemini CLI / Codex CLI dans le terminal* lance ces outils dans le dossier ouvert et propose de les installer (avec npm) s’ils manquent. *Paramètres › IA › Fonctions d’IA* désactive toutes les fonctions d’IA.

**Ce que l'IA peut faire.** Le bouton bouclier règle séparément l'écriture, la modification et la suppression de fichiers et l'exécution de commandes : **Demander à chaque fois** (par défaut), **Laisser RYTE juger le risque** (les fichiers du dossier ouvert et les commandes de lecture, de compilation et de test s'exécutent ; les fichiers hors du dossier, les clés, les réglages, les données Git, la suppression de fichiers que l'IA n'a pas créés et les commandes risquées demandent toujours) ou **Tout autoriser** (un avertissement demande confirmation). Les mêmes réglages sont dans *Paramètres › IA › Autorisations*.

**Les outils de RYTE pour l'IA.** En plus des fichiers et des commandes, l'IA peut utiliser les outils de texte de RYTE (décodage Base64, Hex, URL et JWT, empreintes, conversions JSON / CSV / YAML…), lire des exécutables (format, sections, imports, chaînes, désassemblage), convertir de l'audio et de la vidéo avec ffmpeg en un nouveau fichier à côté de l'original et enregistrer la fenêtre de RYTE elle-même (jamais d'autres applications) jusqu'à deux minutes en GIF ou MP4. La conversion suit l'autorisation d'écrire des fichiers ; l'enregistrement a la sienne, *Enregistrer la fenêtre de RYTE*, qui demande sauf si vous l'autorisez. **⋯ › Autorisations › Donner un accès complet à l'IA…** autorise tout après un avertissement, et **Demander avant tout** le retire ; chaque conversion et enregistrement va aussi dans le Centre des journaux.

**Ce que l'IA a changé.** Le bouton de partage liste chaque fichier que l'IA a écrit, modifié ou supprimé et chaque commande lancée, pour cette discussion ou toutes. Double-cliquez sur une modification pour une comparaison côte à côte ; clic droit pour annuler une modification, tout depuis ce message ou toute la discussion (un fichier que vous avez modifié depuis demande avant d'être écrasé), ou pour aller à la discussion. Le bouton terminal montre les commandes de la discussion, en cours et terminées, avec leur sortie en direct et un bouton Arrêter. Le bouton d'enregistrement exporte la discussion en Markdown ou JSON, avec ses modifications et commandes.

- **L'IA travaille dans tous les Studios** : avec un document, une feuille, des diapositives, une scène 3D, un dessin, un son, une vidéo ou une image ouverte, l'IA la lit (`studio_state`) et la modifie (`studio_apply`) — elle peut dessiner du pixel art pixel par pixel, remplir une feuille, écrire des diapositives ou éditer un son, et en créer un nouveau (`studio_create`). Le chat indique à quel éditeur elle se connecte et ce qu'elle a appliqué ; vous voyez les opérations d'abord (Paramètres › IA › Autorisation : modifier des fichiers), et un changement s'annule en une étape.
- **SSH depuis le chat IA** : avec des hôtes SSH enregistrés (Outils › Machines distantes), l'IA peut y lancer des commandes (`ssh_run`) avec votre connexion SSH. Chaque connexion s'affiche dans le chat, et *Autorisation : commandes sur les hôtes SSH* choisit entre demander à chaque fois, laisser RYTE juger (les commandes en lecture seule comme `uptime`, `df` ou `systemctl status` passent, les autres sont demandées) ou tout autoriser.
- **Questions à réponses au choix** : quand un choix vous revient, l'IA demande avec des boutons au-dessus de la zone de saisie. Cliquez-en un, ou tapez votre réponse et appuyez sur Entrée ; *Arrêter* indique à l'IA qu'il n'y a pas eu de réponse. Les réponses s'affichent en Markdown mis en forme.

## CLI de code avec IA

*AI CLI : Lancer un agent…* démarre Claude Code, Codex CLI, Gemini CLI, OpenCode, Aider, Cursor CLI, GitHub Copilot CLI, Goose, Kimi Code CLI, Kiro CLI, Cline CLI ou Continue CLI dans son propre terminal, à son nom. Comme c'est la CLI elle-même, tout ce qu'elle offre fonctionne comme d'habitude : skills, serveurs MCP, commandes slash, réglages et connexion. Les CLI non installées montrent leur commande d'installation (**Installer dans un terminal** la lance après confirmation).

- **Plusieurs agents à la fois** : cochez *Travailler dans son propre worktree Git* et l'agent reçoit un dossier à part (à côté du projet, dans `<projet>-agents/`) et une branche (`ryte/<cli>-<heure>`) : deux agents ne modifient jamais les mêmes fichiers. RYTE le propose quand un autre agent travaille déjà dans le dossier, et demande avant d'en lancer un second sans.
- **Relire et fusionner** : *AI CLI : Agents et worktrees…* liste chaque branche d'agent avec les fichiers modifiés (double-clic : version de l'agent). **Fusionner dans la branche actuelle…** valide ce que l'agent n'a pas validé puis fusionne ; les conflits restent pour l'éditeur de fusion. **Supprimer…** efface le dossier et la branche, et demande d'abord si du travail serait perdu.
- **Modifications de l'espace de travail IA** : avant le démarrage d'agents pouvant modifier des fichiers (*AI: Open Agent Workspace*), RYTE enregistre un instantané du projet. Quand ils ont fini, l'onglet **Modifications** liste tous les fichiers qui en diffèrent (vos propres modifications dans le dossier comprises). **Examiner** ouvre un fichier dans l'éditeur de différences, où **Rétablir cette modification** annule une modification à la fois ; **Rétablir le fichier** et **Tout rétablir** remettent les fichiers (ceux créés par les agents vont à la corbeille) ; **Tout conserver** accepte les modifications. Avant de rétablir, l'état actuel est enregistré dans le Centre de récupération.
- **Envoyer du code** : *AI CLI : Envoyer la sélection à l'agent* tape la sélection, avec son fichier et ses lignes, dans un agent en cours ; ajoutez votre question et appuyez sur Entrée.

## Développement de systèmes d'exploitation

*Outils › Dév. OS* réunit ce qu'il faut pour travailler sur un noyau :

- **Lancer dans QEMU…** : choisissez la machine (i386, x86_64, aarch64, riscv64, arm), un noyau (`-kernel`), une image disque ou une ISO, la mémoire et la ligne de commande du noyau. Le port série s'affiche dans son propre terminal : un `printf` vers COM1 y apparaît ; des options arrêtent au lieu de redémarrer sur triple faute et journalisent les interruptions.
- **Déboguer dans QEMU…** : QEMU attend sur son stub GDB (port 1234) et gdb — ou lldb sans gdb — s'y connecte avec les symboles du noyau et tous les points d'arrêt posés dans l'éditeur (F9), puis continue.
- **Vérifier l'en-tête Multiboot…** : trouve un en-tête Multiboot 1 ou 2 et le vérifie comme GRUB et QEMU — position et alignement, somme de contrôle, indicateurs ou balises, champs d'adresse — et dit ce qu'un chargeur refuserait.
- **Décoder une entrée GDT ou IDT…** : collez des descripteurs en valeurs 64 bits, en mots `dw` ou en vidage mémoire pour lire base, limite, type, privilège et indicateurs, ou le gestionnaire, le sélecteur et l'IST d'une porte.
- **Nouveau projet de noyau…** : un noyau Multiboot qui démarre — `boot.S`, `kernel.c` (sortie écran et série), `linker.ld`, un `Makefile` avec `run`, `debug` et `iso`, et `grub.cfg`. Il se compile avec i686-elf-gcc, ou clang avec ld.lld.

## Machines distantes : SSH, SFTP et FTP

*Outils › Machines distantes › Distant : Hôtes SSH, SFTP et FTP…* garde vos hôtes (nom, `utilisateur@hôte:port`, une clé SSH facultative, le dossier de départ) et parcourt leurs fichiers.

- **Terminal** ouvre une session SSH avec l'OpenSSH du système : couleurs, clés de `~/.ssh`, agent SSH et `~/.ssh/config` fonctionnent. Le mot de passe se tape là : RYTE n'enregistre jamais de mot de passe SSH. Sous macOS et Linux, cette connexion est partagée avec la liste des fichiers pendant dix minutes.
- **Fichiers** : parcourir (double-clic sur un dossier), **Télécharger…**, **Téléverser…**, **Nouveau dossier…**, **Renommer…**, **Supprimer…**. Un double-clic sur un fichier ouvre une copie dans RYTE ; l'enregistrer la téléverse à nouveau.
- **FTP et FTPS** passent par curl ; le mot de passe est demandé au besoin et peut être gardé dans le trousseau du système. Il parvient à curl par un fichier temporaire privé, jamais par la ligne de commande.
- **Clés** : *Distant : Générer une clé SSH…* crée une clé ed25519 (la phrase de passe se tape dans le terminal), et *Distant : Copier la clé SSH vers l'hôte…* l'installe avec ssh-copy-id, pour se connecter ensuite sans mot de passe.

## Dossiers distants par SSH

- *Outils › Machines distantes › Distant : ouvrir un dossier distant par SSH…* choisit un hôte SSH enregistré et un dossier sur celui-ci. RYTE garde une copie du dossier sur cet ordinateur (dans son dossier de données) et l'ouvre comme espace de travail : l'explorateur, la recherche, l'édition et les serveurs de langage tournent à vitesse locale.
- Les modifications sont synchronisées dans les deux sens avec `rsync` via la même connexion OpenSSH que le terminal : ce que vous modifiez, ajoutez ou supprimez ici part en quelques secondes ; les changements du serveur reviennent toutes les 15 secondes et quand vous revenez dans RYTE. *Distant : synchroniser le dossier distant maintenant* synchronise aussitôt. Un fichier modifié des deux côtés garde la copie la plus récente ; les fichiers modifiés ici et pas encore envoyés ne sont jamais écrasés.
- `.git`, `node_modules`, les environnements virtuels et les caches ne sont pas copiés : lancez git, les compilations et les tests sur le serveur avec *Distant : ouvrir un terminal dans le dossier distant*, qui y ouvre un shell dans le dossier.
- Le serveur a besoin de `rsync` (la plupart des distributions Linux l'ont). La connexion n'attend jamais de mot de passe : utilisez une clé SSH, ou connectez-vous une fois avec *Distant : Hôtes SSH, SFTP et FTP…* › *Terminal* (la connexion est partagée 10 minutes).
- **Les outils s'exécutent sur le serveur** : les serveurs de langage, les tâches (*Exécuter la tâche*, compilation, tests) et les commandes d'exécution démarrent dans le dossier distant de l'hôte, là où se trouvent les compilateurs et bibliothèques du projet, et leurs chemins sont ramenés à la copie locale (les erreurs de Problèmes ouvrent le bon fichier). Les fichiers tout juste enregistrés sont envoyés d'abord. L'hôte doit avoir le serveur de langage installé (par exemple `clangd`, `pyright-langserver`, `rust-analyzer`) ; Java reste sur cet ordinateur. *Paramètres › Exécution et compilation › Exécuter les outils là où se trouve le code* le désactive.

## Dev containers

- Un dossier avec `.devcontainer/devcontainer.json` (ou `.devcontainer.json`) s'ouvre dans son conteneur avec *Dev Container : rouvrir dans le conteneur* : RYTE construit le Dockerfile ou récupère l'image, démarre le conteneur avec le dossier monté sur `workspaceFolder` (par défaut `/workspaces/<dossier>`), lance `postCreateCommand` une fois, puis les serveurs de langage, les tâches et les exécutions fonctionnent dedans. *Dev Container : ouvrir un terminal dans le conteneur* y ouvre un shell. Les messages de docker vont dans Sortie.
- Clés prises en charge : `image`, `build` (`dockerfile`, `context`, `args`), `workspaceFolder`, `remoteUser` / `containerUser`, `containerEnv`, `remoteEnv`, `forwardPorts` (publiés sur 127.0.0.1), `runArgs`, `postCreateCommand`, `overrideCommand`, ainsi que `${localWorkspaceFolder}`, `${containerWorkspaceFolder}`, `${localEnv:NOM}`. Les configurations Docker Compose et les Dev Container Features ne sont pas prises en charge.
- *Dev Container : reconstruire le conteneur* supprime le conteneur et le recrée ; *Dev Container : rouvrir localement* l'arrête et refait tout tourner sur cet ordinateur. Si, à l'ouverture du dossier, son conteneur tourne déjà, RYTE le réutilise. Docker Desktop, OrbStack ou Colima est nécessaire.

## Coédition

- *Outils › Collaborer : Héberger une session…* partage le dossier ouvert et affiche l’adresse de cet ordinateur, un port et un code de session. Les autres choisissent *Collaborer : Rejoindre une session…*, saisissent l’adresse et le code, et vous acceptez chacun.
- Tout le monde tape dans le même fichier en même temps ; les modifications sont fusionnées à leur arrivée et rien de ce que tape chacun n’est perdu. Le curseur et la sélection de chacun s’affichent dans sa couleur, avec son nom au survol.
- Les fichiers ouverts chez l’hôte sont partagés aussitôt ; un invité en ouvre d’autres avec *Collaborer : Ouvrir un fichier partagé…*. Enregistrer chez un invité (Ctrl+S) enregistre le fichier de l’hôte. *Collaborer : Quitter la session* y met fin ; l’invité garde les fichiers sous forme de copies.
- La connexion n’est pas chiffrée et fonctionne sur le réseau local. Sur Internet, utilisez un tunnel SSH ou un VPN.

## Rétro-ingénierie

*Fichier › Rétro-ingénierie : ouvrir pour la rétro-ingénierie…* (ou **Rétro-ingénierie** dans le Studio Hackable, ou le bouton de l’inspecteur de binaires) demande un fichier et le processeur : x86 (16, 32 ou 64 bits), ARM, Thumb, ARM64, MIPS, RISC-V ou PowerPC. L’architecture de l’en-tête est présélectionnée ; les fichiers sans en-tête (firmware, shellcode) sont lus comme du code brut depuis le décalage 0.

- Les **fonctions** à gauche listent, comme dans IDA, toutes les fonctions trouvées dans le binaire : nom, segment, adresse de début, longueur, blocs de base et attributs (E entrée, X exportée, S symbole, L feuille, T thunk, N sans retour, R boucles). En plus du point d'entrée, des symboles et des exports, RYTE suit les appels et cherche les débuts de fonctions en arrière-plan. Filtrez par nom, adresse ou segment, triez sur n'importe quelle colonne et **double-cliquez** (ou Entrée) sur une fonction pour aller à son code.
- **Désassemblage** (Capstone) montre chaque bloc de base. Double-cliquez sur un saut ou un appel pour le suivre, **Échap** revient en arrière, **G** va à une adresse ou un nom.
- **Graphe** (**Espace**) dessine le flot de contrôle : vert pour le saut pris, rouge pour la suite. Faites glisser pour déplacer, Ctrl+molette pour zoomer.
- **Décompiler (F5)** transforme la fonction en C avec le décompilateur de Ghidra. Il tourne dans un programme séparé (`ryte-decompile`) : il peut prendre un moment sur les grosses fonctions et ne peut pas faire planter RYTE. Les types et les noms sont des suppositions (`param_1`, `uVar1`), comme dans Ghidra.
- **Chaînes** liste le texte des sections du fichier avec le nombre d’endroits qui utilisent chacune ; un double-clic va au code qui l’utilise (ou liste les endroits s’il y en a plusieurs). Le désassemblage indique la chaîne ou le nom visé par une instruction : `; "access denied"`, y compris quand ARM64 forme l’adresse avec `adrp` + `add`.
- **X** liste les références croisées vers ce qui est sous le curseur : qui appelle une fonction, saute vers une étiquette, ou lit une chaîne ou une variable globale. Entrée y va ; **Échap** revient.
- **N** renomme une fonction, une étiquette ou une adresse de données, **;** ajoute un commentaire à la ligne, **Y** définit le prototype C d’une fonction (`int check(const char *key)`) et **Maj+F1** édite les types C (structs, enums, typedefs) des prototypes. Les noms apparaissent dans la liste des fonctions, le désassemblage, le graphe et le C décompilé ; un prototype donne au C décompilé les noms et types de ses paramètres. Les types C standard (`int`, `unsigned long`, `size_t`, `double`, `uint32_t` …) sont traduits pour Ghidra ; un struct qui pointe vers lui-même (`struct node *next` dans `struct node`) n’est pas pris en charge par l’analyseur de Ghidra, et ce qu’il ne peut pas utiliser s’affiche en commentaire `// Non appliqué` au-dessus du C. Les mêmes actions sont dans *Atteindre › Rétro-ingénierie* et la palette de commandes.
- Noms, commentaires, prototypes, types et le processeur choisi sont enregistrés au fur et à mesure dans `<fichier>.ryteidb` à côté du binaire (JSON, peut aller dans Git), ou dans le dossier de données de RYTE si ce dossier n’est pas accessible en écriture. Une base illisible n’est jamais écrasée.
- **Scanner de mémoire** (*Rétro-ingénierie : Scanner de mémoire*) : trouvez une valeur dans la mémoire d’un programme en cours et affinez-la — choisissez un type (Int32/Int64/Float/Double), saisissez la valeur, une adresse de départ et une taille, **Premier scan**, puis **Scan suivant** garde les adresses dont la valeur *égale / a augmenté / a diminué / a changé / inchangé*. Double-cliquez sur un résultat pour définir une nouvelle valeur, ou cochez **Geler** pour la réécrire en continu. La lecture et l’écriture passent par le débogueur : lancez donc le programme avec le débogueur de RYTE et mettez-le en pause d’abord (aucune autorisation système supplémentaire).
- **Infos** est l’inspecteur de binaires ; **Exécuter** lance le fichier dans le terminal, **Déboguer** l’ouvre dans lldb ou gdb et **Hex** montre les octets de la fonction.
- **Émuler (Maj+F9)** exécute le code à partir de l’instruction du curseur sans lancer le programme : instructions entières x86-64 et ARM64 sur une copie de la mémoire du fichier et une pile propre. Double-cliquez sur un registre du panneau pour donner ses arguments à la fonction, puis utilisez les touches de débogage : **F7** une instruction, **F8** passe un appel, **Ctrl+F7** jusqu’au retour, **F9** jusqu’à un point d’arrêt ou au retour, **Ctrl+F2** arrête. Le journal montre ce que chaque instruction a modifié. Les appels aux fonctions importées sont ignorés et retournent 0 ; la virgule flottante, les appels système et la plupart des instructions vectorielles arrêtent l’émulation en le signalant.

*Rétro-ingénierie : décompiler un JAR ou une classe…* décompile les fichiers `.jar`, `.war` et `.class` avec **Vineflower** ou **CFR** (tous deux inclus) et ouvre les sources Java comme dossier de l’espace de travail. Il utilise le Java installé sur votre ordinateur (11 ou plus récent) ; s’il n’y en a pas, RYTE propose de l’installer (Homebrew, winget, apt ou dnf) ou indique où le trouver.

N’analysez que des fichiers que vous avez le droit d’analyser.

## Extensions, gros fichiers et mises à jour

- Les extensions peuvent apporter des grammaires TextMate (`.tmLanguage.json`) pour les langages sans définition dans RYTE, et des thèmes d’icônes de fichiers : choisissez-en un avec *Affichage › Préférences : thème d’icônes de fichiers…*.
- Les lignes plus longues que *Ligne la plus longue à colorer* (20 000 caractères) ne sont pas colorées, et les très gros fichiers sont colorés depuis le haut pendant que vous travaillez déjà : les fichiers minifiés et de plusieurs mégaoctets s’ouvrent vite.
- *Aide › Rechercher des mises à jour…* cherche une nouvelle version sur GitHub (aussi une fois par jour au démarrage ; réglage *Rechercher des mises à jour*) et ouvre la page de téléchargement. Rien n’est installé automatiquement.

# Menu Outils

Le menu **Outils** rassemble plus de 200 utilitaires. La plupart agissent sur la sélection ; sans sélection, ils utilisent le mot, la ligne ou tout le document selon l'outil. Chaque outil est aussi dans la palette de commandes (Ctrl+Maj+P) et peut recevoir un raccourci dans Raccourcis clavier.

- **Casse** : CONSTANT_CASE, dot.case, path/case, Train-Case, flatcase, casse de phrase, inverser la casse, première lettre en majuscule ou minuscule (les plus courantes sont dans Édition › Transformer).
- **Encoder / décoder** : Base64, URL, entités HTML, chaînes JSON, `\uXXXX`, hexadécimal, ROT13, échappement d'expressions régulières et décodage de JWT.
- **Hachage** : MD5, SHA-1, SHA-256, SHA-512, SHA3-256 et CRC32 de la sélection.
- **Insérer** : UUID, date et heure, horodatages Unix, nombres, chaînes et mots de passe aléatoires, Lorem Ipsum, numéros de séquence (un par curseur), nom ou chemin du fichier, bannières de commentaire ; conversion horodatage ↔ date.
- **Lignes** : trier (sans casse, naturellement avec les nombres, par longueur), mélanger, supprimer les lignes vides, numéroter, ajouter un préfixe ou un suffixe, joindre ou couper avec un séparateur, garder ou supprimer les lignes contenant un texte, supprimer les instructions de débogage (`console.log`, `print`…), compter les doublons, aligner sur `=` ou un autre texte, inverser, trier les mots, couper ou recoller les paragraphes à la règle.
- **Espaces et Unicode** : supprimer et réduire les espaces, normalisation NFC, supprimer les accents ou les caractères invisibles, pleine chasse ↔ demi-chasse, guillemets droits, codes des caractères et statistiques de la sélection.
- **JSON / CSV / XML** : mettre en forme, minifier ou trier le JSON (l'ordre des clés est conservé lors de la mise en forme), JSON → YAML, CSV ↔ JSON, CSV → tableau Markdown, TSV ↔ CSV, mettre en forme ou minifier XML et CSS, mots-clés SQL en majuscules, chaîne de requête → JSON.
- **Nombres et unités** : calculer une expression (`2*(3+4)` ou `sqrt(2)`), somme et moyenne, décimal ↔ hexadécimal / binaire / octal, px ↔ rem, couleur hexadécimale ↔ rgb().
- **Markdown** : gras, italique, barré et code, liens, images, titres, listes, listes de tâches, citations, tableaux (insertion et mise en forme) et table des matières.
- **Édition** : incrémenter ou décrémenter le nombre sous le curseur (Ctrl+Alt+= / Ctrl+Alt+-), ajouter des curseurs en fin de ligne (Maj+Alt+I), annuler le curseur (Ctrl+U), sélectionner le mot ou le paragraphe, tout supprimer à gauche ou à droite, transposer les caractères, insérer un commentaire de documentation pour la fonction en dessous (Ctrl+Alt+D), choisir une couleur, **coller depuis l'historique du presse-papiers** (Ctrl+Alt+V), coller en chaîne JSON et insérer un symbole.
- **Signets** : basculer (Ctrl+Alt+K), suivant (Ctrl+Alt+L), précédent (Ctrl+Alt+J), lister et effacer. Les signets apparaissent comme un ruban dans la marge et suivent le texte.
- **HTML et Emmet** : entourer la sélection d'une abréviation (`ul>li*` entoure chaque ligne), supprimer une balise, aller à la balise correspondante et renommer une paire de balises. Taper `>` ferme la balise, et renommer une balise ouvrante renomme la fermante pendant la frappe.
- **Navigation** : Précédent / Suivant (Alt+Gauche / Alt+Droite) parmi les endroits visités, le dernier emplacement modifié (Ctrl+K Ctrl+Q), rechercher l'occurrence suivante ou précédente de la sélection (Ctrl+F3 / Ctrl+Maj+F3), ouvrir le chemin ou le lien sous le curseur et rechercher les commentaires TODO / FIXME.
- **Onglets de l'éditeur** : fermer les éditeurs à droite ou à gauche, épingler un onglet (il reste quand on ferme les autres), déplacer les onglets, agrandir l'éditeur.
- **Fichiers** : dupliquer, renommer ou supprimer le fichier actif, nouveau fichier à partir de la sélection ou avec un langage, enregistrer sans mise en forme (Ctrl+K S), copier le nom du fichier, une référence de ligne (`chemin:ligne`) ou un bloc de code Markdown, statistiques du fichier.
- **Git** : copier le nom de la branche, copier ou ouvrir l'URL du fichier sur GitHub / GitLab, tout indexer, désindexer ou abandonner, annuler ou modifier le dernier commit, synchroniser, fetch et prune, créer, supprimer et pousser des étiquettes, fusionner, rebaser, supprimer ou renommer des branches, ajouter à `.gitignore`, le graphe des commits et l'historique d'un fichier.
- **Bascules** : activez ou désactivez rapidement les espaces, numéros de ligne, indicateurs inlay, enregistrement automatique, défilement adhérent, couleurs des crochets, suggestions inline, CodeLens, coloration sémantique, repères de retrait, décorateurs de couleur, mise en évidence des espaces de fin et des TODO, défilement machine à écrire, mise en forme à l'enregistrement, fermeture automatique des balises, modification liée des balises, nombre de mots et lecture seule.

**Décorations** (Paramètres › Éditeur) : les couleurs `#hex` et `rgb()` sont soulignées dans leur couleur, TODO / FIXME / NOTE sont mis en évidence dans les commentaires, les espaces de fin peuvent être ombrés, les repères de retrait peuvent être arc-en-ciel et le défilement machine à écrire garde la ligne du curseur au milieu.

# Kits de développement

Les boutons à droite de `</>`, en haut, ouvrent ces onglets. Chacun a aussi une commande dans la palette de commandes.

- **Atelier API** : ouvre un fichier OpenAPI / Swagger (YAML ou JSON ; le fichier ouvert est utilisé s'il en est un), un point de terminaison GraphQL (son schéma est obtenu par introspection) ou un serveur gRPC (via `grpcurl`, par réflexion du serveur ou un fichier `.proto`). Choisissez une opération : la méthode, l'URL, les en-têtes et un corps d'exemple sont remplis depuis la description. **Démarrer le serveur fictif** répond à chaque opération avec sa réponse d'exemple sur `127.0.0.1` (port 4010 par défaut), pour faire tourner un front-end avant que le back-end n'existe.
- **Carte du code** : les classes et leurs classes de base, une liste d'appels avec appelants et appelés en graphe, les dépendances des fichiers d'après les includes et imports, la complexité des fonctions (branches comptées ; au-delà de 10 en jaune, de 20 en rouge) et les fonctions qui semblent inutilisées. Elle lit le texte source, c'est donc une estimation : les fonctions de même nom sont fusionnées et les appels par pointeur ou réflexion ne sont pas vus. Double-cliquez pour aller au code ; Ctrl+molette zoome un graphe.
- **Test de charge** : envoie des requêtes depuis 1 à 200 utilisateurs simultanés pendant jusqu'à 10 minutes et trace en direct les requêtes par seconde, le temps de réponse et les erreurs, puis donne la médiane, les 90 % et 99 % des temps de réponse et les codes d'état. Les serveurs hors de cet ordinateur et de votre réseau local demandent d'abord une confirmation. Ne testez que les serveurs que vous gérez ou que vous êtes autorisé à tester.
- **Éditeur de traductions** : ouvre les fichiers `.json`, `.arb`, `.po` et Qt `.ts` en un seul tableau, avec les autres langues voisines du fichier. Les traductions manquantes sont signalées ; **Manquantes seulement** masque le reste. **Compléter les manquantes avec l'IA** traduit jusqu'à 40 chaînes manquantes de la colonne choisie avec le modèle du chat IA ; vérifiez-les, puis enregistrez. Les fichiers inchangés sont réécrits à l'octet près.
- **Tâches planifiées** : saisissez une expression cron pour la lire en clair et voir les cinq prochaines exécutions. Modifiez sous forme de tableau la crontab de cet ordinateur ou d'un hôte SSH (Outils › Machines distantes) et enregistrez-la, listez les minuteurs systemd (Linux) et ouvrez leurs fichiers d'unité.
- **Dépendances** : liste les paquets de `package.json` (avec le fichier de verrouillage), `requirements.txt`, `pyproject.toml`, `Cargo.toml`, `go.mod`, `vcpkg.json` et `FetchContent` de CMake. **Vérifier en ligne** interroge les registres de paquets sur les licences et les dernières versions, et osv.dev sur les vulnérabilités connues (seuls les noms et versions sont envoyés) ; les paquets vulnérables passent en rouge et les obsolètes en jaune. **Exporter le SBOM…** enregistre un fichier CycloneDX 1.5 JSON.
- **Enregistrement de l'écran** : enregistre la fenêtre de RYTE ou la zone d'édition à 10 images par seconde pendant jusqu'à 2 minutes ; appuyez à nouveau sur le bouton pour arrêter et enregistrer en GIF ou MP4. Nécessite `ffmpeg`. Seule la fenêtre de RYTE est capturée, pas les autres applications.

# Comparer des fichiers

L'éditeur de différences affiche deux versions côte à côte en surlignant les lignes et caractères modifiés ; F7 et Maj+F7 passent à la modification suivante et précédente. Le côté droit est modifiable quand c'est un fichier. Ouvrez-le depuis :

- Fichier › **Comparer** : le fichier actif avec sa version enregistrée (Ctrl+K D), avec le presse-papiers (Ctrl+K C) ou avec un autre fichier.
- Contrôle de code source : cliquez sur un fichier modifié (arbre de travail ou indexé).
- Explorateur : *Sélectionner pour comparer* et *Comparer avec '…'* ; entrées de la chronologie.

*Éditeur de différences › Ignorer les espaces de début et de fin* masque les modifications d'espaces uniquement.

# Raccourcis clavier

**Ctrl+K Ctrl+S** ouvre l'éditeur de raccourcis clavier. Recherchez par nom de commande ou par touche, ou cliquez sur **Enregistrer les touches** et appuyez sur une combinaison pour voir ce qui l'utilise. Double-cliquez sur une commande (ou clic droit › Modifier la combinaison de touches) et appuyez sur jusqu'à deux combinaisons comme Ctrl+K Ctrl+X ; les conflits s'affichent avant validation. Le clic droit permet d'ajouter, supprimer ou réinitialiser une combinaison, ou de copier l'ID de la commande. Vos combinaisons sont enregistrées dans `keybindings.json` (*Ouvrir les raccourcis clavier (JSON)*), au même format que VS Code ; un `-` devant la commande supprime une touche intégrée.

# Historique local

À chaque enregistrement, RYTE conserve une copie du fichier. La section CHRONOLOGIE de l'Explorateur liste ces copies avec les commits Git du fichier : cliquez pour comparer, clic droit pour restaurer ou supprimer l'historique. Le nombre de copies et la taille maximale des fichiers sont dans Paramètres › Fichiers (*Historique local*).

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

- **Atteindre la déclaration**, **Atteindre la définition de type** et **Atteindre les implémentations** (Ctrl+F12) sont dans le menu Atteindre et le menu contextuel de l'éditeur.

**Coloration sémantique, indicateurs inlay et CodeLens** : avec un serveur de langage, les noms sont colorés selon ce qu'ils sont (types, fonctions, macros, symboles obsolètes barrés), les noms de paramètres et les types déduits apparaissent dans le code sous forme de petits indicateurs gris, et des CodeLens (références, implémentations, exécuter) apparaissent après les déclarations : cliquez pour les utiliser. **Hiérarchie des appels et des types** : *Atteindre › Afficher la hiérarchie des appels* (Maj+Alt+H) liste les appelants de la fonction sous le curseur dans le panneau *Hiérarchie* ; le bouton passe aux appels qu'elle effectue. *Afficher la hiérarchie des types* fait de même pour les supertypes et sous-types. *Atteindre le symbole dans l'espace de travail…* (Ctrl+T) recherche tous les symboles connus du serveur de langage. Chacun peut être désactivé dans Paramètres › Éditeur.

## IntelliSense

La liste de suggestions s'ouvre pendant la frappe (ou avec Ctrl+Espace) et **correspond de façon souple** : tapez les lettres d'un nom dans l'ordre — `gEBI` trouve `getElementById`, `calT` trouve `calculateTotal`. Les lettres correspondantes sont mises en évidence et la meilleure correspondance vient en premier.

- Une icône indique la nature de chaque suggestion : **m** méthode, **f** fonction, **v** variable, **C** classe, **I** interface, **k** mot-clé, **s** extrait, **p** propriété, etc.
- Le panneau à côté de la liste montre la signature et la documentation de l'élément sélectionné ; Ctrl+Espace l'affiche ou le masque.
- **Tab** ou **Entrée** insère la sélection ; Échap ferme la liste. Les caractères indiqués par le serveur de langage (comme `.` ou `(`) l'insèrent aussi et sont tapés après.
- Les suggestions qui nécessitent une importation ajoutent aussi la ligne d'importation (importation automatique).
- La suite de la suggestion sélectionnée apparaît en gris dans l'éditeur (*Aperçu de la suggestion*) ; *Sélection de suggestion* peut choisir la plus récemment utilisée.
- Dans une chaîne qui ressemble à un chemin (`"./"`, `"../src/"`), les fichiers et dossiers de cet emplacement sont suggérés.
- Sans serveur de langage, RYTE suggère les noms des fichiers ouverts du même langage en devinant s'il s'agit d'une fonction, d'une classe, d'une variable ou d'une propriété ; après `.`, les membres viennent en premier.

Des serveurs de langage sont désormais disponibles pour JavaScript et TypeScript (typescript-language-server), HTML, CSS / SCSS et JSON (vscode-langservers-extracted), Bash, YAML, PHP (Intelephense) et Dockerfile — ils nécessitent Node.js — ainsi que pour Go (gopls, nécessite Go), Rust (rust-analyzer), Lua (lua-language-server), et Swift, Dart et Zig quand leurs outils sont installés. Comme les autres, ils sont cherchés dans le PATH ou téléchargés à la première utilisation.

**Afficher la définition** (Alt+F12) montre la définition dans un cadre sous la ligne sans quitter le fichier ; Entrée l'ouvre, Échap ferme le cadre. **Mettre en forme la sélection** (Ctrl+K Ctrl+F) et **Organiser les importations** (Maj+Alt+O) utilisent le serveur de langage.

## Suggestions inline

Pendant la frappe, RYTE affiche la suite probable en **texte fantôme gris** après le curseur :

- **Tab** l'accepte, **Ctrl+Droite** accepte le mot suivant, **Échap** la masque.
- **Alt+]** et **Alt+[** passent d'une suggestion à l'autre quand il y en a plusieurs (affiché 1/3) ; **Alt+\\** en demande une immédiatement.
- Taper les mêmes caractères garde la suite de la suggestion.

Les suggestions viennent du code lui-même, sans internet : une ligne qui répète un motif voisin avec les noms changés (avec `user.age = 4;` au-dessus, taper `user.email =` suggère ` 4;`), des blocs entiers qui se répètent et un petit modèle appris à partir des fichiers ouverts. Les serveurs de langage qui proposent des complétions inline sont aussi interrogés.

**Suggestions par IA (facultatif)** : *IA : Choisir le modèle des suggestions inline…* (aussi dans le menu ⋯ du chat IA) choisit le fournisseur et le modèle des suggestions de l’IA, séparément du chat : n’importe quel fournisseur du chat IA (Anthropic, OpenAI, Google AI Studio, OpenRouter, NVIDIA NIM, xAI, Ollama ou un fournisseur ajouté), avec la liste des modèles chargée depuis le fournisseur. Un petit modèle rapide convient le mieux. Le code autour du curseur est envoyé à ce fournisseur ; Ollama s’exécute sur votre ordinateur, et les modèles de code fill-in-the-middle reçoivent aussi le code après le curseur. Les suggestions de l’IA apparaissent après une courte pause, en premier.

**Activer ou désactiver la saisie semi-automatique** : *Paramètres › Éditeur : suggestions › Saisie semi-automatique* (ou *Basculer la saisie semi-automatique* dans la palette, ou les cases du même dialogue) désactive d’un coup la liste de suggestions pendant la saisie, le texte fantôme et la complétion avec Tab ; Ctrl+Espace et Alt+\\ fonctionnent toujours à la demande.

## Moteur de complétion hors ligne

Sans serveur de langage — et avec lui — le moteur de complétion de RYTE analyse le code : les portées autour du curseur, les types déclarés et déduits, les membres des classes et des conteneurs standard, et les déclarations de tous les fichiers du dossier (indexés en arrière-plan et mis en cache entre les sessions). Il fonctionne hors ligne, sans IA ni GPU, et vise les ordinateurs portables ordinaires.

- **Liste de suggestions** : variables, paramètres et membres visibles d'abord, noms dont le type convient en haut (`int total = |` préfère les variables int), déclarations du projet, mots-clés. Après `.`, `->` ou `::`, seulement les membres.
- **Texte fantôme** (Tab accepte) : la ligne suivante d'une série (`to.x = from.x;` `to.y = from.y;` → `to.z = from.z;`), une ligne écrite comme une précédente avec les noms échangés, des lignes du projet qui commencent pareil, et du code généré : boucles sur des collections (`for` → `for (const auto &item : items) {`), vérifications après des valeurs pouvant être nulles et des erreurs Go (`if err != nil { return 0, err }`), `switch` sur toutes les valeurs d'une énumération, la valeur à `return`, blocs `try`, accesseurs, mutateurs, constructeurs, l'affectation de champ suivante d'un constructeur et les corps de méthodes C++ déclarées dans l'en-tête mais pas encore définies (tapez `Classe::`).
- **Tab** après un mot le complète avec le meilleur nom du moteur quand aucun serveur de langage ne tourne.
- **Survol** : sans serveur de langage, poser la souris sur un nom montre sa déclaration, son type déduit et son commentaire de documentation ; les problèmes à cet endroit apparaissent en haut.
- Il apprend les suggestions que vous acceptez et rejetez (stockées seulement sur cet ordinateur, jamais un texte qui ressemble à une clé ou un mot de passe). *Complétion : Effacer les suggestions apprises*, *Complétion : Afficher l'état du moteur* (profil, index, latence), *Complétion : Reconstruire l'index du projet*.
- **Paramètres › Éditeur : Moteur de complétion** : liste, texte fantôme, génération de code, prédiction de lignes, code du projet et apprentissage activables ; confiance minimale du texte fantôme ; fichiers exclus de l'index ; profil de performance (Automatique choisit Eco, Balanced ou Full selon la mémoire et descend d'un cran quand la complétion ralentit).

Langages : C, C++, Objective-C, Java, C#, Kotlin, Swift, Dart, PHP, JavaScript, TypeScript, Python et Rust sont analysés avec les types ; Go, Lua et Ruby avec les déclarations seulement ; les autres langages ont la complétion par mots.

## Langages et extraits

La coloration couvre plus de 350 langages. Changez le langage du fichier avec Ctrl+K M ou en cliquant sur le langage dans la barre d’état. Les extraits apparaissent dans les suggestions et se développent avec Tab.

Après l'insertion d'un extrait, **Tab** et **Maj+Tab** passent d'un espace réservé à l'autre (`$1`, `$2` … `$0`) et **Échap** quitte l'extrait ; un espace réservé utilisé plusieurs fois change partout à la fois, et les choix `${1|a,b|}` ouvrent une liste. Les extraits peuvent utiliser des variables comme `$TM_FILENAME`, `$TM_SELECTED_TEXT`, `$CLIPBOARD`, `$CURRENT_YEAR` et `$UUID`.

**Complétion avec Tab** : sans liste de suggestions ouverte, Tab après un mot insère la meilleure correspondance — un préfixe d'extrait exact, sinon une suggestion du serveur de langage, un mot proche dans le fichier ou un mot-clé (*Éditeur › Complétion avec Tab* : meilleure suggestion / extraits uniquement / désactivé).

**Vos propres extraits** : placez des fichiers d'extraits VS Code dans le dossier `snippets` à côté de `settings.json` — `<langage>.json`, ou `*.code-snippets` avec un `"scope": "cpp,python"` facultatif — ou dans le dossier `.vscode` du projet. Les modifications sont prises en compte en quelques secondes. *Fichier › Configurer les extraits utilisateur* ouvre ou crée ces fichiers : un par langage, un fichier `.code-snippets` global ou un pour le projet.

RYTE fournit environ 470 extraits pour une quarantaine de langages : C, C++, C#, Java, Kotlin, Python, JavaScript, TypeScript, React (JSX / TSX), Go, Rust, Swift, Dart, Lua, Ruby, PHP, shell, PowerShell, HTML, CSS, SCSS, SQL, Markdown, Dockerfile, CMake, YAML, Vue et d'autres. Préfixes courants : `for`, `forr`, `while`, `if`, `ifelse`, `switch`, `try`, `fn` / `def` / `func`, `class`, `main`, `import`, `log` / `print`, `test`. Tapez le préfixe, appuyez sur Tab, puis utilisez Tab pour passer d'un espace réservé à l'autre.

# Exécuter et compiler

- **F5** démarre le débogage (ou continue en pause). **Ctrl+F5** exécute sans débogage. **Ctrl+Shift+B** compile le projet.
- RYTE détecte le système de compilation du dossier : CMake (avec Ninja si disponible), Gradle (Groovy et Kotlin DSL), Maven, .NET et Python. La vue **Projet** affiche les outils détectés et les tâches Gradle.
- **Exécuter le fichier actuel** compile et exécute un seul fichier : C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust et d’autres.
- La sortie s’affiche dans le terminal. Type et dossier de compilation, arguments CMake/Gradle, norme C++ et options du compilateur : Paramètres › Exécution et compilation.

- **Tâches** : Terminal › Exécuter la tâche… exécute une tâche de `.vscode/tasks.json` (format VS Code : `command`, `args`, `options.cwd`, `env`, réglages par système, variables comme `${workspaceFolder}` et `dependsOn`). La tâche de génération par défaut se lance avec Ctrl+Shift+B et la tâche de test par défaut avec *Exécuter la tâche de test*. *Configurer les tâches…* crée le fichier. Le `problemMatcher` d'une tâche (`$gcc`, `$msCompile`, `$tsc`, `$eslint-stylish`, `$rustc`, `$python`, `$javac`, `$kotlinc`, `$go`, `$cmake` ou vos propres expressions `pattern`, sur plusieurs lignes avec `loop`) transforme sa sortie en problèmes : ils apparaissent dans le panneau Problèmes, soulignés dans l'éditeur et en noms de fichiers rouges ou jaunes. Sans détecteur, la sortie des exécutions, compilations et tâches est quand même analysée pour les erreurs de compilation courantes (*Problèmes › Problèmes dans la sortie*).
- **Erreurs expliquées** : chaque erreur trouvée dans la sortie d'Exécuter, des compilations et des tâches reçoit, dans le panneau Problèmes (et dans l'infobulle de son soulignement), des lignes **Paquet** (la cible CMake de votre projet, le paquet Cargo / npm / Python / Go, ou la bibliothèque : site-packages, node_modules, module Qt, Homebrew, registre Cargo, le SDK), **Où** elle s'est produite et **Correction**. Une erreur levée dans une bibliothèque est soulignée sur la ligne de votre code qui y a mené (votre dernière trame de traceback ou de pile, l'`#include` ou l'utilisation du modèle). Un paquet Python / npm / Rust / Go / Java, un en-tête Qt ou un paquet CMake manquant indique quoi installer ou ajouter (`pip install`, `npm install`, `cargo add`, `go get`, `find_package` / `target_link_libraries`). Les symboles non définis à l'édition des liens sont soulignés sur la ligne `add_executable` / `add_library` de la cible dans CMakeLists.txt. Les traces de pile Node.js sont lues aussi.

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

Le terminal (Ctrl+`) est un vrai terminal : une pseudo-console (ConPTY) sous Windows et un pseudo-terminal sous macOS exécutant votre shell — PowerShell sous Windows et votre shell de connexion (zsh) sous macOS par défaut, ou tout shell défini dans *Terminal › Shell*. Les programmes plein écran (vim, htop, less), les couleurs, la souris, la saisie IME et les caractères larges fonctionnent comme dans un terminal normal. Sélectionnez pour copier (Ctrl+Maj+C / ⌘C), collez avec Ctrl+Maj+V / ⌘V, et Ctrl/⌘+clic sur un chemin (`src/main.cpp:12:5`) ou une adresse web pour l'ouvrir. Avec l'intégration du shell (zsh, bash, PowerShell), RYTE suit le dossier courant et sait quand les commandes se terminent. *Terminal › Type de terminal* revient à l'exécuteur de commandes simple.

Ouvrez plusieurs terminaux avec **Ctrl+Shift+`** (Nouveau terminal) et divisez-en un avec **Ctrl+Shift+5**. La liste de droite permet de changer de terminal ; clic droit pour le renommer ou le tuer. Les exécutions, compilations et tâches n'écrivent jamais dans votre shell : chacune s'exécute dans son propre terminal, affiche le code de sortie à la fin, et ce terminal est réutilisé par l'exécution suivante (appuyez sur une touche dedans pour ouvrir un shell).

# Contrôle de code source (Git)

La vue Contrôle de code source (Ctrl+Shift+G) affiche les modifications indexées et les modifications :

- Cliquez sur un fichier pour voir le diff. Clic droit pour indexer, désindexer ou annuler.
- Tapez un message et appuyez sur Ctrl+Entrée ou **Valider**. Si rien n’est indexé, *Tout valider* indexe tout d’abord (commit intelligent).
- Le menu des branches change ou crée une branche. Tirer, Pousser et Récupérer sont en haut ; les dépôts distants peuvent être ajoutés ou modifiés.
- Clonez un dépôt avec Fichier › Cloner un dépôt Git…
- Les lignes modifiées sont marquées dans la marge : ajoutées, modifiées et supprimées.

Récupération automatique, tirage avec rebase, avertissement de longueur du message et plus : Paramètres › Git.

- **Blame** : la ligne du curseur affiche qui l'a modifiée en dernier, quand, et le message du commit (*Git › Annotations Blame*, à basculer avec *Git : Afficher/masquer les annotations Blame*).
- **Remise (stash)** : menu Git › Remiser, Remiser (avec les fichiers non suivis), Appliquer et supprimer la dernière remise, et Appliquer / Appliquer et supprimer / Supprimer une remise… pour en choisir une. *Git : Extraire vers…* passe à une branche ou en crée une.
- **Conflits de fusion** : les blocs en conflit sont surlignés avec *Accepter la modification actuelle | Accepter la modification entrante | Accepter les deux modifications | Comparer les modifications* au-dessus. Le menu Git accepte aussi tout un côté et passe au conflit suivant ou précédent.
- Cliquez sur un fichier modifié pour l'ouvrir dans l'éditeur de différences.
- Cliquez sur la branche (par exemple `main*`) dans la barre d’état pour voir les fichiers modifiés avec les lignes ajoutées et supprimées ; cliquez sur l’un d’eux pour ouvrir ses différences.

# Recherche

Rechercher (Ctrl+Shift+F) parcourt tous les fichiers du dossier. Activez la casse et les expressions régulières, et limitez à des fichiers comme `*.cpp, *.h`. Les résultats sont groupés par fichier ; cliquez pour ouvrir à la bonne ligne. Dossiers exclus, nombre maximal de résultats et taille maximale : Paramètres › Recherche.

Cliquez sur la flèche à gauche du champ de recherche (ou Ctrl+Shift+H) pour **remplacer dans les fichiers**. Les expressions régulières peuvent utiliser des groupes `$1`. Remplacez un résultat, tout un fichier ou tout ; les fichiers ouverts sont modifiés dans l'éditeur (une seule annulation) et le texte non enregistré est aussi recherché. *Mot entier* et le champ *fichiers à exclure* affinent la recherche.

**Éditeur de recherche** : *Ouvrir dans l'éditeur* (le bouton à côté du titre RECHERCHER) ou *Affichage › Nouvel éditeur de recherche* (Ctrl+Shift+J) affiche les résultats dans un onglet avec des lignes de contexte autour de chaque correspondance. Modifiez-y la requête, les fichiers à inclure et le contexte, puis appuyez sur Entrée pour relancer ; double-clic, Entrée ou F12 sur une ligne l'ouvre. Enregistrez l'onglet en fichier `.code-search` pour garder la recherche et la relancer plus tard. Clic droit sur un dossier de l'explorateur › *Rechercher dans le dossier…* limite la recherche à ce dossier (les motifs comme `./src/**` fonctionnent partout).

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

Avec un fichier Markdown ouvert, Ctrl+Shift+V ouvre un aperçu en direct à côté. Police, taille et marges : Paramètres › Markdown. Collez une capture d’écran ou déposez des images dans un fichier Markdown pour les enregistrer dans un dossier `assets/` à côté et insérer des liens `![](assets/…)` (*Markdown › Dossier d’images*).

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
- **Couleurs de syntaxe par langage** : donnez à un langage ses propres couleurs de mots-clés, chaînes, commentaires… ; les autres gardent les couleurs générales.
- **Pack de langue** (*Modifier les textes…* ou *Préférences : Modifier le pack de langue…*) : modifiez n'importe quel texte de l'interface de RYTE dans votre langue. Votre formulation est gardée dans un fichier à part, les mises à jour ne l'écrasent jamais ; exportez-la ou importez-la pour la partager.

Enregistrez un thème pour le garder, importez-le ou exportez-le en JSON pour le partager. Thème de couleur… (Ctrl+K Ctrl+Shift+T) change rapidement de thème. Un clic sur une pastille ouvre le sélecteur de couleur de RYTE : glissez dans le carré pour la saturation et la luminosité, utilisez les barres pour la teinte et l’opacité, saisissez une valeur hexadécimale ou RGBA, choisissez parmi les couleurs du thème ou récentes, ou prélevez une couleur n’importe où à l’écran avec la pipette.

# Paramètres

Paramètres (Ctrl+,) liste toutes les options par catégorie. Tapez dans la zone de recherche pour en trouver une par nom, clé ou description ; tapez `@modified` pour ne voir que ce que vous avez changé. Chaque paramètre modifié a un point et un bouton de réinitialisation.

- **Portée par langage** : choisissez un langage en haut pour modifier des paramètres uniquement pour lui (par exemple une autre taille de tabulation pour Python).
- **settings.json** : tous les paramètres sont stockés dans un fichier JSON modifiable directement (*Ouvrir settings.json*) ; les changements s’appliquent dès l’enregistrement.
- La molette fait défiler la page au lieu de modifier les champs numériques, curseurs et listes (*La molette modifie les valeurs* le réactive).
- **Langue d’affichage** : English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский et Português (Brasil). RYTE redémarre pour l’appliquer.

La liste complète des paramètres, avec description et valeur par défaut, se trouve à la fin de cette aide.

**Paramètres de l'espace de travail** : un dossier peut avoir son propre `.vscode/settings.json` (et un fichier `.code-workspace` son bloc `"settings"`), comme dans VS Code. Ces valeurs remplacent vos paramètres utilisateur pour ce dossier, y compris les blocs de langage `"[python]": { … }`. *Fichier › Ouvrir les paramètres de l'espace de travail (JSON)* crée le fichier.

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

# Extensions

Les extensions ajoutent à RYTE des commandes, raccourcis, menus, paramètres, thèmes de couleurs, extraits, langages, serveurs de langage, vues de la barre latérale, éléments de barre d'état et pages web. Elles utilisent le même format et les mêmes noms d'API que les extensions VS Code. **RYTE n'est livré avec aucune extension** : la vue Extensions (Ctrl+Shift+X) reste vide tant que vous n'ajoutez pas les vôtres.

- **Installer** : dans la vue Extensions ou le menu *Extensions*, *Installer depuis un fichier* (.rytex ou .vsix), *Installer depuis un dossier* ou *Installer depuis un lien de téléchargement* (un .rytex que vous avez publié, par exemple sur GitHub). Depuis un script : `RYTE --install-extension fichier.rytex`, `--uninstall-extension publisher.name`, `--list-extensions`.
- **Gérer** : la roue dentée à côté d'une extension l'active ou la désactive, la recharge, la désinstalle ou ouvre ses paramètres. Cliquez sur une extension pour sa page : README, ce qu'elle apporte, journal des modifications et son journal.
- **Créer la vôtre** : *Extensions › Nouvelle extension…* crée une extension prête à l'emploi depuis un modèle (commande, thème de couleurs, extraits, prise en charge d'un langage, panneau webview, arborescence, fonctionnalités de langage, serveur de langage). Elle est chargée depuis son dossier et se recharge à chaque enregistrement ; les erreurs s'affichent en notification et dans *Sortie › Hôte d'extensions*. `types/ryte.d.ts` propose toute l'API pendant la saisie.
- **Partager** : *Extensions › Empaqueter l'extension…* crée un fichier `.rytex` que d'autres installent avec *Installer depuis un fichier*.
- **Code** : les extensions s'exécutent dans un processus séparé (`ryte-exthost`) : une extension défaillante ne peut pas figer RYTE. `require('ryte')` (ou `require('vscode')`) donne l'API ; le JavaScript moderne fonctionne, les modules Node.js autres que `path`, `os` et `events`, non.
- **Éditeurs Studio** : avec `ryte.studio`, une extension peut lire en JSON le document, la feuille, les diapositives, la scène 3D, le dessin, le son, la vidéo ou l’image ouverts et les modifier par opérations (chaque modification est une étape d’annulation), ajouter des fonctions de tableur écrites en JavaScript (`registerSheetFunction`), ajouter des outils qui apparaissent dans *Studio : lancer un outil d’extension…* (`registerProcessor`), suivre les modifications (`onDidChange`), créer et ouvrir des fichiers, changer de Studio et ajouter des règles de feuille de style ou un titre à la fenêtre de RYTE. Tout ce qu’elle a ajouté disparaît quand l’extension s’arrête. Voir `docs/EXTENSION-STUDIO-API.md`.
- **Autorisations** : avant qu'une extension se connecte à Internet, exécute un programme ou touche des fichiers hors de l'espace de travail, RYTE vous le demande. Paramètres › Extensions désactive l'exécution des extensions ou change ce comportement. *Paramètres › Extensions › Accès complet pour les extensions* laisse toutes les extensions faire tout cela sans demander — seulement pour des extensions de toute confiance.

## Flux de travail avancés

- **Nœuds de jeu** : dans **Graphe logique**, ajoutez événements, conditions et actions. Reliez les sorties ; vrai/faux crée des branches. Double-cliquez pour modifier, glissez dans le vide pour déconnecter. Le graphe est enregistré dans la scène et fonctionne dans l’éditeur et les exports HTML/bureau.
- **Enregistrement natif** : **Natif : Enregistrer un programme…** utilise rr sous Linux. Replay ouvre le dossier, le retour envoie `reverse-stepi`. Export/Import utilise des archives `.trace` natives, distinctes des traces JSON Python. rr, processeur et noyau compatibles sont requis.
- **Natif : Remplacer une fonction à chaud…** recompile C/C++/Rust à l’enregistrement et remplace une fonction exportée via LLDB. Indiquez PID, symbole (`image!symbole` pour une bibliothèque) et options. Appels actifs, entrées trop courtes et structures incompatibles sont refusés. La migration POD exige `.ryte/hot-reload-state.json` et des pointeurs enregistrés sans alias inconnus ; les champs pointeurs ne sont pas devinés. C# utilise `dotnet watch`. **Natif : Arrêter le rechargement à chaud** arrête la surveillance. Les droits de débogage système restent nécessaires.
- **Tracé : Tracer la sélection** affiche `vec3(r*cos(x),r*sin(x),h*x)`, `ray(0,0,0,dx,dy,dz)` et les composantes `bezier(u,a,b,c,d)`. Les coefficients deviennent des curseurs ; glissez pour tourner en 3D. `x` : −10…10, `u` : 0…1, angles en radians. `length3`, `dot3`, `raySphere`, `rayPlane` calculent valeurs vectorielles et intersections.
- **GPU : Capturer un profil source…** nécessite NVIDIA Nsight Compute, son module Python et les lignes du noyau. Choisissez programme, arguments et dossier SDK. Les mesures colorent les fichiers ouverts ; CSV accepte File/Line/Metric/Unit/Value. Échantillons/cycles conservent leur unité, sans fausses nanosecondes. Capture CUDA, pas toutes les API graphiques.
- **AST du compilateur** dans Code Map utilise Clang/`compile_commands.json`. La vue 3D souligne appelants transitifs et lecteurs de données, les pointillés montrent les dépendances. Les limites statiques et troncatures sont signalées.
- Hôte **Collaborer : Partager l’éditeur ou le débogueur…**, invité **Collaborer : Ouvrir la vue partagée**. Le contrôle pointeur/molette et débogueur exige un accord distinct. Arrêter le partage révoque l’accès. Jusqu’à 10 images/s, pas de contrôle bureau sans latence.
- **Bac à sable SQL** exécute le SQLite sélectionné en direct, lecture seule, Python 3, 1 000 lignes/cinq secondes maximum. Ouvrir une base choisit le fichier. Dans API Workbench, collez le schéma dans Body et **Simuler un schéma JSON** crée un endpoint local selon méthode/chemin. Les règles complexes exigent exemples/valeurs par défaut.
- **Espace de travail : Exécuter une commande dans chaque dossier…** lance un terminal par dossier ; **Espace de travail : Arrêter les terminaux du groupe** arrête ce groupe. **Terminal : Commandes favorites…** conserve les chaînes, une commande par ligne, arrêt à l’échec. **Fichiers : Modifiés récemment…** liste les changements ; Sessions conserve les onglets. Les symboles regroupent serveurs prêts et dossiers configurés.
- **Mettre à jour et tester** vérifie la commande, sauvegarde manifestes/verrous et lance les tests détectés après succès. Sans tests, compatibilité non vérifiée. **Vérifier avant d’enregistrer** vérifie facultativement erreurs, restes et secrets masqués. **Changer le port du projet…** modifie les PORT de `.env` ; redémarrez le serveur.

Détails et limites : `docs/ADVANCED-TOOLS.md`, `docs/GAME-ENGINE.md`, `docs/COLLABORATION.md`.

Vous pouvez aussi quitter depuis le menu Lab en haut. **Quitter la session** dans la fenêtre WebRTC ou la confirmation d’hébergement termine la connexion et révoque le contrôle de la vue partagée. Après la connexion, **Fermer** ferme uniquement la fenêtre.

- **Quitter la session** — macOS: **⌘⌥⇧E** · Windows/Linux: **Ctrl+Alt+Shift+E**

## Compléments de la mise à jour

- **Scanner mémoire :** Int64 préserve toute la plage des entiers signés 64 bits lors de la saisie et des modifications. Les données little-endian nécessitent un adaptateur de débogage en pause avec lecture/écriture mémoire. Une région est limitée à 1 Mio ; les octets finaux illisibles sont exclus. Réinitialiser, changer de type ou terminer le débogage supprime les valeurs figées ; reprendre suspend les écritures. Les requêtes sont regroupées pour ne pas saturer l’adaptateur.
- **Shader :** `.ryshader` ouvre l’éditeur Dev et figure parmi les ressources. Suppr retire les nœuds et leurs liens ; glisser une entrée dans le vide la déconnecte. Annuler/Rétablir restaure modifications, déplacements et liens. Un graphe invalide vide l’export de code ; un fichier endommagé ne peut pas être écrasé. L’aperçu nécessite un contexte OpenGL compatible. Édition et export GLSL restent utilisables sans aperçu GPU.
- **Débat IA (CLI) :** Dans une session, ouvrez **Collaborate: AI Debate…**. Choisissez Claude Code, Codex CLI ou Gemini CLI et un modèle ; le modèle par défaut utilise le réglage de la CLI. **Connecter le compte** ouvre la connexion officielle dans le terminal et réutilise une session CLI existante. L’hôte démarre avec un sujet ; les invités choisissent leur CLI et acceptent avec **Rejoindre avec mon IA**. Chaque ordinateur produit de vraies réponses localement. Les identifiants ne sont pas échangés et aucune clé API n’est demandée ici. Quotas et coûts dépendent de la CLI et du fournisseur. Le fichier est facultatif, désactivé par défaut, jusqu’à 6000 caractères. Sujet, contexte et réponses vont aux participants et fournisseurs CLI. Les requêtes utilisent un dossier temporaire vide et le mode planification/lecture seule, avec la configuration CLI existante. Arrêter, refuser, fermer ou déconnecter termine aussi le processus CLI ; l’édition collaborative continue. 2 à 6 personnes (WebRTC : deux), 12 interventions maximum ; accord 2 minutes, intervention 5 minutes. Nécessite le streaming non interactif et l’accès au modèle. Détails : `docs/COLLABORATION.md`.

La recherche des CLI réutilise brièvement ses résultats. Après une installation, Connecter le compte ou Vérifier la connexion actualise immédiatement la recherche. Les sorties sont regroupées pour garder l’interface réactive ; la dernière sortie est intégrée avant la fin.

## Collaboration Unity (macOS et Windows)

Utilisez la même version de Unity et fermez-le au premier transfert. L’hôte ouvre le projet et lance la session ; chacun ouvre **Collaborate: Unity Project…**. L’hôte connecte le projet ; l’invité choisit un dossier vide ou une copie, puis connecte et synchronise. Assets, Packages, ProjectSettings et .meta sont partagés ; Library/Temp restent locaux. C# permet la coédition. Scènes/prefabs/images : réserver, modifier/enregistrer, publier la sélection. En conflit, choisir la copie de l’hôte ou la locale. Les réservations protègent la publication, pas l’Inspector Unity. Sauvegardes : `.ryte-unity/recovery`. Fermer laisse la synchronisation active ; Arrêter ou Quitter la termine. Limites : 10 000 fichiers, 64 Mio chacun, 2 Gio au total. Pas d’édition simultanée d’objets. Détails : `docs/UNITY-COLLABORATION.md`.


## Paramètres de collaboration

Les commandes d’hébergement et de connexion ouvrent une fenêtre commune. Dans Connexion, choisissez Code général, Unity ou Unreal Engine, Hôte/Rejoindre, TCP/WebRTC, nom et dossier. Les invités TCP saisissent aussi l’adresse et le code. Après approbation, Synchronisation du projet connecte le profil ; les invités cliquent sur Synchroniser pour télécharger. Unity préserve les .meta ; Unreal partage .uproject, Config, Content, Source, Plugins, Build et Shaders sans caches générés. Utilisez les mêmes versions ou associations du moteur et réservez scènes, cartes et ressources binaires avant publication. Dans Débat AI, choisissez votre CLI authentifiée et modèle ; chaque personne accepte sa participation. Fermer annule la participation AI locale mais conserve une session établie. Quitter la session la termine. Une paire réelle Mac/Windows avec Unreal Editor n’a pas été validée.
