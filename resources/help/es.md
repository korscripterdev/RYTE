# Primeros pasos

RYTE es un editor de código nativo. Todo viene integrado: no hay extensiones que instalar.

- **Abrir una carpeta**: Archivo › Abrir carpeta… (Ctrl+K Ctrl+O), arrastra una carpeta a la ventana o elige una en *Recientes* de la página de bienvenida. La carpeta es el espacio de trabajo: explorador, búsqueda, Git, servidores de lenguaje, herramientas de compilación y terminal trabajan dentro de ella.
- **Abrir un archivo**: haz clic en el explorador, usa la apertura rápida (Ctrl+P), Archivo › Abrir archivo… (Ctrl+O) o arrástralo a la ventana.
- **Encontrar cualquier comando**: la paleta de comandos (Ctrl+Shift+P) muestra todos los comandos con su atajo. Escribe unas letras para filtrar.
- **Cambiar cualquier cosa**: Configuración (Ctrl+,) tiene todas las opciones; Theme Studio cambia el aspecto de RYTE.
- RYTE recuerda la carpeta, los archivos, el diseño y el tamaño de la ventana y los restaura la próxima vez (*Configuración › Área de trabajo › Restaurar sesión*).

## Agentes, correcciones de compilación y MCP

- **Espacio de trabajo de IA**: abre *IA: Abrir espacio de agentes*, añade agentes, asigna tareas y elige CLI y modelo. Usa **Conectar cuenta** y **Comprobar conexión**; el inicio de sesión es oficial del proveedor. Los agentes del mismo proveedor comparten su cuenta CLI actual. **Iniciar equipo** ejecuta las tareas en orden; **Reenviar resultado…** pasa resultados. **Cambiar agente** en el chat cambia la conversación; **Chat de IA predeterminado** vuelve al chat por API.
- **Agente de compilación: Compilar y corregir con IA** compila, envía errores a la IA y repite hasta el límite configurado. Abre el proyecto, configura la IA y revisa permisos de archivos y comandos. **Agente de compilación: Detener** cancela.
- **CLI de IA: Dar herramientas de RYTE a los agentes (MCP)…** copia el comando para la CLI oficial. Ejecútalo una vez en la terminal. `ryte-mcp` ofrece herramientas de texto y análisis de ejecutables, leyendo solo dentro de la carpeta del agente; no concede todos los permisos de RYTE.
- **Pantalla de la IA** — la IA prueba en su propio RYTE: las herramientas `app_start`, `app_screenshot`, `app_click`, `app_type`, `app_key`, `app_scroll`, `app_drag`, `app_command`, `app_open`, `app_wait` y `app_stop` (en el chat de IA y en `ryte-mcp` para Claude Code, Gemini CLI y Codex) inician una copia oculta de RYTE (fuera de pantalla, con su propia configuración), la miran, hacen clic o escriben, y reciben una imagen tras cada paso. Nunca mueve tu ratón ni escribe en tus ventanas. La pestaña **Pantalla de la IA** se abre sola junto a tu código y muestra esa copia en vivo, dónde hizo clic por última vez y cada paso; **Detener el RYTE de la IA** la termina (*IA: ver la pantalla de la IA* abre la pestaña). El chat de IA pregunta una vez por chat, porque dentro de esa copia la IA puede hacer lo que hace RYTE, como editar archivos de la carpeta que abra. `app` elige el ejecutable de RYTE, así se puede probar una compilación nueva. Solo se puede controlar RYTE (incluidas las pantallas, flujos y juegos de Dev Studio que se ejecutan dentro); otros programas no. Los modelos del chat de IA deben aceptar imágenes; se envían las tres más recientes.
- **La IA juega con tus apps** (macOS y Windows): las herramientas `win_start` (una .app, un ejecutable o un comando de shell como `cargo run`), `win_screenshot`, `win_click`, `win_type`, `win_key` (`hold_ms` mantiene una tecla pulsada, para juegos), `win_scroll`, `win_drag`, `win_wait` y `win_stop` permiten a la IA compilar un programa, abrirlo, mirar su ventana y hacer clic y pulsar teclas en ella. RYTE añade una pantalla invisible y pone allí la ventana del programa, así que no aparece en tu pantalla, y las teclas van solo a ese programa. macOS no deja que la entrada del ratón llegue a un solo programa, así que en cada clic el puntero salta a la pantalla invisible y vuelve al instante (unas centésimas de segundo); después el programa vuelve detrás de tu app, así que no se interrumpe lo que escribes. No se usa ninguna máquina virtual: nada de disco extra y solo la memoria del propio programa. Lo ves en directo en la pestaña **Pantalla de la IA**, traes la ventana a tu pantalla con **Mostrar la ventana** y lo detienes con **Detener la app**; al cerrar RYTE también se cierra. El chat de IA pregunta una vez por chat. En el Espacio de trabajo de IA, pon el **Acceso** de un agente en **Compilar, ejecutar y jugar apps**: ejecuta comandos sin preguntar, recibe estas herramientas mediante `ryte-mcp` (CLI de Claude, Gemini y Codex) y se le indica abrir programas con ventana solo con `win_start`; úsalo solo en carpetas de confianza. El programa se ejecuta en este ordenador con tus permisos. macOS debe permitir a RYTE **Grabación de pantalla** y **Accesibilidad** en Ajustes del Sistema › Privacidad y seguridad; el primer intento abre los avisos. Un RYTE recompilado puede necesitar permiso de nuevo. Para Gemini, RYTE se instala como extensión de Gemini (`~/.gemini/extensions/ryte`) cuando arranca un agente así; Gemini solo la usa en carpetas de confianza, y borrar esa carpeta la quita. Si un agente así abre por su cuenta un programa con ventana en vez de usar win_start, RYTE también mueve esa ventana a la pantalla invisible, así que nunca aparece en la tuya. En Windows, RYTE mueve la ventana fuera de todos los monitores en vez de añadir una pantalla, y envía los clics y las teclas como mensajes de ventana, así que el puntero no salta y no hace falta ningún permiso extra; la captura puede salir negra en algunas ventanas de juegos con GPU/DirectX, y los juegos que leen entrada sin procesar pueden no recibir las teclas.

## Programación en pareja WebRTC

Requiere Qt WebEngine. Desde Colaborar o el menú Lab del rayo, el anfitrión abre un proyecto, elige **Crear programación en pareja WebRTC…**, inicia la sesión y pulsa **Crear invitación**. El invitado elige **Unirse a programación en pareja WebRTC…**, pega el token y pulsa **Crear respuesta**. Devuelve la respuesta en privado; el anfitrión la pega, pulsa **Conectar con respuesta** y aprueba al invitado. Archivos, ediciones simultáneas y cursores van cifrados. Abre más archivos con la lista compartida y termina con Salir de sesión. Cerrar la ventana antes de conectar cancela; después la sesión continúa.

No hay un relay público. Tras NAT, configura STUN/TURN y las credenciales TURN antes de crear tokens; no se guardan. Los tokens contienen direcciones y acceso a la carpeta: compártelos en privado. Si pasan cinco minutos sin conexión o hay un fallo, crea tokens nuevos. Un anfitrión y un invitado; sin terminal, audio ni vídeo compartidos. La colaboración TCP sigue separada y necesita SSH/VPN en redes no fiables.

## Novedades de juegos y estilos de interfaz

- Guarda la escena, elige **Nuevo complemento de comportamiento…** en el menú de más de la barra y edita `plugins/<nombre>.js`. Guarda y selecciona su entrada **(complemento)** en Añadir comportamiento. `RyteEngine.defineBehavior` define campos del inspector y funciones `update(entity, settings, dt, game)` / `collide(entity, settings, other, game)`. Reinicia la reproducción tras editar. Los complementos se incluyen en HTML y escritorio; comparte también la carpeta plugins con la escena. API: `docs/GAME-ENGINE.md`, Plugins.
- Los ajustes de escena controlan la oscuridad; **Luz** aporta color, radio y brillo, sin sombras de paredes. **Paralaje** controla la cámara (0 = pantalla, 1 = normal); el mosaico de sprites repite fondos. Bloquear capas impide seleccionarlas o arrastrarlas. La búsqueda de rutas sigue objetos por su nombre evitando celdas sólidas del mapa.
- En **Línea de tiempo**, elige tiempo, mueve el objeto y añade claves con los valores actuales; la interpolación es lineal. Arrastra imágenes de **Recursos** a la escena o haz doble clic para cambiar un sprite. La exportación de escritorio incluye reproductor, escena y recursos; si las herramientas no empaquetan Qt, el destino necesita Qt instalado.
- **Copiar estilo** recuerda colores, borde, esquinas, fuente y sombra. Selecciona destinos y **Pegar estilo**; se deshace todo en un paso.


## Abrir archivos

| Lo que abres | Dónde se abre |
|---|---|
| Código fuente y texto | El editor de código con resaltado para más de 350 lenguajes |
| Imágenes (png, jpg, gif, bmp, webp, ico, icns, tiff, tga…) | El visor de imágenes |
| SVG | Tú eliges: el visor de imágenes o el editor de código (*Archivos › Abrir archivos SVG*). Con clic derecho cambias con **Abrir como código** / **Abrir como imagen** |
| PDF | El visor de PDF |
| Fuentes (ttf, otf, ttc, woff, woff2) | El visor de fuentes |
| Audio (mp3, wav, ogg, opus, flac, aac, m4a, wma, aiff…) | El reproductor de audio |
| Vídeo (mp4, mkv, webm, avi, mov, wmv, flv, mpg…) | El reproductor de vídeo |
| Archivos binarios o ilegibles | Una página de aviso con **Abrir de todos modos** |

Los archivos mayores que *Archivos › Archivo más grande que abrir* no se abren como texto.

## Workspace Home y proyectos .ryproj

- **Workspace Home** es la página de inicio: Nuevo proyecto (plantillas: vacío, C++ con CMake, Python, página web), Abrir proyecto, abrir carpeta o archivo, Restaurar la última sesión, proyectos recientes con búsqueda, Configuración y Extensiones. *Ayuda › Bienvenida* la vuelve a mostrar.
- *Configuración › Área de trabajo › Inicio* elige qué aparece al iniciar: Workspace Home, Último proyecto (aunque Restaurar sesión esté desactivado), Code Studio (editor vacío) o Proyecto elegido (*Proyecto de inicio*: un .ryproj, una carpeta o un .code-workspace).
- Un archivo **.ryproj** describe el proyecto para todos los Studios: nombre, tipo, id, carpetas de código, escenas, recursos y documentos, ajustes de compilación por plataforma, complementos y dependencias. Es JSON pensado para control de versiones; no guarda la disposición, los chats de IA ni copias, ni contraseñas, tokens o claves de API (esas claves se descartan). Ábrelo con doble clic o *Archivo › Abrir proyecto…*. Las rutas deben quedar dentro del proyecto; un archivo de un RYTE más nuevo se rechaza y uno antiguo se actualiza guardando el original como `.v0.bak`. Abrir un proyecto no ejecuta ni instala nada: los complementos indicados solo se muestran.
- *Archivo › Proyecto: crear .ryproj para esta carpeta* convierte una carpeta existente en proyecto; solo escribe el archivo nuevo.

## Studios

**Code**, **Dev** y **Designer** arriba cambian de Studio (también *Ver › Studio* y la paleta de comandos). Al cambiar se va a la última pestaña de ese Studio; no se cierra ni se recarga nada, así que cursores, zoom y cambios sin guardar se mantienen. El Studio resaltado sigue a la pestaña activa.
- **Code Studio**: el editor y todo lo demás de RYTE.
- **Espacio de trabajo de Dev Studio**: al elegir **Dev**, las herramientas de código se sustituyen por la barra lateral propia de Dev Studio. Muestra la carpeta abierta como proyecto — **Pantallas** (`.ryui`), **Flujos** (`.ryflow`), **Escenas** (`.ryscene`) y **Recursos** (imágenes, sonidos, `plugins/*.js`) — con **Ejecutar** (ejecuta la pantalla abierta como app, el flujo abierto o reproduce la escena abierta) y **+ Pantalla / + Flujo / + Escena**, que crean un archivo en la carpeta del proyecto y lo abren. La página de inicio pregunta *¿Qué vas a crear?* con mosaicos para una pantalla de app, un flujo y un juego 2D, y tus archivos Dev recientes. Al elegir **Code** vuelven la barra de actividad y las vistas laterales.
- **Estudio Hackable** (el botón **Hackable**, *Estudio: Estudio Hackable*, Ctrl+Alt+4): ingeniería inversa y análisis de seguridad en un solo espacio, para software tuyo o que puedas analizar. Su barra lateral lista los programas de la carpeta abierta (ELF, PE y Mach-O por su cabecera, además de .jar, .class, .apk y .dex; doble clic para reversar uno) y las herramientas: **Reversar**, **Hex**, **Secretos**, **Vulnerabilidades**, **Semgrep**, **Historial de Git**, **Java / JAR** y **APK**. La página de inicio pregunta *¿Qué vas a desmontar?* con mosaicos de las mismas herramientas y los programas recientes. El espacio de ingeniería inversa, las vistas binarias y el editor hexadecimal se abren en él; al elegir **Code** vuelven las herramientas de código.
- **Dev Studio › Diseñador de UI** (`.ryui`): añade texto, botones, cajas, campos e imágenes; arrástralos (se ajustan a una cuadrícula de 8 píxeles; con Alt, libremente); edita a la derecha nombre, texto, posición, tamaño, fuente, colores, borde, radio de esquina, opacidad y rotación; ordena las capas; deshacer y rehacer; elige un tamaño de pantalla; **Vista previa** o **Exportar HTML…** escribe una página independiente junto al archivo.
- **Designer Studio › Pixel Studio** (PNG): lápiz (B), borrador (E), línea (L), relleno (G) y cuentagotas (I); el botón derecho borra; paleta y cualquier color con transparencia, dibujo en espejo, cuadrícula de píxeles, zoom (Ctrl+rueda), deshacer y rehacer. *Designer Studio: abrir imagen en Pixel Studio…* edita la imagen en pantalla.
  - **Capas y fotogramas**: la lista *Capas* a la derecha (marca para mostrar u ocultar, doble clic para renombrar, + − ↑ ↓); bajo el lienzo se pasa de fotograma, **+ Fotograma** copia el actual, **Papel cebolla** muestra el anterior atenuado, **Reproducir** a los fps elegidos y **Exportar hoja de sprites…** pone todos los fotogramas uno al lado del otro en un PNG. Las capas y fotogramas se guardan en un archivo **.rypix**; guardar una imagen con capas como PNG pregunta antes (*Guardar como .rypix* o *Combinar en PNG*). Hasta 64 capas, 256 fotogramas y 12000×12000.
  - **Dibujo y edición**: la casilla de tamaño de pincel fija el grosor del lápiz y la goma; con una tableta, la presión lo afina. **Seleccionar** (M) arrastra un rectángulo (un clic lo quita); **Mover** (V) arrastra los píxeles seleccionados o toda la capa. **Editar** reúne Seleccionar todo (Ctrl+A), Deseleccionar (Ctrl+Shift+A), Copiar, Cortar, Pegar (lo pegado queda seleccionado, listo para mover), Borrar píxeles, Voltear horizontal/verticalmente, Girar 90° a la derecha (selección o lienzo cuadrado) y **Tamaño del lienzo…** (la imagen queda arriba a la izquierda o centrada). Cada capa tiene **Opacidad** y modo de **Fusión** (Normal, Multiplicar, Trama, Superponer, Sumar, Oscurecer, Aclarar). **Exportar GIF…** escribe un GIF animado en bucle con todos los fotogramas; GIF admite 255 colores por fotograma y sin semitransparencia, y RYTE avisa cuando tuvo que combinar colores.
- **Extras del diseñador de UI**: *Degradado hacia* (con *Ángulo del degradado*) da al fondo un degradado lineal y *Desenfoque de sombra* una sombra suave; ambos aparecen en la vista previa y en el HTML exportado.
- **Diseño en el diseñador de UI**: Ctrl+clic (⌘+clic en macOS) o arrastrar en un espacio vacío selecciona varios elementos (también Ctrl/Mayús+clic en la lista de capas); al arrastrar se mueven juntos. **Alinear** los alinea (izquierda, centros, derecha, arriba, medio, abajo; uno solo se alinea con la pantalla) o distribuye tres o más por igual; **Organizar** los coloca en fila, columna o cuadrícula con la separación que elijas. **Anclaje (horizontal / vertical)** indica qué conserva un elemento cuando cambia el tamaño de la pantalla: su margen izquierdo o derecho, su posición respecto al centro o ambos bordes (estirar). Cambiar el tamaño de pantalla (incluido *Personalizado…*) mueve los elementos anclados; el HTML exportado sigue la ventana del navegador si hay algo anclado, y **Exportar QML…** (*Dev Studio: Exportar QML…*) crea un archivo Qt Quick con los mismos anclajes, degradados y sombras que se ejecuta con `qml`. Arrastra el cuadrado de la esquina inferior derecha de un elemento seleccionado para cambiar su tamaño (ajustado a la cuadrícula; Alt lo cambia libremente), y haz clic derecho en el lienzo para Duplicar, Eliminar, Al frente, Al fondo, Alinear y Organizar.
- **Chats de IA por Studio**: el chat de IA sigue al Studio (su título muestra *DEV STUDIO* o *DESIGNER STUDIO*) y cada Studio guarda sus propios chats; el historial (🕘) lista los del Studio actual con un buscador, *Renombrar chat…* y *Eliminar chat*. En Dev Studio la IA ve el diseño de UI abierto y puede cambiarlo: muestra los cambios (elementos añadidos, modificados o eliminados) y solo los aplica si aceptas (con *Ajustes › IA › Permiso: editar archivos* en *Permitir todo* no pregunta); todo es un solo paso de deshacer. En Designer Studio la IA ve el tamaño y los colores de la imagen y da consejos; no dibuja.
Los documentos, hojas de cálculo, diapositivas, modelos 3D, dibujos CAD, sonido, vídeo y escenas de juego se abren en sus propios editores (ver *Editores* abajo); con *Configuración › Ofimática, 3D y CAD › Editar documentos, hojas, diapositivas, 3D y CAD* desactivado, documentos, 3D y dibujos se abren en los visores de solo lectura descritos en *Flujos, documentos…*.

## Centro de recuperación y .rypack

- El **Centro de recuperación** (*Archivo › Espacio de trabajo: Centro de recuperación*, o el enlace en Workspace Home) guarda **instantáneas** de todo el proyecto. Al abrir un proyecto `.ryproj`, RYTE guarda una automáticamente (como máximo una por hora; *Ajustes › Área de trabajo*); **Crear punto de control…** guarda una con el nombre que elijas, y los puntos de control nunca se eliminan automáticamente. Elige una instantánea para ver qué se modificó, eliminó o es nuevo desde entonces; doble clic en un archivo muestra las diferencias. **Restaurar archivos seleccionados** o **Restaurar todo el proyecto** guarda antes el estado actual como instantánea y luego devuelve los archivos; los archivos añadidos después nunca se eliminan. **Comprobar daños** verifica cada archivo guardado. Las instantáneas están en `.ryte/snapshots` dentro del proyecto (fuera de Git) y cada contenido se guarda una sola vez.
- **.rypack**: *Archivo › Espacio de trabajo: Exportar proyecto como .rypack…* empaqueta el proyecto en un archivo para moverlo o compartirlo. Primero muestra lo que incluye; quedan fuera los datos de Git, resultados de compilación, carpetas de dependencias, enlaces, instantáneas y archivos que parecen secretos (`.env`, claves, certificados). *Espacio de trabajo: Importar .rypack…* (o abrir un .rypack) pregunta dónde colocarlo, indica qué archivos existentes se reemplazarían, comprueba cada ruta, tamaño y suma SHA-256 antes de escribir nada y no ejecuta nada; después se abre el proyecto.
- **Cambios de la IA y copias en el Centro de recuperación**: los archivos que el chat de IA creó, editó o eliminó en este proyecto aparecen en la misma línea de tiempo que las instantáneas (marcados con ✦); doble clic muestra el antes y el después, y **Deshacer cambio de IA** devuelve el archivo (preguntando antes si cambió otra vez). **Copia de seguridad › Copia de seguridad…** copia las instantáneas nuevas en una carpeta que elijas (una carpeta sincronizada como iCloud Drive, Dropbox u OneDrive, un recurso de red o un disco); desde entonces cada instantánea automática también se copia allí. **Recuperar de la copia…** devuelve instantáneas a un proyecto tras comprobar el SHA-256 de cada archivo.

## Log Center

- **Log Center** (*Archivo › Espacio de trabajo: Log Center*, Ctrl+Alt+Shift+L) muestra lo que RYTE registra: comandos, estudios y espacios de trabajo, compilaciones, guardado de archivos, solicitudes de IA (nunca su contenido), extensiones, solicitudes de red, instantáneas, mensajes de Qt, memoria y CPU, y bloqueos. Los eventos llegan en directo. **Pausar** detiene la vista, pero el registro continúa. **Borrar** vacía la vista; los archivos lo conservan todo. La lista de sesiones abre sesiones anteriores y archivos comprimidos.
- **Buscar:** filtra por nivel, categoría, estudio, proyecto y hora. Busca texto o una expresión regular (Ctrl+F), distinguiendo mayúsculas o no; las coincidencias se resaltan. **Estadísticas** cuenta eventos por nivel, categoría, módulo y minuto; haz clic en una barra para filtrar. F2 marca un evento, F4 abre su código fuente, y puedes copiar eventos como texto o JSON.
- **Detalles:** los campos, los datos estructurados en árbol, la traza de pila (doble clic en un marco para abrirlo) y los eventos relacionados.
- **Registros general y privado:** el registro general (activado) guarda los mismos eventos con tu nombre de usuario, rutas, direcciones IP y de correo, nombres de proyecto, claves y tokens ocultos. Es el que debes compartir. El registro privado completo (desactivado) lo guarda todo. Solo tu cuenta puede leerlo, y las partes antiguas se archivan cifradas con una clave del almacén de claves del sistema. RYTE pide tu consentimiento antes de activarlo. **Comparar** muestra un evento en ambos registros. Las contraseñas y claves nunca se escriben, solo su longitud y formato.
- **Archivos:** están en la carpeta de registros (el botón de carpeta, o *Configuración › Registro › Carpeta de registros*): `full/general`, `full/private`, un archivo por categoría y por proyecto, informes de bloqueo y diagnósticos. Los registros rotan por tamaño y por día, las sesiones terminadas se comprimen y los registros antiguos se eliminan al pasar el período de retención o superar el límite de tamaño (*Configuración › Registro*, se aplica al momento). **Exportar** guarda lo que dejan los filtros como TXT, LOG, JSONL, JSON, CSV, HTML o un ZIP con un informe de diagnóstico. RYTE nunca envía registros a ningún sitio; un archivo para compartir solo existe si lo exportas tú.
- **Bloqueos:** un bloqueo deja un informe con los últimos eventos en `crashes/`. Si RYTE se detuvo sin cerrarse, el siguiente inicio anota lo último que ocurrió. *⋯ › Informes de fallo…* los abre.
- **Comandos:** `COMMAND.LOG.OPEN`, `COMMAND.LOG.SEARCH "texto" regex=true`, `COMMAND.LOG.FILTER WARNING`, `COMMAND.LOG.EXPORT log.html`, `COMMAND.LOG.SESSION.LIST`, `COMMAND.LOG.CRASH.OPEN` y más; `COMMAND.LOG.HELP` los muestra todos. Las extensiones escriben con `ryte.log`.

## Flujos, documentos, 3D, dibujos, sonido y Android

- **Studios**: **Ctrl+Alt+1 / 2 / 3** cambian a Code, Dev y Designer; *Studio: Abrir Dev (Designer) Studio en una ventana nueva* abre ese Studio junto a este. Imágenes, fuentes, sonidos, vídeos, modelos 3D y dibujos se abren en el Designer Studio; diseños de UI y flujos, en el Dev Studio (*Ajustes › Área de trabajo › El Studio sigue al archivo*). Pulsa el estudio en el que ya estás para abrir su página de inicio: sus botones **Nuevo …** crean un archivo al instante (en la carpeta abierta, o en Documentos): *Nueva escena de juego*, *Nuevo dibujo vectorial (SVG)*, *Nuevo diseño de UI*, *Nuevo pixel art* y más.
- **Contenedores y pantallas del diseñador de UI**: *Organizar › Agrupar en contenedor de fila / columna / con ajuste* pone los elementos seleccionados en una caja que los coloca en orden (*Disposición de los hijos*, *Separación*, *Relleno*); mover la caja mueve lo que contiene, y los contenedores pueden anidarse. *Al hacer clic, ir a* enlaza un elemento con otro `.ryui` de la misma carpeta: la vista previa y el HTML exportado abren esa pantalla, React llama a `onNavigate(screen)` y QML emite `navigate(screen)`. **Exportar React…** escribe un componente de función `.jsx`.
- **Herramientas de Pixel Studio**: **Pincel** (P) pinta trazos suaves con antialias; **Lazo** (Q) selecciona cualquier forma; **Varita** (W) selecciona un área de un color dentro de la *Tolerancia* (sin *Contiguo*: ese color en todas partes); Mayús añade a la selección y *Editar › Invertir selección* la invierte. *Editar › Transformar…* (Ctrl+T) escala y gira la selección en cualquier ángulo (nítido o suave), *Ajustar colores…* cambia brillo, contraste y saturación con vista previa; también *Invertir colores*, *Escala de grises* y *Desenfocar…*. *Cargar paleta…* lee paletas GIMP `.gpl`, JASC `.pal` y `.hex`. Los GIF animados se abren con todos sus fotogramas y se guardan de nuevo como GIF.
- **Flujos** (*Dev Studio: Nuevo flujo*, `.ryflow`): un programa dibujado como pasos —Imprimir, Asignar variable, Si, Mientras, Fin— unidos arrastrando desde los puntos de un paso al siguiente. Las expresiones son Python (`x + 1`, `'Hola ' + name`, `x % 2 == 0`, `len()`, `round()`…). **Ejecutar** (F5), **Paso** (F10), **Punto de interrupción** (F9) y **Detener** lo ejecutan aquí; la pestaña Ejecutar muestra lo impreso y cada variable, y el paso en curso se resalta. **Bloques** muestra el mismo programa como bloques anidados (si / entonces / si no, mientras); **Exportar Python…** escribe un script que imprime lo mismo.
- **Shaders** (*Dev Studio: Nuevo shader*, `.ryshader`): crea un shader de fragmentos con nodos — `uv`, `time`, `float`, `color`, matemáticas (`mix`, `add`, `mul`, `sin`, `fract`, `length`) y un `output` — conectando la salida de un nodo a la entrada de otro. El grafo se convierte en GLSL y se ejecuta en vivo sobre un cuadro mientras editas; **Copiar GLSL** y **Exportar…** guardan el archivo `.frag`.
- **Documentos** (solo lectura): **.docx**, **.hwpx** y **.hwp** (HWP 5, sin contraseña ni documentos de distribución) muestran texto, títulos, negrita / cursiva, listas y tablas; **.xlsx**, cada hoja como tabla; **.pptx**, el texto de cada diapositiva. **Exportar…** guarda Markdown, HTML o CSV. No se muestran imágenes, maquetación ni diseño de diapositivas.
- **Modelos 3D**: **.obj**, **.stl** y **.ply** se abren en un visor: arrastra para girar, rueda para acercar, doble clic para restablecer; **Alambre** y **Exportar PNG…**. Solo se lee la forma.
- **Dibujos CAD**: **.dxf** (DXF de texto) muestra líneas, círculos, arcos, polilíneas, elipses, puntos y texto con los colores de capa; arrastra para desplazar, rueda para acercar hacia el ratón, activa o desactiva capas, **Exportar…** a SVG o PNG. Sombreados, cotas y bloques se listan como no dibujados.
- **Sonido y vídeo**: *Designer Studio: Mostrar forma de onda* dibuja un sonido; arrastra sobre él y **Recortar la selección…** guarda esa parte. *Designer Studio: Recortar sonido o vídeo…* recorta con exactitud cualquier sonido o vídeo. Todos los formatos (WAV, MP3, M4A, FLAC, OGG, Opus, MP4, MOV…) se leen y escriben dentro de RYTE: no hay que instalar nada.
- **Android** (*Android: Dispositivos y Logcat*): los dispositivos y emuladores que ve adb, un logcat en vivo con nivel mínimo y filtro de texto, **Instalar APK…** y **Captura** (se guarda en Imágenes y se abre). Necesita adb de las platform-tools del SDK de Android.
- **Herramientas APK** (apktool): clic derecho en un `.apk` › **Decodificar APK (apktool)** lo desempaqueta a su lado (manifiesto, recursos, smali); clic derecho en la carpeta decodificada › **Compilar APK (apktool)** genera `dist/<nombre>-unsigned.apk` y, si están las build-tools del SDK de Android (zipalign, apksigner) y `~/.android/debug.keystore`, lo alinea y firma con la clave de depuración como `dist/<nombre>.apk`. Lo mismo está en *Android: Decodificar APK (apktool)…* y *Android: Compilar APK desde carpeta decodificada (apktool)…*. apktool se obtiene en apktool.org (`brew install apktool`).

## Editores: documentos, hojas, diapositivas, 3D, CAD, sonido, vídeo y juegos

Archivos nuevos: *Designer Studio: nuevo documento… / nueva hoja de cálculo… / nueva presentación… / nuevo dibujo CAD… / nueva escena 3D… / nuevo proyecto de vídeo…* y *Dev Studio: nueva escena de juego…*. Todos los editores tienen deshacer y rehacer, y guardan con Ctrl+S.
- **Documentos** (.docx; también abre .doc, .hwp, .hwpx, .odt, .rtf, .html, .md y .txt): estilos de párrafo (Título, Título 1–6, Cita, Código), fuente y tamaño, negrita, cursiva, subrayado, tachado, subíndice y superíndice, color de texto y resaltado, alineación, interlineado y espaciado de párrafo, viñetas y numeración, sangría, tablas (filas, columnas, combinar y dividir celdas), imágenes, vínculos, saltos de página, caracteres especiales, buscar y reemplazar y recuento de palabras. Guarda .docx y exporta PDF, ODT, HTML, Markdown y texto. Los formatos que RYTE no puede escribir (.doc, .hwp, .hwpx, .rtf) piden un archivo nuevo al guardar.
- **Hojas de cálculo** (.xlsx, .xlsm; también abre .xls): fórmulas con unas 140 funciones (SUM, IF, VLOOKUP, XLOOKUP, SUMIFS, COUNTIFS, TEXT, fechas, texto y estadística), barra de fórmulas con cuadro de nombres, formatos de número, fuentes, colores, bordes, alineación, ajuste de texto, celdas combinadas, ancho de columna, rellenar hacia abajo / a la derecha y series, Autosuma, insertar y eliminar filas y columnas (las fórmulas se ajustan), ordenar, filtrar, buscar y reemplazar, gráficos (columnas, líneas, circular, barras; guardados como PNG) y varias hojas. Copiar y pegar desplaza las referencias relativas. Guarda .xlsx, CSV, TSV y HTML.
- **Presentaciones** (.pptx; de .ppt solo el texto): diapositivas con diseños y temas, cuadros de texto, formas e imágenes; arrastrar, redimensionar con ajuste, doble clic para editar texto; notas del orador; **Presentar** (F5 desde el principio, Mayús+F5 desde esta diapositiva) con transiciones de fundido, empuje y barrido; exportar PDF, imágenes PNG de cada diapositiva y un esquema en Markdown.
- **3D** (.glb, .gltf, .obj, .stl, .ply, .fbx y .ryscene3d): objetos con posición, rotación, escala y color; arrastrar para girar, arrastre derecho para desplazar, rueda para ampliar; **G / R / S** mueven, rotan y escalan la selección arrastrando, **X / Y / Z** fijan un eje, F ajusta; primitivas (cubo, esfera, cilindro, cono, toroide, plano); importar modelos; herramientas de malla (unir, invertir normales, origen al centro, bajar al suelo, aplicar transformación). Guarda GLB, glTF, OBJ (con MTL), STL, PLY y .ryscene3d; FBX es solo lectura.
- **CAD** (.dxf; .dwg mediante el gratuito ODA File Converter o LibreDWG, en *Configuración › Ofimática, 3D y CAD › Conversor DWG*): dibujar líneas, polilíneas, rectángulos, círculos, arcos, texto y puntos; ajuste a la cuadrícula y a extremos, puntos medios y centros, orto (F8), puntos escritos (`x,y` o `@dx,dy`), medir; seleccionar con clic o cuadro y arrastrar para mover (Ctrl copia); mover, copiar, rotar, escalar, reflejar y matriz rectangular; capas (mostrar, color, actual). Exporta DXF R12, DWG, SVG, PNG y PDF.
- **Editor de audio** (WAV, MP3, M4A/AAC, FLAC, OGG Vorbis, Opus, WMA, WavPack y el sonido de los vídeos, todo leído dentro de RYTE; *Configuración › Audio y vídeo › Abrir el sonido en el editor de audio*): vistas de forma de onda y espectral, zoom, selecciones y marcadores, grabación desde el micrófono, cortar, copiar, pegar, pegar mezclando, silencio y recorte; efectos con vista previa: amplificar, normalizar (pico o RMS), fundidos, invertir en el tiempo, invertir fase, quitar DC, velocidad, estirar el tiempo y cambiar el tono manteniendo lo otro, ecualizador paramétrico, compresor, limitador duro, puerta de ruido, reducción de ruido (captura antes un perfil de ruido), reverberación, eco, panorama, anchura estéreo, mono, intercambiar canales y conversión de frecuencia de muestreo; generadores de tonos y ruido; estadísticas con sonoridad LUFS y análisis de frecuencia. Guarda WAV, MP3, M4A (AAC) y FLAC; un formato que no puede escribir (Opus, WMA…) se guarda como archivo nuevo.
- **Editor de vídeo** (.ryvideo; *Designer Studio: editar este vídeo en el editor de vídeo* empieza uno desde un vídeo): pistas de vídeo y audio, clips de la lista de medios, mover, recortar, dividir (S), cerrar huecos, ajuste, silenciar y ocultar pistas, títulos y tarjetas de color, fundidos, brillo, contraste, saturación, velocidad, volumen y transiciones; vista previa de fotogramas y una vista previa rápida desde el cabezal; exporta MP4 (H.264 con sonido AAC), un GIF animado, un PNG de un fotograma o solo el sonido (WAV, MP3, M4A, FLAC).
- **Pixel Studio › Foto**: desenfoque, máscara de enfoque, ruido, mediana, relieve, bordes, pixelar, viñeta, desenfoque de movimiento y pintura al óleo; niveles, curvas, tono / saturación, equilibrio de color, exposición, intensidad, temperatura / matiz, umbral, posterizar, sepia y niveles automáticos; degradados, reparación, texto, tamaño de imagen y recorte a la selección. Imágenes de hasta 12000×12000.

**Compatibilidad multimedia.** Los editores usan el complemento FFmpeg de Qt si está disponible. Las instalaciones de Qt con solo un motor nativo necesitan `ffmpeg` y `ffprobe` en PATH para exportar, consultar metadatos y leer fotogramas (macOS también busca en Homebrew). La edición WAV y la exportación GIF/PNG están integradas. La alternativa lee vídeo por una conexión local con búfer limitado y usa espacio temporal para el audio al exportar vídeo con sonido. Cancelar o un fallo del codificador conserva el archivo de destino existente.

- **Editor vectorial** (SVG): clic derecho en un `.svg` › **Editar en el editor vectorial**, *Designer Studio: Editar SVG en el editor vectorial…* o *Designer Studio: Nuevo dibujo vectorial…*. **Seleccionar** (V) una forma y arrastrarla, sus nodos (cuadrados) o manejadores de curva (círculos); Supr borra el nodo elegido, o la forma si no hay nodo elegido. **Pluma** (P): clic para esquinas, arrastrar para curvas suaves, clic en el primer nodo para cerrar, Intro o doble clic termina. **Relleno…**, **Sin relleno**, **Contorno…** y el grosor dan estilo a la selección; la rueda hace zoom, el botón central desplaza y todo cambio se puede deshacer. Rectángulos, círculos, elipses, líneas y polígonos se vuelven trazados al editarlos; grupos y sus transformaciones, degradados, texto y estilos quedan como estaban. La IA y las extensiones también lo editan (kind `vector`). Mayús+clic añade formas: arrastra una para mover todas, **Combinar** (*Unir*, *Restar delante de detrás*, *Conservar la intersección*; las curvas salen como muchos segmentos cortos) o **Align** (alinear; una sola se alinea con la página). Las formas dentro de `<svg>` anidados se editan en su sitio. **Texto** (T) coloca un texto con un clic; arrástralo para moverlo y haz doble clic (o clic con la herramienta Texto) para cambiar las palabras. **Layers** (capas), a la derecha, lista las formas desde arriba: elige una, súbela, bájala u ocúltala.
- **Escenas de juego** (Dev Studio, `.ryscene`): el motor de juegos 2D propio de RYTE. Coloca objetos (formas, sprites, texto) y dales componentes: un cuerpo con gravedad, un colisionador, una cámara o *fijo en pantalla* para un HUD. Añade comportamientos listos (jugador de plataformas o vista cenital, rotar, mover, seguir, dar la vuelta a la pantalla, destruir fuera de pantalla, parpadear, generador, coleccionable, daño), escribe eventos sin código — al *iniciar*, *cada fotograma*, *tecla pulsada / mantenida*, *choca con una etiqueta*, *clic* o *cada N segundos*, opcionalmente *solo si* una expresión es verdadera, hacer *fijar / sumar a una variable, mover, mover a, fijar velocidad, impulso, rotar, generar desde plantilla, destruir, reproducir sonido, fijar texto, mostrar, ocultar, cambiar de escena, reiniciar* — o escribe JavaScript por objeto (`onStart`, `onUpdate`, `onCollide`, `onKey`, `onClick`). **Jugar** (F5) lo ejecuta dentro de RYTE y Esc lo detiene; **Exportar juego…** crea una página HTML5 con el juego, el motor y todos los recursos, una carpeta de aplicación web (PWA) que los jugadores pueden instalar y usar sin conexión cuando está en un servidor HTTPS, o un zip para itch.io; antes comprueba que no falten recursos. Una hoja de sprites puede tener animaciones con nombre (*Animaciones*: `idle 0-3, run 4-9@12, jump 10-12 once`); *Animación inicial* elige la primera y la acción *Reproducir animación* cambia de clip. Un **Mapa de casillas** dibuja un nivel a partir de filas de caracteres (los muros `#` chocan; color por carácter), las **Partículas** hacen fuego, humo o chispas (*Ráfaga de partículas* lanza muchas a la vez) y *Reproducir música*, *Detener música* y *Ajustar volumen de la música* manejan una música de fondo en bucle. *Animar un valor (tween)* mueve, escala, gira o desvanece un objeto suavemente durante los segundos indicados, con una curva (entrada/salida suave, rebote, back). *Sacudir la pantalla* sacude la cámara, *Fijar velocidad del juego* da cámara lenta o pausa (0), y *Guardar la partida* / *Cargar la partida guardada* conservan las variables entre ejecuciones (en los datos de RYTE; en un juego exportado, en el almacenamiento del navegador). Las expresiones pueden usar `random(a, b)`, `randint(a, b)`, `min`, `max`, `abs`, `floor`, `ceil`, `round`, `sqrt`, `clamp(v, a, b)`, `sin` y `cos` (grados), `atan2(y, x)`, `distance(x1, y1, x2, y2)` y `count("etiqueta")`.
- **Depurar juegos**: mientras un juego se ejecuta, **Pausa** (F6) y **Avanzar fotograma** (F10, 1/60 s) lo detienen. Selecciona un evento y pulsa **● Punto de interrupción** para pausar el juego cuando ese evento se ejecute (también durante la partida); los eventos que se ejecutaron en el último fotograma se resaltan y la pestaña **Inspección** muestra las variables y la posición y velocidad del objeto seleccionado. El chat de IA puede leer el juego en marcha (tiempo, variables, posiciones, qué eventos se ejecutaron) y pausarlo o avanzarlo. *Configuración › IA › Permiso: cambiar editores de Studio* (también en ⋯ › Permisos del chat) fija qué puede hacer la IA con una escena de juego, un diseño de UI u otro editor de Studio abierto: *Solo lectura*, *Preguntar siempre* o *Permitir todo*; cada cambio que hace queda en el Centro de registros (categoría AI).
- **Pintar mapas de teselas**: *Añadir › Mapa de teselas (nivel)* coloca un nivel; selecciónalo y abre la pestaña **Teselas**. Elige una tesela, activa **Pintar teselas** y haz clic o arrastra en la escena: **Pincel** pinta tesela a tesela, **Relleno** rellena la zona contigua de la misma tesela y **Borrar** las quita; cada trazo es un paso de deshacer y arrastrar con el botón derecho sigue desplazando. **+ Tesela de color…** añade una tesela de color y **Sólida (bloquea)** hace que la tesela seleccionada detenga los cuerpos. Con una *Imagen del conjunto de teselas* en Propiedades, **Cortar en … teselas** la divide según el tamaño de tesela y se puede pintar con cada una.
- **Animador (estados de animación)**: un sprite con *Animaciones* puede cambiar de clip solo desde la pestaña **Animador**: cada fila indica *From* (o *Cualquiera*), *To* y *When* (una condición como `speed > 10`, `!grounded` o `hurt == 1`; vacía espera a que termine un clip que se reproduce una vez). Las filas se comprueban de arriba abajo en cada fotograma y gana la primera que coincide. El diagrama muestra los estados y flechas, y durante la partida resalta la animación que se reproduce.
- **Luces, paralaje, caminos, fotogramas clave y recursos**: *Escena › Ajustes de la escena…* tiene *Oscuridad para luces*; los objetos con un componente **Luz** iluminan la oscuridad a su alrededor (color, radio, brillo), en RYTE y en los juegos exportados. *Paralaje* en Propiedades mueve un objeto más despacio que la cámara (0 se queda en pantalla, 0,5 a media velocidad) y *Repetir a los lados* en un sprite crea un fondo sin fin. El comportamiento **Buscar camino hacia** camina hasta un objeto por su nombre rodeando las casillas sólidas de un mapa; los scripts pueden llamar a `game.findPath(x1, y1, x2, y2)`. *Escena › Bloquear capas…* impide elegir o arrastrar en la escena los objetos de esas capas (la lista aún los selecciona). La pestaña **Escala de tiempo** fija claves de posición, giro, tamaño y fundido: haz clic en la franja para elegir un momento, mueve o cambia el objeto y pulsa *Fijar valores actuales*; *Longitud* y *Repetir* deciden cómo se reproduce. La pestaña **Recursos** muestra las imágenes y sonidos de la escena: arrastra una imagen a la escena para colocarla o haz doble clic para dársela al sprite seleccionado.
- **Programa de escritorio**: *Exportar juego… › Programa de escritorio* crea un programa que ejecuta el juego en su propia ventana (F11 pantalla completa): un `.app` en macOS y, en otros sistemas, una carpeta con el programa y una carpeta `game`. Si se encuentra `macdeployqt` o `windeployqt`, se copian las bibliotecas de Qt para que funcione en otros equipos; si no (y en Linux), necesita Qt 6 instalado.
- **Diseños de UI como apps**: *Dev Studio: ejecutar app* abre el `.ryui` como una ventana real. *Dev Studio: ajustes de la ventana de la app…* elige ventana sin marco, barra de título propia, color y grosor del borde, esquinas redondeadas, redimensionable, siempre encima y opacidad; *Editar script de la app…* y *Editar script de clic de la selección…* añaden JavaScript (`app.text`, `app.setText`, `app.value`, `app.show` / `hide`, `app.navigate`, `app.message`, `app.setTitle`, `app.close`, `app.vars`).

## Ventanas, proyectos y el lanzador

- **Ventana nueva**: *Archivo › Nueva ventana* (**Ctrl+Shift+N**) o, en macOS, clic derecho en RYTE en el Dock › **Nueva ventana**. Cada ventana es independiente y empieza en la página de inicio, donde **Nuevo proyecto…** pide un lugar y un nombre y abre la carpeta nueva.
- **Modo de archivo único**: abrir un archivo suelto (doble clic, *Abrir con › RYTE*, `ryte --gui file.html`) sin ninguna carpeta abierta convierte la ventana en un *Proyecto sin definir*: solo se edita ese archivo, y abrir, soltar o abrir rápidamente cualquier otra cosa se rechaza, con la opción de salir del modo o abrirlo en una ventana nueva. *Archivo › Salir del modo de archivo único* lo termina; *Configuración › Área de trabajo › Modo de archivo único* lo desactiva.
- **Asistente de configuración**: al iniciar por primera vez, RYTE pregunta por el idioma, el tema, la fuente y el tamaño del editor y los atajos de teclado (VS Code, JetBrains o Sublime Text). *Ayuda › Asistente de configuración…* lo vuelve a abrir.
- **Lanzador** (el botón ⚡ junto al cuadro de búsqueda, **Ctrl+Alt+Shift+T**): una sola búsqueda por todos los ajustes, temas, el Estudio de temas, comandos y editores abiertos; lo demás se convierte en una búsqueda de Google. Buscar en el texto de los archivos del proyecto sigue siendo **Ctrl+Shift+F**.

## Comprobación de recursos y vista previa de shaders

- Al abrir la carpeta se comprueban sus imágenes y sonidos (*Ver › Recursos: comprobar tamaños y resoluciones* vuelve a hacerlo): archivos por encima del tamaño recomendado para móviles y web, imágenes de más de 2048 píxeles por lado y, en proyectos de Unity, Godot o Unreal y carpetas textures / sprites, texturas cuyos lados no son potencia de dos. Aparecen en Problemas con un botón **Comprimir**: las imágenes se reducen (a potencias de dos si se informó de ello) y se recodifican; los sonidos se recodifican dentro de RYTE (WAV a 16 bits y 44,1 kHz, MP3 y M4A a 128 kbit/s). El original se guarda en la carpeta de datos de RYTE (asset-backups). Los límites están en *Configuración › Recursos*.
- **Vista previa de shaders**: ▶ en un archivo .frag, .glsl, .hlsl, .fx o .shader de Unity (o *Ver › Shader: abrir vista previa en vivo*) lo dibuja junto al editor y lo redibuja mientras escribes. Cambia entre esfera, cubo y sprite, una textura de cuadros, UV o alfa (o tu propia imagen), una luz de vista previa, la rotación y el fondo; los errores de compilación aparecen encima. Funcionan GLSL, `mainImage` de Shadertoy, HLSL y programas de fragmentos de ShaderLab: HLSL y ShaderLab se traducen a GLSL, conectando los valores por defecto de Properties, `_Time` y la textura. Los archivos include del motor (funciones de UnityCG, etc.) no están disponibles y todas las texturas usan la de la vista previa.

# Área de trabajo y diseño

La ventana está formada por paneles redondeados:

- **Barra de actividades** (a la izquierda): Explorador, Buscar, Control de código fuente, Proyecto, Ejecutar y depurar, y abajo Theme Studio y Configuración. Pulsa de nuevo el icono activo para ocultar la barra lateral.
- **Herramientas de desarrollo** (el botón `</>` a la izquierda del cuadro de búsqueda, arriba): un menú con *Codificar / decodificar* (Base64, URL, hex, JWT…), Jupyter, el perfilador, la cobertura, el cliente de bases de datos, Docker, dev containers, desarrollo remoto, colaboración, el emulador de reversing y el analizador de paquetes.
- **Kits de desarrollo** (los siete botones a la derecha de `</>`): banco de trabajo de API, mapa de código, prueba de carga, editor de traducciones, tareas programadas, dependencias y grabación de pantalla. Cada uno es también un comando de la paleta de comandos.
- **Barra lateral principal**: muestra la vista elegida en la barra de actividades.
- **Área de edición**: pestañas de los archivos abiertos. Divídela con Ctrl+\ para ver archivos lado a lado; cada división es un *grupo de editores*. Arrastra una pestaña o archivos al borde izquierdo, derecho, superior o inferior de un editor para dividirlo ahí.
- **Barra lateral secundaria**: el esquema del archivo actual.
- **Panel**: Terminal, Salida, Problemas, Referencias y Consola de depuración.
- **Barra de estado**: rama de Git, problemas, posición del cursor, sangría, codificación, lenguaje, intérprete de Python, estado del servidor de lenguaje y tema. Haz clic en un elemento para actuar sobre él.

## Botones de diseño

Los cuatro botones de arriba a la derecha muestran u ocultan la barra lateral principal (Ctrl+B), el panel (Ctrl+J) y la barra lateral secundaria (Ctrl+Alt+B). El primero abre **Personalizar diseño**: mostrar u ocultar cada parte, mover la barra lateral a la izquierda o derecha, el panel abajo, a la izquierda o a la derecha, modo Zen (Ctrl+K Z) y pantalla completa (F11).

## Pestañas

Arrastra las pestañas para reordenarlas; sácalas de la barra y suéltalas en otro grupo para moverlas allí, o en el borde de un editor para dividirlo. Con clic derecho: Cerrar, Cerrar los demás, Dividir a la derecha, Copiar ruta y Mostrar en el explorador. Un punto (●) indica cambios sin guardar. Ctrl+AvPág y Ctrl+RePág cambian de pestaña; Ctrl+W cierra una.

Si las pestañas no caben, la barra se desplaza (rueda del ratón o flechas) y las pestañas conservan el título completo; los bordes se difuminan donde hay más pestañas ocultas y ▾ a la derecha lista todos los editores abiertos. *Área de trabajo › Ancho de pestaña › Reducir si no caben* las estrecha primero.

Ctrl+K Ctrl+W cierra todos los editores y Ctrl+K U cierra los guardados. **Ctrl+Shift+T** vuelve a abrir el último editor cerrado. **Ctrl+R** (Abrir reciente) muestra las carpetas y archivos recientes; Archivo › Nueva ventana (Ctrl+Shift+N) abre otra ventana.

## Ubicaciones recientes, pestañas de notas y cambios sin guardar

- **Ctrl+Tab** (Control+Tab en macOS) muestra los últimos lugares que editaste con una vista previa del código. Mantén Ctrl y pulsa Tab para bajar (Mayús+Tab para subir); al soltar vas allí.
- Las **pestañas de notas** (Archivo › Nueva pestaña de notas…) son notas que RYTE guarda por ti sin un archivo. Elige un lenguaje para tener colores de sintaxis; siguen ahí tras reiniciar. *Abrir pestaña de notas…* las lista y *Eliminar pestaña de notas* borra una.
- **Hot exit**: RYTE se cierra sin preguntar por los cambios sin guardar y los recupera en el siguiente inicio, incluidos los archivos sin título (*Archivos › Hot Exit*).
- **Arrastrar y soltar**: suelta archivos en un editor para abrirlos, o en un borde para abrirlos en una nueva división. Con **Mayús** pulsada se insertan sus rutas (relativas al archivo) en ese punto; al soltarlos en la terminal se escriben sus rutas entre comillas.

## Paleta de comandos y apertura rápida

- **Ctrl+P** — busca un archivo por nombre. Escribe `:` y un número para ir a una línea.
- **Ctrl+Shift+P** — ejecuta cualquier comando.
- **Ctrl+Shift+O** — salta a un símbolo (función, clase…) del archivo actual.
- **Ctrl+G** — ir a una línea.
- El coreano se puede buscar solo con las consonantes iniciales: `ㅍㅇㅇㄱ` encuentra *파일 열기* (paleta de comandos, apertura rápida y configuración).
- Mientras grabas un atajo, y en la paleta de comandos cuando la interfaz no está en coreano, el método de entrada cambia a inglés y vuelve después (*Área de trabajo › Cambiar a entrada en inglés*).

El cuadro de búsqueda de la parte superior (*centro de comandos*) también abre la apertura rápida.

## Consola de comandos: todo desde el teclado

- **Ctrl+Alt+;** abre la consola de comandos (*Ver › Consola de comandos*), también sobre un diálogo abierto. Escribe `COMMAND.HELP` para ver los grupos de comandos, `COMMAND.SEARCH "save all"` para buscar uno, **Tab** para completar nombres y argumentos, **↑ ↓** para el historial.
- Cada comando de menú tiene un nombre: *Archivo › Guardar todo* es `COMMAND.FILE.SAVE_ALL`, *Git: Pull* es `COMMAND.GIT.PULL`. Los nombres no distinguen mayúsculas, y basta con el final del nombre si es único (`COMMAND.SAVE_ALL`). Los argumentos con espacios van entre comillas, y vale `nombre=valor`.
- **Ctrl+Shift+Alt+;** (o `COMMAND.GUI.INSPECT`) pone un número a todo lo que se puede usar en pantalla. Después `COMMAND.CLICK 12`, `COMMAND.INPUT 23 "texto"`, `COMMAND.SETVALUE 31 75`, `COMMAND.TOGGLE 42`, `COMMAND.FOCUS 5` y `COMMAND.INSPECT 15` actúan sobre ello. Si la pantalla cambió, el número se niega en lugar de tocar otra cosa.
- Los botones de los diálogos van por su función, no por su texto: `COMMAND.CLICK.OK`, `COMMAND.CLICK.CANCEL`, `COMMAND.CLICK.YES`. `COMMAND.GUICLOSE.CURRENT` cierra el diálogo o la ventana emergente del frente como Cancelar.
- `COMMAND.CURSOR.MOVE`, `COMMAND.CURSOR.CLICK`, `COMMAND.CURSOR.DRAG` y `COMMAND.CURSOR.SCROLL` mueven un puntero propio dentro de las ventanas de RYTE (nunca en otra parte de la pantalla) para lienzos y vistas. `COMMAND.INPUT.TEXT` y `COMMAND.INPUT.KEY CTRL+S` escriben texto y pulsan teclas.
- Varias líneas entre `COMMAND.BEGIN` y `COMMAND.END`, o pegadas de una vez, se ejecutan como una macro paso a paso (**Esc** detiene). `COMMAND.MACRO.RECORD nombre` anota lo que ejecutas, menús y atajos incluidos; `MACRO.RUN`, `MACRO.PREVIEW`, `MACRO.DEBUG` y `MACRO.EDIT` lo usan. Las macros conocen `SET`, `$variables`, `REPEAT`, `IF`, `FUNCTION`/`CALL`, `WAIT` y `ON.ERROR CONTINUE`.
- `COMMAND.ALIAS`, `COMMAND.FAVORITE` y `COMMAND.HISTORY` guardan tus nombres cortos y líneas. *Ayuda › Ayuda de comandos* recorre todos los comandos, y `COMMAND.HELP.EXPORT archivo.md` escribe la referencia completa. `COMMAND.SYSTEM.COVERAGE` informa de hasta dónde llegan los comandos.
- Los comandos de menú se ejecutan igual que desde el menú, con las mismas preguntas y el mismo Deshacer. El texto escrito y los valores de ajustes no quedan en el historial guardado ni en el registro.

# Explorador

- Haz clic en una carpeta para abrirla —su flecha gira hacia abajo— y otra vez para cerrarla.
- Un clic abre un archivo (o doble clic, ver *Explorador › Abrir con un clic*).
- Clic derecho: Archivo nuevo, Carpeta nueva, Renombrar, Mover a la papelera, Copiar ruta, Copiar ruta relativa, Mostrar en el Explorador de archivos/Finder y Abrir en terminal.
- Arrastra archivos y carpetas para moverlos (con una confirmación que puedes desactivar).
- Los nombres de archivo muestran su estado como en VS Code: **rojo** si el archivo tiene errores, **amarillo** si tiene advertencias y, si no, el color de Git. Un distintivo tras el nombre muestra el número de problemas y la letra de Git — **M** modificado, **U** sin seguimiento, **A** agregado, **D** eliminado, **R** renombrado, **!** conflicto (p. ej. `2, M`). Las carpetas muestran un punto y el color de su contenido. Los editores abiertos y las pestañas usan los mismos colores (*Explorador › Distintivos de decoración*, *Problemas › Problemas en nombres de archivo*, *Área de trabajo › Colores / Distintivos de decoración en pestañas*).
- Archivos ocultos, nombres excluidos (*Archivos › Excluir*, admite comodines), orden, iconos, sangría y espaciado están en Configuración › Explorador.

- **EDITORES ABIERTOS** (encima de la carpeta) lista los archivos abiertos por grupo de editores; ● marca los no guardados y × los cierra.
- **ESCALA DE TIEMPO** (debajo de la carpeta) muestra el historial local y los commits de Git del archivo activo. Haz clic en una entrada para compararla con el archivo actual; clic derecho para restaurarla.
- Clic derecho en un archivo › **Seleccionar para comparar** y luego clic derecho en otro › **Comparar con '…'** para abrirlos en el editor de diferencias.

**Áreas de trabajo con varias carpetas**: *Archivo › Agregar carpeta al área de trabajo…* pone varias carpetas en una ventana (o abre varias carpetas a la vez, o un archivo `.code-workspace` de VS Code con *Abrir área de trabajo desde archivo…*). Cada carpeta tiene su propio árbol con encabezado; haz clic derecho en el encabezado para agregar o quitar carpetas, buscar en la carpeta o abrir un terminal. *Guardar área de trabajo como…* escribe un archivo `.code-workspace`; la búsqueda, Apertura rápida y el editor de búsqueda abarcan todas las carpetas.
- **Expandir todo y capturas**: el botón ⌄ (o *Explorador: expandir todas las carpetas*) abre todas las carpetas salvo las de *Mantener cerradas al expandir todo* (`node_modules`, `.git`, `build`… por defecto; clic derecho en una carpeta › *Excluir de expandir todo*). Clic derecho › *Ocultar en modo captura* marca archivos y carpetas que *Ver: alternar modo captura* oculta (se ven atenuados con el modo apagado). El botón de imagen abre *Captura del árbol de carpetas*: desmarca entradas, expande o contrae carpetas, mira la vista previa y cópiala o guárdala como PNG.

# Editar código

## Lo básico

Deshacer Ctrl+Z, Rehacer Ctrl+Y, Cortar/Copiar/Pegar Ctrl+X/C/V. Sin selección, Cortar y Copiar toman la línea entera. Tab y Mayús+Tab aumentan y reducen la sangría de las líneas seleccionadas.

- **Mover línea**: Alt+Arriba / Alt+Abajo. **Copiar línea**: Mayús+Alt+Abajo. **Eliminar línea**: Ctrl+Shift+K.
- **Comentar**: Ctrl+/ alterna comentarios de línea y Mayús+Alt+A un comentario de bloque, con el estilo del lenguaje.
- **Cierre automático**: corchetes y comillas se cierran solos; escribir el carácter de cierre lo salta; Retroceso entre un par borra ambos; escribir un corchete con una selección la rodea.
- **Sangría automática**: Intro mantiene la sangría y la aumenta tras `{` o `:`; `}` reduce su propia sangría.
- La **sangría** se detecta al abrir el archivo (tabulaciones o espacios y su ancho).
- **Transformar**: menú Editar › Mayúsculas, Minúsculas, Tipo título, Ordenar líneas.
- **Dar formato al documento** (Shift+Alt+F) usa el servidor de lenguaje; *Formato al guardar* lo hace en cada guardado.

## Varios cursores y selecciones

- Alt+clic agrega un cursor (o Ctrl+clic, ver *Modificador de cursores múltiples*).
- Ctrl+Alt+Arriba / Abajo agrega un cursor en la línea de arriba o de abajo.
- Ctrl+D selecciona la siguiente aparición de la selección; Ctrl+Shift+L las selecciona todas.
- **Alt+Mayús+arrastrar** crea una selección rectangular (de columna).
- Todo lo que escribas se aplica en cada cursor. Escape vuelve a un solo cursor.

## Buscar y reemplazar

Ctrl+F abre la barra de búsqueda y Ctrl+H añade Reemplazar. Activa *Coincidir mayúsculas* (Aa) y *Expresión regular* (.*). Intro va a la siguiente coincidencia y Mayús+Intro a la anterior. Todas se resaltan y se cuentan. Busca en todo el espacio de trabajo con Ctrl+Shift+F.

## Plegado, minimapa y guías

- Haz clic en las flechas del margen o usa Ctrl+Shift+[ y Ctrl+Shift+] para plegar y desplegar; Ctrl+K Ctrl+0 pliega todo y Ctrl+K Ctrl+J despliega todo.
- El minimapa de la derecha muestra el archivo entero; haz clic o arrastra para desplazarte.
- Guías de sangría, reglas, espacios visibles, números de línea (normales, relativos, cada 10) y el resaltado de la línea actual están en Configuración › Editor.

## Zoom

Ctrl+= y Ctrl+- cambian el tamaño de la fuente del editor; Ctrl+0 lo restablece. Ctrl+rueda hace lo mismo. Alt+rueda desplaza más rápido.

## Selecciones, líneas y corchetes

- **Expandir / Reducir selección** (Shift+Alt+Right / Left) amplía la selección a la palabra, la cadena, los corchetes, la línea y el bloque. **Seleccionar línea** es Ctrl+L.
- **Copiar línea arriba / abajo** (Shift+Alt+Up / Down), **Insertar línea debajo / arriba** (Ctrl+Enter / Ctrl+Shift+Enter), **Unir líneas**, **Duplicar selección**.
- Editar › **Líneas**: ordenar ascendente o descendente, invertir, eliminar duplicadas, recortar espacios finales, convertir la sangría en espacios o tabulaciones.
- Editar › **Transformar**: MAYÚSCULAS, minúsculas, Título, snake_case, camelCase, PascalCase y kebab-case.
- **Ir al corchete** (Ctrl+Shift+\) salta al corchete correspondiente; *Seleccionar hasta el corchete* selecciona su contenido. *Alternar modo de selección de columna* hace rectangulares las selecciones con el ratón y Shift+flechas.

## Emmet

En archivos HTML, CSS y similares, escribe una abreviatura y pulsa **Tab**: `ul>li.item$*3` se convierte en una lista de tres elementos, `!` en una página HTML, `.box` en un div y `m10` en `margin: 10px;`. Admite `>`, `+`, `^`, `*N`, numeración con `$`, `#id`, `.class`, `[attr]`, `{text}`, grupos y `lorem`. Desactívalo con *Emmet: Expandir con Tab*.

## Desplazamiento fijo y colores de corchetes

Al desplazarte, las líneas que abren la clase, la función y los bloques actuales se quedan arriba del editor; haz clic en una para ir a ella (*Desplazamiento fijo*). Los corchetes se colorean por nivel de anidamiento y los de cierre sin pareja se muestran como errores (*Colorización de pares de corchetes*).

## Codificaciones, fin de línea y EditorConfig

- Haz clic en la codificación de la barra de estado para **Volver a abrir con codificación** o **Guardar con codificación**: UTF-8, UTF-8 con BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 y más. Con *Adivinar codificación* activado, un archivo que no es UTF-8 válido se abre con la codificación que mejor encaja con sus bytes, y un aviso lo indica.
- Haz clic en LF/CRLF para cambiar el fin de línea y en la sangría para cambiar entre tabulaciones y espacios, cambiar el tamaño o volver a detectarla.
- Se siguen los archivos **.editorconfig**: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` e `insert_final_newline` (*Archivos › EditorConfig*).

# Comodidades

## Pestañas y grupos

- Un clic en el explorador abre una **pestaña de vista previa** (título en cursiva) que el siguiente clic reutiliza; doble clic, editar o Ctrl+K Enter la conservan (*Área de trabajo › Pestañas de vista previa*).
- El clic central cierra una pestaña; doble clic o clic central en la zona vacía de la barra crea un archivo nuevo. Ctrl/⌘+clic y Mayús+clic seleccionan varias pestañas para cerrarlas o arrastrarlas juntas.
- Los archivos con el mismo nombre muestran la carpeta que los distingue (`index.ts · src`). Al pasar el ratón por una pestaña se ven las primeras líneas del archivo.
- Con clic derecho en una pestaña: **color de pestaña**, *Bloquear grupo* (los editores nuevos se abren en otro), *Abrir en ventana nueva* (o arrastra la pestaña fuera de la ventana) y *Dividir abajo*. Las pestañas ancladas solo muestran su icono.
- El botón ▾ lista las pestañas de un grupo. Ctrl+1…9 van a una pestaña (9 es la última). Doble clic en la línea entre grupos los iguala; *Invertir diseño del editor* (Mayús+Alt+0) intercambia filas y columnas.
- Ajustes de *Área de trabajo*: pestañas en varias filas, pestañas del mismo ancho, límite de editores abiertos, agrandar el grupo activo. La división vuelve tras reiniciar y Ctrl+Mayús+T reabre un grupo cerrado.

## Ayudas al escribir

- Los paréntesis y comillas cerrados por ti se ven atenuados hasta que los pasas; el botón { } de la barra de estado activa y desactiva el cierre automático.
- Enter dentro de una cadena la divide como el lenguaje une cadenas; Enter en un comentario lo continúa. Las líneas en blanco pierden la sangría que dejaste en ellas.
- Ctrl+; añade o quita `;` al final de las líneas. *Ordenar comas finales* y *Volver a sangrar la selección* arreglan listas y bloques pegados.
- Las erratas conocidas se corrigen al escribir (`teh` → `the`); Deshacer devuelve lo escrito. Añade las tuyas en *Editor › Correcciones propias*.
- *Editor › Pasos de deshacer* deshace por palabras o por pausas; *Archivo › Historial de deshacer…* vuelve a cualquier paso. *Revertir archivo* también se puede deshacer.
- El botón **AB** de Reemplazar conserva mayúsculas: `foo` → `bar`, `Foo` → `Bar`, `FOO` → `BAR`.

## Copiar y pegar

- Ctrl+C sin selección hace destellar la línea copiada. El código copiado conserva sus colores de sintaxis en documentos y correos. *Copiar sin sangría* y *Copiar referencia…* (ruta:línea, Markdown, enlace remoto) están en Herramientas › Archivos.
- Tras pegar, un pequeño botón ofrece: texto sin formato, sangría ajustada u original, como cadena o **JSON como tipos** (TypeScript, Python, Go, Rust, C#, Java, Kotlin, Swift, C++).
- En Markdown, pegar un enlace sobre texto seleccionado crea `[texto](enlace)`, las celdas de hojas de cálculo se vuelven una tabla y el texto con formato de la web se vuelve Markdown.
- Los archivos copiados en el gestor de archivos se pegan como rutas relativas en el editor y como archivos en el explorador (allí Ctrl+C / Ctrl+V copian archivos).

## Más copiar, pegar y arrastrar

- Con varios cursores, pegar tantas líneas como cursores da a cada cursor su línea. Una captura pegada en Markdown pide un nombre de archivo; el texto pegado que parece una contraseña o una clave de API genera un aviso.
- **Alt+soltar** un archivo de código sobre el código inserta su línea `#include` / `import` / `require`; las imágenes soltadas en HTML o CSS se vuelven `<img>` / `url()`. Al arrastrar texto seleccionado se ve dónde cae; con Alt se copia en lugar de mover. Una pestaña soltada en la terminal escribe su ruta y en Finder / el Explorador copia el archivo. El texto arrastrado a una carpeta del explorador se vuelve un archivo nuevo.
- Los **códigos de color** (`#e53935`, `rgb()`, `hsl()`) llevan delante una pequeña muestra; al hacer clic eliges un color y el código cambia con la misma notación (*Editor › Muestras de color*).

## Orientarse

- Ctrl+F con varias líneas seleccionadas busca solo dentro de ellas (≡). La barra de búsqueda muestra `3 / 27`, la barra de desplazamiento marca coincidencias y problemas y, al pasar el ratón, muestra el código de esa altura. La barra de búsqueda se puede arrastrar y recuerda sus opciones por archivo. Dos veces Escape borra los resaltados.
- Tras ir a una definición, `← archivo:línea` en la barra de estado te devuelve; un clic en `Lín, Col` abre Ir a la línea. F8 / Mayús+F8 muestran el problema bajo su línea. Alt+F3 / Mayús+Alt+F3 van a la siguiente / anterior aparición de la palabra.
- Ctrl+P muestra primero los archivos recientes y entiende `main.cpp:42`, `main.cpp@run` y trozos de ruta como `ui/main`. En Ir al símbolo (Ctrl+Mayús+O), `:` agrupa por tipo. Ctrl+Mayús+; lleva el teclado a la ruta de navegación. Un clic en una línea fija va al final del bloque; Ctrl+clic, al principio.
- La búsqueda (Ctrl+Mayús+F) tiene chips para archivos abiertos, archivos cambiados y la carpeta actual; doble clic en un resultado cambia esa línea ahí mismo. Las líneas cambiadas desde que abriste el archivo llevan una marca fina en el margen.

## Archivos

- En el explorador, escribe para saltar a un nombre (también con las consonantes iniciales coreanas) y pulsa **Espacio** para verlo sin abrir una pestaña. Los archivos nuevos sugieren la extensión habitual de la carpeta; al renombrar se selecciona el nombre sin la extensión. Clic derecho: *Duplicar*, *Expandir / Contraer todo*, *Añadir a favoritos*, *Convertir* finales de línea o codificación. Los botones de arriba contraen carpetas, muestran archivos ocultos y excluidos, siguen el archivo activo y cambian el orden (también por tamaño). Con varios archivos seleccionados aparece una barra con Copiar, Comparar, Preparar y Papelera. Los archivos cambiados hace poco llevan un punto.
- Al renombrar un archivo se ofrece actualizar las líneas de import que lo nombran. Abrir un archivo fuera del área de trabajo ofrece añadir su carpeta. Los archivos grandes pueden abrirse en solo lectura. Los de solo lectura muestran 🔒 y se guardan con *Guardar como*. Si un archivo cambia en el disco mientras tienes cambios sin guardar, una barra ofrece Comparar, Mantener los míos y Usar la versión del disco. Al guardar se vuelve a crear una carpeta borrada.

## Más ayudas de edición

- **Ctrl+Alt+'** alterna las comillas de la cadena del cursor (' → " → `) y corrige los escapes. *Cambiar los corchetes o comillas que rodean…* cambia `( )` por `[ ]`, `" "`, etc.; *Quitar los corchetes o comillas que rodean* los elimina. **Ctrl+Alt+I** selecciona dentro de los corchetes o comillas más cercanos, y de nuevo los incluye.
- **Ctrl+Alt+T** (*Alternar valor*) invierte el valor del cursor: `true` ↔ `false`, `on` ↔ `off`, `left` ↔ `right`, `==` ↔ `!=`, `&&` ↔ `||` … (añade los tuyos en *Editor › Valores propios para alternar*). *Duplicar y comentar el original* deja una copia comentada encima. *Rodear con…* envuelve las líneas seleccionadas en `if`, `for`, `try`, una región o una etiqueta del lenguaje del archivo.
- **Macros**: Ctrl+Alt+R inicia y detiene la grabación de lo que escribes en el editor (la barra de estado muestra ● mientras graba), Ctrl+Alt+P la reproduce como un solo paso de deshacer.
- Movimiento: Ctrl+Alt+← / → (⌃⌥ en macOS) se mueven por partes de palabras camelCase y snake_case; con Mayús seleccionan y con Retroceso / Supr borran. Ctrl+↑ / ↓ (⌃RePág / ⌃AvPág en macOS) desplazan una línea sin mover el cursor. Ctrl+K L pone la línea del cursor en el centro, arriba y abajo. Ir a la línea (Ctrl+G) acepta también `50%`, `+10`, `-5` y `$`.
- Plegado: Ctrl+K Ctrl+1 … 5 pliegan ese nivel, Ctrl+K Ctrl+/ pliega los comentarios de bloque, Ctrl+K Ctrl+- pliega todo salvo alrededor del cursor, Ctrl+K Ctrl+L alterna el plegado del cursor. Ctrl+K Ctrl+P va a la línea que abre el bloque contenedor.
- Ir: Alt+F5 / Mayús+Alt+F5 al cambio siguiente / anterior (Git), Ctrl+F8 / Ctrl+Mayús+F8 solo al error siguiente / anterior, **Alt+O** entre encabezado y fuente de C/C++, *Ir al archivo de prueba o de implementación* entre `foo.ts` y `foo.test.ts`, `util.py` y `test_util.py` …
- Opciones: *Bajar después de comentar*, *Formatear al pegar*, *Recortar solo las líneas cambiadas*, *Conversión de números al pasar el ratón* (hexadecimal, binario, octal y carácter), *Modo de enfoque* (atenúa todo salvo el bloque del cursor).

## Elementos numerados, mosaico y capturas de código

- **Elementos numerados** (*Herramientas › Elementos numerados*, en las líneas seleccionadas o en todo el archivo): *Renumerar desde 1* corrige una lista después de borrar o mover un elemento (1. 3. 4. pasa a 1. 2. 3., y una lista que empieza en 123 empieza en 1); *Renumerar desde el primer número* cuenta desde donde empieza la lista. Las listas anidadas cuentan por separado. *Comprobar numeración* enumera números saltados, repetidos o desordenados sin cambiar nada; *Cambiar estilo…* alterna entre 1. 1) (1) a. A. i. I. 가. ① 1번; *Invertir el orden* da la vuelta a los elementos (con sus líneas). En Markdown y texto plano se usan todas las líneas; en código solo cambian los comentarios y el texto de una cadena como `print("2. …")`, así que el código no se toca. Las fechas como `2024. 3. 15.`, los títulos, los bloques de código y las listas de un solo elemento se dejan igual.
- **Mosaico** (*Mosaico en la selección* en el menú contextual del editor o en la paleta): tapa el código seleccionado en pantalla para capturas, directos y pantalla compartida. El texto sigue en el archivo y se puede editar; el mosaico sigue a las ediciones. Haz clic derecho otra vez para *Quitar mosaico*, o usa *Quitar todos los mosaicos*.
- **Capturas de código** (*Captura de código…*): las líneas seleccionadas (o el archivo) como imagen con sus colores, números de línea y marco de ventana. Dibuja encima con lápiz, pluma, pincel, resaltador, rectángulo, elipse, flecha y texto, y arrastra un mosaico sobre lo que quieras ocultar; Ctrl+Z deshace. Los mosaicos y los secretos ocultos del editor siguen ocultos en la imagen. **Copiar** la lleva al portapapeles, **Guardar PNG…** la guarda.

## Archivos comprimidos y programas

- **Convertir sonido y vídeo** (*Designer Studio: Convertir sonido o vídeo…*, o *Convertir…* en archivos y carpetas del explorador): suelta o añade muchos archivos, elige el formato — MP3, M4A, OGG, Opus, FLAC, WAV, AIFF, WMA, MP4, MOV, MKV, WebM, AVI, M4V o GIF — y la calidad, y pulsa **Convertir**. *Conservar las pistas* reempaqueta MP4 / MOV / MKV / M4V sin volver a codificar (rápido, sin pérdida). Nunca se sobrescriben archivos; doble clic en uno terminado para mostrarlo. Usa ffmpeg si está instalado (todos los formatos) con los codificadores que ese ffmpeg tenga; sin ffmpeg, el sonido se convierte con el códec propio de RYTE.
- **Archivos comprimidos** (.zip, .7z, .rar, .tar, .tar.gz, .tar.xz, .tar.bz2, .tar.zst, .iso, .cab, .xar, .cpio, .lzh, .deb, .rpm) se abren como lista de sus archivos: **Extraer todo…**, **Extraer selección…** y doble clic para abrir un archivo en RYTE. En el explorador, clic derecho en un archivo comprimido para *Extraer aquí* o *Extraer en…*, y en cualquier archivo o carpeta para *Comprimir…* (ZIP, 7z, tar.gz, tar.xz, tar.bz2, tar o ISO). Los ZIP pueden tener contraseña: **AES-256** (lo abren 7-Zip, WinZip, Keka y RYTE) o **ZipCrypto** (débil, pero lo abre cualquier descompresor). RYTE pide la contraseña cuando un ZIP la necesita. La extracción nunca escribe fuera de la carpeta elegida. Los formatos distintos de ZIP usan bsdtar, incluido en macOS y en Windows 10 o posterior; en Linux instala libarchive-tools.
- **Ejecutar y Abrir con**: clic derecho en un programa o instalador en el explorador para **Ejecutar** (.app, .pkg, .dmg en macOS; .exe, .msi, .bat en Windows; .AppImage, .deb, .run y ejecutables en Linux; scripts; un programa de Windows con Wine si está instalado). RYTE pregunta antes de iniciar nada. **Abrir con…** (explorador, o la paleta para el archivo abierto) abre el archivo en otro programa; *Ejecutar programa…* elige uno para ejecutar.
- **Empaquetar un programa**: *Empaquetar programa como app o instalador…* (o clic derecho en un programa o su carpeta › **Empaquetar como app o instalador…**) crea a partir de un programa compilado una **.app** y un **.dmg** de macOS, un **.deb** de Debian/Ubuntu, un **.pkg.tar.zst** de Arch o un instalador **.exe** de Windows. Elige el archivo, o la carpeta y el programa que se inicia en ella, y luego el nombre, la versión, el identificador, la descripción, el responsable y un icono PNG opcional. Los paquetes de Linux se instalan en `/opt/<nombre>` con un comando en `/usr/bin` y una entrada de menú. El .dmg necesita macOS (hdiutil), el .pkg.tar.zst necesita zstd y el .exe necesita NSIS (`makensis`). Un programa solo funciona en el sistema para el que se compiló.

## Más de archivos, terminal y Git

- Menú Archivo: *Nuevo archivo desde el portapapeles* (adivina el lenguaje), *Nuevo archivo junto al archivo activo…*, *Reabrir editor cerrado…* (una lista), *Abrir con la aplicación predeterminada*, *Copiar contenido del archivo* (también en pestañas y en el Explorador), *Comparar selección con el portapapeles*, *Imprimir…* y *Exportar como HTML…*. Al guardar un archivo sin título se sugiere un nombre a partir de su primer encabezado, clase o línea.
- Editar › *Copiar código como imagen* / *Guardar código como imagen…* dibujan la selección (o un archivo corto) con sus colores. Ver › *Alternar siempre visible*, *Alternar panel maximizado* (o doble clic en una pestaña del panel).
- En la terminal, **Ctrl+F** busca en la salida, historial incluido. *Terminal: abrir la salida en el editor*, *guardar salida como…* e *insertar ruta del archivo activo* están en el menú Terminal.
- La barra de estado muestra quién cambió por última vez la línea del cursor y cuándo (haz clic para ver el commit). Menú Git: *mostrar el commit de la línea actual*, *copiar hash del commit*, *almacenar provisionalmente / quitar el archivo actual*, *descartar cambios del archivo actual*, *almacenar provisionalmente las líneas seleccionadas* (solo los cambios que tocan la selección), *comparar archivo con una rama…*. Editar › *Corregir todo* pide al servidor de lenguaje sus correcciones automáticas.

## Barra de estado, paleta y paneles

- Al seleccionar una palabra se muestra cuántas veces aparece en el archivo. *Temporizador de concentración: iniciar / detener* cuenta 25 minutos de concentración y luego un descanso (duraciones en *Workbench*); haz clic en el tiempo para ver opciones.
- En la paleta de comandos, `=` y un cálculo (`=1920/3`) muestra el resultado; Intro lo copia.
- Buscar (Ctrl+F): **Alt+Intro** pone un cursor en cada coincidencia; ⋯ copia las coincidencias o las líneas coincidentes. El panel Problemas tiene filtro, botón de solo errores y *Copiar todos los problemas*; el menú contextual del panel Salida lo abre en un editor, lo copia todo, ajusta líneas o lo borra.
- *Ir › Nombrar este marcador…* da a un marcador un nombre que muestra la lista de marcadores.

# Datos, HTTP, pruebas y sesiones

## Tablas, árboles JSON, bytes y bases de datos

- *Ver › Abrir como tabla (CSV / TSV)* muestra el archivo activo como tabla a su lado. Ordena con un clic en el encabezado (los números se ordenan como números), filtra todas las columnas o una, cambia el delimitador y si la primera fila es encabezado. Editar una celda cambia solo ese campo en el archivo; el estado muestra la suma y el promedio de los números seleccionados. *Copiar como TSV* y *Mostrar la fila en el origen* están en el menú contextual.
- *Ver › Abrir como árbol (JSON)* muestra JSON (se permiten comentarios y comas finales) como árbol. Busca con siguiente / anterior, copia la ruta (`$.items[0].name`), el valor o la clave, edita un valor o salta a él en el origen. Mientras el texto no es válido se conserva el último árbol correcto y se muestra el error.
- Los binarios se abren en el **editor hex** (también *Abrir en editor hex* en cualquier archivo). Escribe dígitos hex o, tras **Tab**, texto; los bytes cambiados se colorean hasta guardar. Ctrl+F busca hex o texto, Ctrl+G va a un desplazamiento; el inspector lee los bytes del cursor como enteros, flotantes y UTF-8 en little o big endian. Los archivos de más de 512 MB se abren de solo lectura.
- Los ejecutables y bibliotecas (**ELF**, **PE** .exe / .dll, **Mach-O** incluidos los universales) se abren en el **inspector de binarios**: formato, arquitectura, punto de entrada y SHA-256 arriba, y pestañas de secciones (con entropía; en rojo por encima de 7,2 significa empaquetado, comprimido o cifrado), símbolos, importaciones, exportaciones, bibliotecas enlazadas y cadenas (ASCII y UTF-16). Cada pestaña tiene filtro, ordena por cualquier columna y copia las filas seleccionadas; doble clic en una fila muestra sus bytes en el editor hex. *Abrir para ingeniería inversa…* arriba lo abre en el espacio de ingeniería inversa (abajo).
- Los archivos `.db`, `.sqlite` y `.sqlite3` se abren como **base de datos**: tablas, vistas e índices con número de filas; la pestaña Datos filtra con WHERE y edita filas (*Guardar cambios* / *Revertir*), Estructura muestra columnas y SQL, y la pestaña SQL ejecuta la sentencia del cursor con **Ctrl+Intro**.

## Cuadernos de Jupyter

- Los archivos `.ipynb` se abren como **cuaderno**: celdas de código, Markdown y sin formato, cada una con su propio editor. Un archivo `.ipynb` vacío se convierte en un cuaderno nuevo con una celda de código.
- **Mayús+Intro** ejecuta la celda y pasa a la siguiente (añadiendo una al final), **Ctrl+Intro** la ejecuta y se queda, **Alt+Intro** la ejecuta y añade una celda debajo. *Ejecutar todo*, *Interrumpir*, *Reiniciar* y *Borrar salidas* están arriba; ▶ ↑ ↓ y la papelera de cada celda la ejecutan, mueven y eliminan, y el menú cambia su tipo.
- Las celdas se ejecutan en un único proceso de Python que conserva sus variables, con el intérprete elegido en *Python: Select Interpreter*. RYTE incluye su propio kernel pequeño, así que no hace falta instalar Jupyter; solo se ejecutan cuadernos de Python.
- Debajo de cada celda: el texto impreso, los errores con la línea de la celda, los resultados (tablas HTML como las de pandas, Markdown, imágenes PNG / JPEG / SVG) y las figuras de matplotlib. `input()` pregunta en un diálogo y `display()` muestra más de un resultado. Las salidas se guardan en el archivo en el formato de Jupyter.
- Las celdas Markdown se muestran renderizadas tras Mayús+Intro o Escape; haz doble clic para editarlas de nuevo.

## Cliente de bases de datos

- *Herramientas › Base de datos: abrir el cliente de base de datos* abre una pestaña **Base de datos** para servidores **PostgreSQL** y **MySQL / MariaDB**. *Nueva conexión…* pide host, puerto, usuario, contraseña y base de datos; la contraseña va al llavero del sistema (Llavero de macOS, Administrador de credenciales de Windows, Secret Service) y el resto a `databases.json` en la carpeta de datos de RYTE.
- RYTE habla con el servidor mediante su propio cliente de línea de comandos, `psql` o `mysql` / `mariadb`, así que sus métodos de acceso (SCRAM, TLS, `~/.pgpass`, archivos de opciones) funcionan. Instala las herramientas cliente si faltan (en macOS: `brew install libpq` o `brew install mysql-client`).
- A la izquierda aparecen esquemas, tablas (las vistas llevan un ojo) y columnas con sus tipos; doble clic en una tabla muestra sus primeras 1000 filas.
- El editor SQL tiene resaltado; **Ctrl+Enter** ejecuta la sentencia del cursor o la selección (entiende `;` dentro de cadenas, comentarios y cuerpos `$$`). Los resultados muestran hasta 10.000 filas; NULL aparece en cursiva. *Exportar CSV…* guarda la cuadrícula.
- Las filas de una tabla con clave primaria se pueden editar: doble clic en una celda, o clic derecho › *Establecer en NULL*; las celdas cambiadas se resaltan y *Guardar cambios* (Ctrl+S) las escribe en una sola transacción (*Revertir* las deshace).

## Docker

- *Herramientas › Docker: abrir contenedores e imágenes* abre una pestaña **Docker**. Usa el comando `docker`, así que funciona con lo que tenga configurado: Docker Desktop, OrbStack, Colima, un `DOCKER_HOST` remoto o un contexto.
- **Contenedores** lista cada contenedor con su imagen, estado y puertos, agrupados por proyecto de Compose; los que están en ejecución llevan una marca verde de reproducción. Selecciona uno o varios para *Iniciar*, *Detener*, *Reiniciar* o *Eliminar* (eliminar pregunta antes). *Registros* sigue el registro en una terminal y *Shell* (o doble clic) abre bash, o sh, dentro de un contenedor en ejecución.
- **Imágenes** lista las imágenes con su tamaño; *Eliminar* borra las seleccionadas.
- *Compose up* (`up -d --build`) y *Compose down* se ejecutan en una terminal con el `compose.yaml` / `docker-compose.yml` del espacio de trabajo.
- Las listas se actualizan cada 3 segundos mientras la pestaña está visible.

## Capturas de paquetes

- Al abrir un archivo `.pcap` o `.pcapng` (de tcpdump o Wireshark) se ven sus paquetes: hora, origen, destino, protocolo, longitud y un resumen. RYTE decodifica tramas Ethernet, VLAN, loopback y Linux cooked, IPv4, IPv6, ARP, TCP, UDP, ICMP, preguntas y respuestas DNS, líneas de petición y estado HTTP, y el nombre del servidor en un Client Hello de TLS.
- El filtro admite palabras que deben coincidir todas: un protocolo (`tcp`, `dns`, `tls` …), `ip.addr==`, `ip.src==`, `ip.dst==`, `tcp.port==`, `udp.port==`, `port==` o cualquier texto; `!` delante niega una palabra (`tcp !http`).
- Al seleccionar un paquete se ven sus capas y campos; al seleccionar un campo se resaltan sus bytes en el volcado hexadecimal.
- **Seguir flujo TCP** muestra la conversación TCP del paquete seleccionado como texto, ambas direcciones en orden y sin retransmisiones. RYTE lee capturas; no captura.

## Puertos, perfiles de entorno, registros y más

- **Puertos**: *Puertos: mostrar puertos en escucha y procesos* lista los puertos TCP en los que escuchan los programas de este equipo (3000, 8080 …) con el proceso, el PID y el usuario, y se actualiza cada 3 segundos. Filtra por puerto, proceso o PID; **Detener proceso** pide al programa que salga y **Forzar salida** lo detiene al instante (ambos preguntan antes). Úsalo cuando un puerto «ya está en uso».
- **Perfiles de entorno**: pon `.env.dev`, `.env.staging`, `.env.prod` … en la carpeta del proyecto y elige uno con *Entorno: cambiar perfil…* o el elemento `env:` de la barra de estado. Los terminales, compilaciones, pruebas y depuraciones que inicies después reciben `.env` más el archivo elegido; las herramientas de IA y Git no. Un perfil llamado prod, production o live se muestra en rojo y pregunta antes de cambiar a él. `{{$dotenv NAME}}` en las solicitudes .http también usa el perfil elegido.
- **Registros filtrados**: *Ver › Abrir como registro filtrado* muestra un registro o cualquier archivo de texto grande, de solo lectura, con solo las líneas que quieres: palabras para mostrar y para ocultar (separadas por comas), o solo errores y advertencias, que se colorean. Haz doble clic en una línea para abrirla en el editor. El archivo no cambia.
- **Elementos fijados del portapapeles**: *Fijar un elemento del portapapeles…* deja un fragmento copiado arriba en *Pegar del historial del portapapeles* (Ctrl+Alt+V), también tras reiniciar; *Desfijar un elemento del portapapeles…* lo quita.
- **Restos antes de un commit**: cuando las líneas preparadas añaden notas TODO / FIXME o salida de depuración (console.log, debugger, print(, dbg!, var_dump, breakpoint()), RYTE las lista y pregunta antes de hacer commit. Se desactiva con `git.checkLeftovers`.
- **WebSocket**: en el Banco de API elige *WebSocket* (o escribe una dirección `ws://` / `wss://` y pulsa Cargar), conecta, escribe un mensaje en Cuerpo y pulsa Enviar; los mensajes enviados y recibidos se listan con la hora.
- **El botón de la caja**, al final de la barra superior, reúne todo esto en un menú, con *Comprobar restos en los commits* para activar o desactivar la comprobación.

## Laboratorio: zona de gráficas, viaje en el tiempo y llamadas en 3D

El botón del rayo, al final de la barra superior, reúne todo esto y además *Colaborar* para programar en pareja.

- **Zona de gráficas** (*Gráficas: abrir zona de gráficas*): escribe una fórmula de x por línea (`y = a*sin(k*x - w*t)`). Los demás nombres se vuelven deslizadores de -10 a 10, y ▶ hace que `t` cuente segundos para que la curva se mueva. Arrastra para desplazar, usa la rueda para ampliar alrededor del ratón y haz doble clic para restablecer. La trigonometría va en radianes.
- **Viaje en el tiempo para Python** (*Viaje en el tiempo: grabar este archivo de Python*): ejecuta el archivo `.py` abierto y graba cada línea que ejecuta con sus variables locales. La pestaña se abre debajo del código; arrastra el deslizador o usa las flechas para avanzar y retroceder, y el editor sigue la línea. Los valores cambiados se colorean; doble clic en una variable lleva a la línea que la cambió por última vez; ↑ vuelve a donde se llamó la función. Si el programa falló, empieza en la línea que lanzó la excepción. *Guardar traza…* conserva la ejecución como archivo `.trace` y *Viaje en el tiempo: abrir traza…* la vuelve a abrir. Solo se graban tus archivos (no las bibliotecas), los valores se muestran como texto (`repr`) y la grabación se detiene tras 100.000 líneas.
- **Llamadas en 3D** (una pestaña del **Mapa de código**): las 300 funciones más conectadas como una nube; las que se llaman entre sí quedan juntas y el color es el archivo. Arrastra para girar, rueda para ampliar, clic en una función para ver a quién llama (naranja) y quién la llama (azul), doble clic para abrirla.

## Solicitudes HTTP

- En un archivo `.http` o `.rest`, escribe `MÉTODO URL`, encabezados, una línea en blanco y el cuerpo; separa solicitudes con `###`. `@nombre = valor` define una variable que se usa como `{{nombre}}`; `{{$uuid}}`, `{{$timestamp}}`, `{{$randomInt}}`, `{{$processEnv NOMBRE}}` y `{{$dotenv NOMBRE}}` vienen incluidos, y `< archivo.json` envía un archivo como cuerpo.
- Pulsa ▶ arriba a la derecha del editor o **Ctrl+Alt+Intro** para enviar la solicitud del cursor. La respuesta se abre al lado con estado, tiempo y tamaño; el JSON se formatea y las imágenes se muestran. *Copiar solicitud como curl* y *Pegar curl como solicitud* convierten en ambos sentidos.

## Grafo de Git y rebase interactivo

- *Git › Mostrar grafo* dibuja las ramas como carriles con etiquetas de ramas y tags. Busca, muestra todas las ramas o solo la actual, y elige un commit para ver su mensaje y archivos cambiados (doble clic en un archivo para su diff). Con clic derecho en un commit puedes hacer checkout, crear rama o tag, cherry-pick, revert, reset (soft / mixed / hard) o iniciar un rebase desde ahí.
- *Git › Rebase interactivo…* lista los commits posteriores a la base elegida. Cambia cada acción (pick, reword, squash, fixup, drop) con el combo o las teclas p r s f d, y mueve commits con **Alt+↑ / ↓**. Los cambios sin commit se apartan y se recuperan. Si un conflicto detiene el rebase, resuélvelo y usa *Continuar rebase*, *Omitir commit en el rebase* o *Abortar rebase*.

## Scripts y pruebas

- La sección **SCRIPTS** del Explorador lista los scripts de package.json (con npm, pnpm, yarn o bun según el archivo de bloqueo), Makefile, justfile, Taskfile, composer.json y deno.json, además de comandos cargo y go. Doble clic para ejecutar en la terminal; *Ejecutar script…* elige uno desde la paleta.
- El panel **Pruebas** encuentra pruebas de pytest, Go, Rust, Jest / Vitest y CTest. Ejecuta todas, un archivo o una prueba, vuelve a *Ejecutar pruebas fallidas* y selecciona una prueba para ver su salida. Al terminar, una notificación muestra los totales.
- **Java y Kotlin:** el panel Pruebas también encuentra pruebas JUnit (`@Test`, `@ParameterizedTest`) y las ejecuta por módulo con el wrapper de Gradle o Maven del proyecto; los resultados salen de los informes XML de JUnit. Los errores de Maven y del compilador de Kotlin van al panel Problemas. *Java: Tareas de Gradle o Maven…* lista las tareas u objetivos para ejecutar, y *Java: Mostrar árbol de dependencias* muestra las dependencias en una terminal.

## Sesiones

- *Archivo › Sesiones › Guardar pestañas como…* guarda las pestañas abiertas y el diseño con un nombre; *Cambiar…* cierra las pestañas y abre las de la sesión, *Eliminar…* borra una.
- Con *Las pestañas siguen la rama de Git* (activado por defecto), al cambiar de rama se recuerdan las pestañas de la rama que dejas y se reabren las que tenías en la otra.

# Depuración, seguridad y GitHub

## Puntos de interrupción, de registro y valores en línea

- Haz clic derecho en el margen de puntos de interrupción (a la izquierda de los números de línea) para *Agregar punto de interrupción condicional…*, *Agregar punto de registro…*, *Editar*, *Deshabilitar* y *Quitar*. Una condición detiene solo cuando la expresión es verdadera, un número de aciertos solo en ciertas pasadas (`5`, `>= 10`, `% 3`), y un punto de registro escribe su mensaje en la consola de depuración sin detenerse, con las `{expresiones}` sustituidas. Los puntos de registro se dibujan como rombos, los condicionales con una barra y los deshabilitados huecos.
- En pausa, los valores de las variables locales aparecen al final de las líneas de la función actual que las usan (ajuste *Valores en línea*).

## Cobertura de código

- *Ejecutar › Cobertura: cargar informe…* lee el informe de cobertura que escribieron tus pruebas: **LCOV** (`lcov.info`: lcov, `llvm-cov export -format=lcov`, gcovr, Jest, c8, nyc, cargo llvm-cov), **Cobertura XML** (`coverage.xml`: pytest-cov, coverage.py, gcovr, .NET coverlet) o un perfil de **Go** (`go test -coverprofile=coverage.out`). Se ofrecen primero los informes más recientes encontrados en el espacio de trabajo.
- *Cobertura: ejecutar el archivo de Python actual* y *Cobertura: ejecutar pruebas de Python (pytest)* ejecutan Python con el trazador de líneas propio de RYTE, así que no hay que instalar nada. Solo cuentan los archivos del espacio de trabajo, no los entornos virtuales ni site-packages.
- La pestaña **Cobertura** muestra cada archivo con su porcentaje, líneas cubiertas y líneas de código (ordenable y con filtro); doble clic en un archivo lo abre en su primera línea que nunca se ejecutó. En los editores, las líneas ejecutadas se tiñen de verde y las nunca ejecutadas de rojo; *Mostrar en los editores* lo desactiva y cerrar la pestaña lo quita.
- El informe se vigila: vuelve a ejecutar las pruebas en la terminal y la pestaña y los editores se actualizan.

## Perfilado

- *Ejecutar › Perfilar el archivo de Python actual* ejecuta el archivo `.py` abierto con el muestreador de RYTE, que registra la pila aproximadamente cada milisegundo (el bloqueo de Python entre hilos hace que sean menos); no hay que instalar nada. *Ejecutar › Perfilar programa…* pide un programa y sus argumentos y lo muestrea con `/usr/bin/sample` en macOS o `perf` en Linux; compílalo con información de depuración (`-g`) para ver archivos y líneas.
- El resultado se abre en una pestaña. **Gráfico de llamas**: cada cuadro es una función, tan ancho como su parte de las muestras, con lo que llamó debajo. Haz clic en un cuadro para ampliarlo, de nuevo o Escape (o *Restablecer zoom*) para alejar, doble clic para abrir el código; la información emergente muestra las muestras totales y propias. **Funciones** lista todas las funciones por tiempo propio (*Propio*) e incluyendo lo que llamaron (*Total*); doble clic en una fila para abrirla. **Salida** muestra lo que imprimió el programa.
- *Buscar una función* resalta los cuadros que coinciden y filtra la lista. *Detener* termina el programa y muestra lo muestreado hasta entonces. En Windows no se pueden perfilar programas nativos.

## launch.json

- *Ejecutar › Depurar: seleccionar e iniciar la depuración…* lista las configuraciones de `.vscode/launch.json`: `debugpy` / `python`, `lldb-dap` / `cppdbg` / `gdb` y `coreclr`, con `launch` o `attach`, sustituciones por sistema y variables como `${workspaceFolder}` y `${file}`. Un `preLaunchTask` de tasks.json se ejecuta antes y la depuración empieza si termina bien. F5 inicia la configuración elegida la última vez en la carpeta; elige *Archivo actual* para volver.
- *Depurar: abrir launch.json* crea uno para el lenguaje del archivo activo.

## GitHub

- *Git › GitHub › Pull requests…* e *Issues…* listan las abiertas del repositorio `origin`. Una pestaña muestra la descripción, comentarios, ramas y etiquetas, con *Abrir en el navegador*, *Extraer* (en una rama local `pr-N`) y *Copiar enlace*. *Crear pull request…* sube la rama si hace falta y abre la página de comparación de GitHub.
- Los repositorios públicos no necesitan nada. Para los privados define `GH_TOKEN` (o `GITHUB_TOKEN`) o inicia sesión con la CLI de GitHub (`gh auth login`); RYTE nunca guarda el token.

## Seguridad

- **Secretos**: las claves de API, tokens, claves privadas y contraseñas del código se marcan como advertencias y se dibujan como puntos hasta que el cursor o el ratón están en su línea. Antes de un commit se revisan las líneas preparadas y RYTE pregunta antes de que un secreto entre en el historial. *Herramientas › Seguridad › Mover secreto a .env* reescribe la línea para leer una variable de entorno y añade `.env` a `.gitignore`; *Buscar secretos en el área de trabajo* y *en el historial de Git* buscan más. Marca una falsa alarma con `ryte:ignore-secret` o lista rutas en `.ryte/secrets-ignore`.
- **Código arriesgado**: reglas integradas señalan SQL construido con cadenas, `eval`, `pickle`, `yaml.load`, `shell=True`, `innerHTML`, `strcpy`, hashes rápidos de contraseñas y comprobaciones de certificados desactivadas, con el riesgo y un ejemplo seguro. Con Semgrep instalado, *Ejecutar Semgrep* revisa más (ajuste *Reglas de Semgrep*). Añade `ryte:ignore-security` a una línea para omitirla.
- **Dependencias**: *Buscar vulnerabilidades en dependencias* lee los archivos de bloqueo (npm, pnpm, yarn, pip, Poetry, Pipenv, Cargo, Go, Composer) y consulta las versiones exactas en OSV.dev. El informe agrupa los avisos por gravedad con las versiones corregidas; el menú ejecuta la actualización en la terminal. Solo se envían nombres y versiones de paquetes.

## Edición de terminal (ryte)

`ryte` es RYTE en la terminal, para sesiones SSH, servidores y quien no quiera tocar el ratón. `ryte` o `ryte archivo:línea` abre un IDE solo con teclado: explorador, búsqueda en archivos, Git, esquema, pestañas, editores divididos, buscar y reemplazar, terminal integrada, colores de sintaxis y el mismo settings.json que esta app. Las imágenes se dibujan con celdas de color o se describen con palabras.

**F1** muestra todos los comandos, **F10** abre los menús, **Ctrl+P** va a un archivo, **F6** pasa entre barra lateral, editor y panel, **Ctrl+J** muestra la terminal. Los tamaños también cambian con el teclado: Alt+Shift+←/→ la barra lateral, Ctrl+Alt+↑/↓ el panel.

Con un subcomando es una caja de herramientas para scripts: `ryte settings get/set`, `hex`, `inspect` (ELF / PE / Mach-O), `strings`, `hash`, `json`, `csv`, `search --replace`, `diff`, `git`, `image`, `run`, `tasks` y más. `ryte --help` los lista; `ryte --list-args` muestra los 298 argumentos.

Cómo obtenerlo: el instalador de Windows puede añadirlo al PATH; el paquete Debian instala `ryte` y `ryte-gui`; en macOS ejecuta *Ayuda › Comando de shell: instalar el comando 'ryte' en PATH*. `ryte --gui` abre esta app.

## Chat de IA

El botón ✦ de la barra de actividad (**Ctrl+Alt+A**, menú **IA**) abre un chat con el servicio de IA que elijas: Anthropic (Claude), OpenAI, Google AI Studio (Gemini), OpenRouter, NVIDIA NIM, xAI (Grok), Ollama en este equipo o cualquier servidor compatible con OpenAI añadido en *Configuración › IA › Proveedores de IA*. Escribe tú el nombre del modelo o pulsa el botón de lista para pedirle al servicio sus modelos. *IA: Configurar clave de API…* guarda las claves en el llavero del sistema (Llavero de macOS, Administrador de credenciales de Windows, Secret Service en Linux), nunca en settings.json; la variable de entorno del proveedor también sirve.

Las respuestas llegan en directo. La IA puede leer, listar y buscar archivos de la carpeta abierta, cargar skills y llamar herramientas MCP; pregunta antes de escribir un archivo, ejecutar un comando o leer fuera de la carpeta. Los chats se guardan y vuelven desde el historial (botón del reloj). *IA: Explicar la selección* e *IA: Corregir la selección* envían el código seleccionado.

**/** lista los comandos: /new, /history, /model, /provider, /system (el prompt del sistema en Configuración › IA), /skills, /mcp, /key, /export y /help. Tus comandos y skills usan la estructura de Claude Code, así que los existentes funcionan tal cual: los comandos son archivos Markdown en `.claude/commands` (o *IA: Abrir carpeta de comandos*) donde se reemplaza `$ARGUMENTS`; las skills son carpetas con un `SKILL.md` en `.claude/skills`, `~/.claude/skills` o *IA: Abrir carpeta de skills*. Los servidores MCP van en *Configuración › IA › Servidores MCP* con el mismo formato que Claude Desktop.

*IA: Abrir Claude Code / Gemini CLI / Codex CLI en la terminal* inicia esas herramientas en la carpeta abierta y ofrece instalarlas (con npm) si faltan. *Configuración › IA › Funciones de IA* desactiva todas las funciones de IA.

**Qué puede hacer la IA.** El botón de escudo ajusta por separado escribir, editar y eliminar archivos y ejecutar comandos: **Preguntar siempre** (predeterminado), **Dejar que RYTE juzgue el riesgo** (los archivos de la carpeta abierta y los comandos de lectura, compilación y pruebas se ejecutan; los archivos fuera de la carpeta, claves, ajustes, datos de Git, borrar archivos que no creó la IA y los comandos arriesgados siguen preguntando) o **Permitir todo** (una advertencia pide confirmación). Los mismos ajustes están en *Configuración › IA › Permisos*.

**Herramientas de RYTE para la IA.** Además de archivos y comandos, la IA puede usar las herramientas de texto de RYTE (decodificar Base64, Hex, URL y JWT, hashes, conversiones JSON / CSV / YAML…), leer ejecutables (formato, secciones, importaciones, cadenas, desensamblado), convertir audio y vídeo con ffmpeg en un archivo nuevo junto al original y grabar la propia ventana de RYTE (nunca otras aplicaciones) hasta dos minutos en GIF o MP4. Convertir sigue el permiso de escribir archivos; grabar tiene el suyo, *Grabar la ventana de RYTE*, que pregunta salvo que lo permitas. **⋯ › Permisos › Dar acceso total a la IA…** lo permite todo tras un aviso, y **Preguntar antes de todo** lo revierte; cada conversión y grabación queda también en el Centro de registros.

**Qué cambió la IA.** El botón de división lista cada archivo que la IA escribió, editó o eliminó y cada comando que ejecutó, en este chat o en todos. Haz doble clic en un cambio para ver una comparación lado a lado; con clic derecho puedes deshacer un cambio, todo desde ese mensaje o el chat entero (un archivo que cambiaste después pregunta antes de sobrescribirse), o ir al chat. El botón de terminal muestra los comandos del chat, en curso y terminados, con su salida en vivo y un botón Detener. El botón de guardar exporta el chat como Markdown o JSON, con sus cambios y comandos.

- **La IA trabaja en todos los Studios**: con un documento, hoja, presentación, escena 3D, plano, sonido, vídeo o imagen abierto, la IA lo lee (`studio_state`) y lo cambia (`studio_apply`): puede dibujar pixel art píxel a píxel, rellenar una hoja, escribir diapositivas o editar un sonido, y crear uno nuevo (`studio_create`). El chat muestra a qué editor se conecta y qué aplicó; ves las operaciones antes (Ajustes › IA › Permiso: editar archivos) y un cambio se deshace en un paso.
- **SSH desde el chat de IA**: con hosts SSH guardados (Herramientas › Equipos remotos), la IA puede ejecutar comandos en ellos (`ssh_run`) con tu sesión SSH. Cada conexión aparece en el chat, y *Permiso: ejecutar comandos en hosts SSH* decide si pregunta siempre, deja decidir a RYTE (los comandos de solo lectura como `uptime`, `df` o `systemctl status` se ejecutan, los demás preguntan) o lo permite todo.
- **Preguntas con respuestas para elegir**: cuando una decisión te corresponde, la IA pregunta con botones sobre el cuadro de entrada. Pulsa uno, o escribe tu respuesta y pulsa Intro; *Detener* le dice a la IA que no hubo respuesta. Las respuestas se muestran con formato Markdown.

## CLI de programación con IA

*AI CLI: Iniciar agente…* inicia Claude Code, Codex CLI, Gemini CLI, OpenCode, Aider, Cursor CLI, GitHub Copilot CLI, Goose, Kimi Code CLI, Kiro CLI, Cline CLI o Continue CLI en un terminal propio con su nombre. Al ser la propia CLI, todo lo que ofrece funciona como siempre: sus skills, servidores MCP, comandos con barra, ajustes e inicio de sesión. Las CLI que no están instaladas muestran su comando de instalación (**Instalar en un terminal** lo ejecuta tras preguntar).

- **Varios agentes a la vez**: marca *Trabajar en su propio worktree de Git* y el agente recibe una carpeta aparte (junto al proyecto, en `<proyecto>-agents/`) y una rama (`ryte/<cli>-<hora>`), así dos agentes nunca editan los mismos archivos. RYTE lo sugiere cuando ya hay otro agente en la carpeta, y pregunta antes de iniciar un segundo allí sin él.
- **Revisar y fusionar**: *AI CLI: Agentes y worktrees…* muestra cada rama de agente con los archivos que cambió (doble clic abre la versión del agente). **Fusionar en la rama actual…** confirma lo que el agente dejó sin confirmar y lo fusiona; los conflictos quedan para el editor de fusión. **Quitar…** borra la carpeta y la rama, y pregunta antes si se perdería trabajo.
- **Cambios del espacio de trabajo de IA**: antes de que empiecen agentes que pueden editar archivos (*AI: Open Agent Workspace*), RYTE guarda una instantánea del proyecto. Al terminar, la pestaña **Cambios** lista todos los archivos que difieren de ella (incluidas tus propias ediciones en la carpeta). **Revisar** abre un archivo en el editor de diferencias, donde **Revertir este cambio** deshace un cambio cada vez; **Revertir archivo** y **Revertir todo** devuelven los archivos (los que crearon los agentes van a la papelera); **Conservar todo** acepta los cambios. Antes de revertir se guarda el estado actual en el Centro de recuperación.
- **Enviar código**: *AI CLI: Enviar la selección al agente* escribe la selección, con su archivo y líneas, en un agente en marcha; añade tu pregunta y pulsa Intro.

## Desarrollo de sistemas operativos

*Herramientas › Desarrollo de SO* reúne lo que necesita el trabajo con kernels:

- **Ejecutar en QEMU…**: elige la máquina (i386, x86_64, aarch64, riscv64, arm), un kernel (`-kernel`), una imagen de disco o una ISO, la memoria y la línea de órdenes del kernel. El puerto serie aparece en un terminal propio, así que un `printf` a COM1 se ve ahí; hay opciones para detenerse ante un triple fallo y registrar interrupciones.
- **Depurar en QEMU…**: QEMU espera en su stub GDB (puerto 1234) y gdb —o lldb si no hay gdb— se conecta con los símbolos del kernel y todos los puntos de interrupción del editor (F9), y continúa.
- **Comprobar cabecera Multiboot…**: busca una cabecera Multiboot 1 o 2 y la comprueba como GRUB y QEMU —posición y alineación, suma de comprobación, indicadores o etiquetas, campos de dirección— y dice qué rechazaría un cargador.
- **Decodificar entrada GDT o IDT…**: pega descriptores como valores de 64 bits, palabras `dw` o un volcado de memoria y lee base, límite, tipo, privilegio e indicadores, o el manejador, selector e IST de una puerta.
- **Nuevo proyecto de kernel…**: un kernel Multiboot que arranca —`boot.S`, `kernel.c` (salida en pantalla y por serie), `linker.ld`, un `Makefile` con `run`, `debug` e `iso`, y `grub.cfg`. Se compila con i686-elf-gcc, o clang con ld.lld.

## Equipos remotos: SSH, SFTP y FTP

*Herramientas › Equipos remotos › Remoto: Hosts SSH, SFTP y FTP…* guarda tus hosts (nombre, `usuario@host:puerto`, una clave SSH opcional, la carpeta inicial) y explora sus archivos.

- **Terminal** abre una sesión SSH con el OpenSSH del sistema, así que funcionan los colores, las claves de `~/.ssh`, el agente SSH y `~/.ssh/config`. La contraseña se escribe ahí: RYTE nunca guarda contraseñas SSH. En macOS y Linux ese inicio de sesión se comparte con la lista de archivos durante diez minutos.
- **Archivos**: explorar (doble clic en una carpeta), **Descargar…**, **Subir…**, **Nueva carpeta…**, **Cambiar nombre…**, **Borrar…**. Doble clic en un archivo abre una copia en RYTE; al guardarla se sube otra vez.
- **FTP y FTPS** usan curl; la contraseña se pide cuando hace falta y puede recordarse en el llavero del sistema. Llega a curl por un archivo temporal privado, nunca por la línea de órdenes.
- **Claves**: *Remoto: Generar clave SSH…* crea una clave ed25519 (la frase de paso se escribe en el terminal) y *Remoto: Copiar clave SSH al host…* la instala con ssh-copy-id, así los siguientes inicios de sesión no piden contraseña.

## Carpetas remotas por SSH

- *Herramientas › Equipos remotos › Remoto: abrir carpeta remota por SSH…* elige un host SSH guardado y una carpeta en él. RYTE guarda una copia de la carpeta en este equipo (en su carpeta de datos) y la abre como espacio de trabajo, así que el explorador, la búsqueda, la edición y los servidores de lenguaje van a velocidad local.
- Los cambios se sincronizan en ambos sentidos con `rsync` usando el mismo inicio de sesión de OpenSSH que la terminal: lo que cambias, añades o borras aquí se envía en unos segundos; los cambios del servidor llegan cada 15 segundos y al volver a RYTE. *Remoto: sincronizar la carpeta remota ahora* sincroniza al instante. Un archivo cambiado en ambos lados conserva la copia más reciente; los archivos cambiados aquí y aún no enviados nunca se sobrescriben.
- No se copian `.git`, `node_modules`, entornos virtuales ni cachés: ejecuta git, compilaciones y pruebas en el servidor con *Remoto: abrir terminal en la carpeta remota*, que abre una shell allí en la carpeta.
- El servidor necesita `rsync` (la mayoría de distribuciones Linux lo tienen). El inicio de sesión nunca espera una contraseña: usa una clave SSH o inicia sesión una vez con *Remoto: Hosts SSH, SFTP y FTP…* › *Terminal* (la sesión se comparte 10 minutos).
- **Las herramientas se ejecutan en el servidor**: los servidores de lenguaje, las tareas (*Ejecutar tarea*, compilar, probar) y los comandos de ejecución se inician en la carpeta remota del host, donde están los compiladores y bibliotecas del proyecto, y sus rutas se traducen a la copia local (los errores de Problemas abren el archivo correcto). Primero se envían los archivos recién guardados. El host necesita el servidor de lenguaje instalado (por ejemplo `clangd`, `pyright-langserver`, `rust-analyzer`); Java sigue en este equipo. *Configuración › Ejecución y compilación › Ejecutar las herramientas donde está el código* lo desactiva.

## Dev containers

- Una carpeta con `.devcontainer/devcontainer.json` (o `.devcontainer.json`) se abre en su contenedor con *Dev Container: reabrir en el contenedor*: RYTE compila el Dockerfile o descarga la imagen, inicia el contenedor con la carpeta montada en `workspaceFolder` (por defecto `/workspaces/<carpeta>`), ejecuta `postCreateCommand` una vez y, a partir de ahí, los servidores de lenguaje, las tareas y las ejecuciones funcionan dentro. *Dev Container: abrir terminal en el contenedor* abre un shell allí. Los mensajes de docker van a Salida.
- Claves admitidas: `image`, `build` (`dockerfile`, `context`, `args`), `workspaceFolder`, `remoteUser` / `containerUser`, `containerEnv`, `remoteEnv`, `forwardPorts` (publicados en 127.0.0.1), `runArgs`, `postCreateCommand`, `overrideCommand`, y `${localWorkspaceFolder}`, `${containerWorkspaceFolder}`, `${localEnv:NOMBRE}`. No se admiten configuraciones de Docker Compose ni Dev Container Features.
- *Dev Container: reconstruir el contenedor* elimina el contenedor y lo vuelve a crear; *Dev Container: reabrir localmente* lo detiene y vuelve a ejecutar todo en este equipo. Si al abrir la carpeta su contenedor ya está en marcha, RYTE lo usa de nuevo. Hace falta Docker Desktop, OrbStack o Colima.

## Edición conjunta

- *Herramientas › Colaborar: Alojar una sesión…* comparte la carpeta abierta y muestra la dirección de este equipo, un puerto y un código de sesión. Los demás eligen *Colaborar: Unirse a una sesión…*, escriben la dirección y el código, y tú decides quién entra.
- Todos escriben a la vez en el mismo archivo; los cambios se combinan al llegar y no se pierde nada de lo que escribe nadie. El cursor y la selección de cada persona se ven en su color, con el nombre al pasar el ratón.
- Los archivos abiertos en el anfitrión se comparten al momento; un invitado abre otros con *Colaborar: Abrir un archivo compartido…*. Guardar en un invitado (Ctrl+S) guarda el archivo del anfitrión. *Colaborar: Salir de la sesión* la termina; el invitado conserva los archivos como copias.
- La conexión no está cifrada y funciona en la red local. Por internet, usa un túnel SSH o una VPN.

## Ingeniería inversa

*Archivo › Ingeniería inversa: abrir para ingeniería inversa…* (o **Reversar** en el Estudio Hackable, o el botón del inspector de binarios) pide un archivo y la CPU: x86 (16, 32 o 64 bits), ARM, Thumb, ARM64, MIPS, RISC-V o PowerPC. La arquitectura de la cabecera viene preseleccionada; los archivos sin cabecera (firmware, shellcode) se leen como código sin formato desde el desplazamiento 0.

- Las **funciones** de la izquierda muestran, como en IDA, todas las funciones encontradas en el binario: nombre, segmento, dirección de inicio, longitud, bloques básicos y atributos (E entrada, X exportada, S símbolo, L hoja, T thunk, N no retorna, R bucles). Además del punto de entrada, los símbolos y las exportaciones, RYTE sigue las llamadas y busca inicios de funciones en segundo plano. Filtra por nombre, dirección o segmento, ordena por cualquier columna y haz **doble clic** (o Intro) en una función para ir a su código.
- **Desensamblado** (Capstone) muestra cada bloque básico. Doble clic en un salto o llamada lo sigue, **Esc** vuelve atrás y **G** va a una dirección o nombre.
- **Grafo** (**Espacio**) dibuja el flujo de control: verde es el salto tomado, rojo la continuación. Arrastra para mover, Ctrl+rueda para hacer zoom.
- **Descompilar (F5)** convierte la función en C con el descompilador de Ghidra. Se ejecuta como un programa aparte (`ryte-decompile`), así que puede tardar un poco en funciones grandes y no puede colgar RYTE. Los tipos y nombres son estimaciones (`param_1`, `uVar1`), como en Ghidra.
- **Cadenas** lista el texto de las secciones del archivo con el número de lugares que usan cada una; doble clic va al código que la usa (o lista los lugares si hay varios). El desensamblado muestra la cadena o el nombre al que apunta una instrucción: `; "access denied"`, también cuando ARM64 forma la dirección con `adrp` + `add`.
- **X** lista las referencias cruzadas a lo que hay bajo el cursor: quién llama a una función, salta a una etiqueta o lee una cadena o variable global. Intro va allí; **Esc** vuelve.
- **N** renombra una función, etiqueta o dirección de datos, **;** añade un comentario a la línea, **Y** fija el prototipo C de una función (`int check(const char *key)`) y **Shift+F1** edita tipos C (structs, enums, typedefs) para los prototipos. Los nombres aparecen en la lista de funciones, el desensamblado, el grafo y el C descompilado; un prototipo da al C descompilado los nombres y tipos de sus parámetros. Los tipos C estándar (`int`, `unsigned long`, `size_t`, `double`, `uint32_t` …) se traducen para Ghidra; un struct que se apunta a sí mismo (`struct node *next` dentro de `struct node`) no lo admite el analizador de Ghidra, y lo que no puede usar aparece como comentario `// No aplicado` sobre el C. Las mismas acciones están en *Ir › Ingeniería inversa* y en la paleta de comandos.
- Nombres, comentarios, prototipos, tipos y la CPU elegida se guardan al momento en `<archivo>.ryteidb` junto al binario (JSON, apto para Git), o en la carpeta de datos de RYTE si esa carpeta no se puede escribir. Una base de datos que no se puede leer nunca se sobrescribe.
- **Escáner de memoria** (*Ingeniería inversa: Escáner de memoria*): encuentra un valor en la memoria de un programa en ejecución y acótalo — elige un tipo (Int32/Int64/Float/Double), escribe el valor, una dirección inicial y un tamaño, **Primer escaneo**, y luego **Siguiente escaneo** conserva las direcciones cuyo valor *es igual / aumentó / disminuyó / cambió / sin cambios*. Doble clic en un resultado para poner un valor nuevo, o marca **Congelar** para seguir escribiéndolo. Lee y escribe a través del depurador, así que ejecuta el programa con el depurador de RYTE y páusalo primero (sin permiso extra del sistema).
- **Info** es el inspector de binarios; **Ejecutar** lanza el archivo en la terminal, **Depurar** lo abre en lldb o gdb y **Hex** muestra los bytes de la función.
- **Emular (Mayús+F9)** ejecuta el código desde la instrucción del cursor sin ejecutar el programa: instrucciones enteras x86-64 y ARM64 sobre una copia de la memoria del archivo y una pila propia. Haz doble clic en un registro del panel para dar argumentos a la función y usa las teclas de depuración: **F7** una instrucción, **F8** salta una llamada, **Ctrl+F7** hasta el retorno, **F9** hasta un punto de interrupción o el retorno, **Ctrl+F2** detiene. El registro muestra qué cambió cada instrucción. Las llamadas a funciones importadas se omiten y devuelven 0; el punto flotante, las llamadas al sistema y la mayoría de instrucciones vectoriales detienen la emulación con un aviso.

*Ingeniería inversa: descompilar JAR o clase…* descompila archivos `.jar`, `.war` y `.class` con **Vineflower** o **CFR** (ambos incluidos) y abre las fuentes Java como carpeta del espacio de trabajo. Usa el Java instalado en tu equipo (11 o posterior); si no hay, RYTE ofrece instalarlo (Homebrew, winget, apt o dnf) o indica dónde conseguirlo.

Aplica ingeniería inversa solo a archivos que tengas permiso para analizar.

## Extensiones, archivos grandes y actualizaciones

- Las extensiones pueden traer gramáticas TextMate (`.tmLanguage.json`) para lenguajes sin definición en RYTE, y temas de iconos de archivo: elige uno con *Ver › Preferencias: tema de iconos de archivo…*.
- Las líneas más largas que *Línea más larga para resaltar* (20 000 caracteres) no se colorean, y los archivos muy grandes se colorean desde arriba mientras ya trabajas, así que los archivos minificados y de muchos megas abren rápido.
- *Ayuda › Buscar actualizaciones…* busca una versión nueva en GitHub (también una vez al día al iniciar; ajuste *Buscar actualizaciones*) y abre la página de descarga. No se instala nada automáticamente.

# Menú Herramientas

El menú **Herramientas** reúne más de 200 utilidades. La mayoría actúan sobre la selección; sin selección usan la palabra, la línea o el documento completo según la herramienta. Todas están también en la paleta de comandos (Ctrl+Mayús+P) y pueden tener un atajo en Métodos abreviados de teclado.

- **Mayúsculas y minúsculas**: CONSTANT_CASE, dot.case, path/case, Train-Case, flatcase, mayúscula de oración, intercambiar, primera letra mayúscula o minúscula (las más comunes están en Editar › Transformar).
- **Codificar / decodificar**: Base64, URL, entidades HTML, cadenas JSON, `\uXXXX`, hexadecimal, ROT13, escape de expresiones regulares y decodificación de JWT.
- **Hash**: MD5, SHA-1, SHA-256, SHA-512, SHA3-256 y CRC32 de la selección.
- **Insertar**: UUID, fecha y hora, marcas de tiempo Unix, números, cadenas y contraseñas aleatorias, Lorem Ipsum, números de secuencia (uno por cursor), el nombre o la ruta del archivo, banners de comentario; conversión marca de tiempo ↔ fecha.
- **Líneas**: ordenar (sin distinguir mayúsculas, de forma natural con números, por longitud), mezclar, quitar líneas vacías, numerar, agregar prefijo o sufijo, unir o dividir con un separador, conservar o eliminar líneas con un texto, eliminar instrucciones de depuración (`console.log`, `print`…), contar duplicados, alinear por `=` o cualquier texto, invertir, ordenar palabras, ajustar o desajustar párrafos en la regla.
- **Espacios y Unicode**: recortar, reducir espacios, normalización NFC, quitar acentos o caracteres invisibles, ancho completo ↔ medio ancho, comillas rectas, códigos de caracteres y estadísticas de la selección.
- **JSON / CSV / XML**: dar formato, minimizar u ordenar JSON (el formato conserva el orden de las claves), JSON → YAML, CSV ↔ JSON, CSV → tabla Markdown, TSV ↔ CSV, dar formato o minimizar XML y CSS, palabras clave SQL en mayúsculas, cadena de consulta → JSON.
- **Números y unidades**: evaluar una expresión (`2*(3+4)` o `sqrt(2)`), suma y promedio, decimal ↔ hexadecimal / binario / octal, px ↔ rem, color hexadecimal ↔ rgb().
- **Markdown**: negrita, cursiva, tachado y código, vínculos, imágenes, encabezados, listas, listas de tareas, citas, tablas (insertar y dar formato) y tabla de contenido.
- **Edición**: incrementar o decrementar el número del cursor (Ctrl+Alt+= / Ctrl+Alt+-), cursores al final de las líneas (Mayús+Alt+I), deshacer cursor (Ctrl+U), seleccionar palabra o párrafo, eliminar todo a la izquierda o derecha, transponer caracteres, insertar un comentario de documentación para la función de abajo (Ctrl+Alt+D), elegir un color, **pegar desde el historial del portapapeles** (Ctrl+Alt+V), pegar como cadena JSON e insertar un símbolo.
- **Marcadores**: alternar (Ctrl+Alt+K), siguiente (Ctrl+Alt+L), anterior (Ctrl+Alt+J), listar y borrar. Los marcadores se ven como una cinta en el margen y se mueven con el texto.
- **HTML y Emmet**: rodear la selección con una abreviatura (`ul>li*` rodea cada línea), quitar una etiqueta, ir a la etiqueta pareja y cambiar el nombre de un par de etiquetas. Escribir `>` cierra la etiqueta, y al renombrar una etiqueta de apertura la de cierre cambia mientras escribes.
- **Navegación**: Atrás / Adelante (Alt+Izquierda / Alt+Derecha) por los lugares a los que saltaste, la última ubicación editada (Ctrl+K Ctrl+Q), buscar la siguiente o anterior aparición de la selección (Ctrl+F3 / Ctrl+Mayús+F3), abrir la ruta o el vínculo del cursor y buscar comentarios TODO / FIXME.
- **Pestañas del editor**: cerrar editores a la derecha o izquierda, anclar una pestaña (se queda al cerrar las demás), mover pestañas, maximizar el editor.
- **Archivos**: duplicar, cambiar de nombre o eliminar el archivo activo, un archivo nuevo a partir de la selección o con un lenguaje, guardar sin formato (Ctrl+K S), copiar el nombre del archivo, una referencia de línea (`ruta:línea`) o un bloque de código Markdown, estadísticas del archivo.
- **Git**: copiar el nombre de la rama, copiar o abrir la URL del archivo en GitHub / GitLab, almacenar, quitar o descartar todo, deshacer o enmendar el último commit, sincronizar, fetch y prune, crear, eliminar y enviar etiquetas, combinar, hacer rebase, eliminar o renombrar ramas, agregar a `.gitignore`, el grafo de commits y el historial de un archivo.
- **Alternancias**: cambia rápidamente espacios, números de línea, sugerencias insertadas, guardado automático, desplazamiento fijo, colores de corchetes, sugerencias en línea, CodeLens, resaltado semántico, guías de sangría, decoradores de color, resaltado de espacios finales y TODO, desplazamiento de máquina de escribir, formato al guardar, cierre automático de etiquetas, edición vinculada de etiquetas, recuento de palabras y solo lectura.

**Decoraciones** (Configuración › Editor): los colores `#hex` y `rgb()` se subrayan con su color, TODO / FIXME / NOTE en los comentarios se resaltan, los espacios finales pueden sombrearse, las guías de sangría pueden ser arcoíris y el desplazamiento de máquina de escribir mantiene la línea del cursor en el centro.

# Kits de desarrollo

Los botones a la derecha de `</>`, arriba, abren estas pestañas. Cada uno tiene también un comando en la paleta de comandos.

- **Banco de trabajo de API**: abre un archivo OpenAPI / Swagger (YAML o JSON; se usa el archivo abierto si lo es), un endpoint GraphQL (su esquema se obtiene por introspección) o un servidor gRPC (con `grpcurl`, por reflexión del servidor o un archivo `.proto`). Elige una operación: el método, la URL, los encabezados y un cuerpo de ejemplo se rellenan desde la descripción. **Iniciar servidor simulado** responde a cada operación con su respuesta de ejemplo en `127.0.0.1` (puerto 4010 por defecto), para que un front-end funcione antes de que exista el back-end.
- **Mapa de código**: clases con sus clases base, una lista de llamadas con llamadores y llamados en un grafo, dependencias entre archivos por includes e imports, complejidad de funciones (se cuentan las ramas; más de 10 en amarillo, más de 20 en rojo) y funciones que parecen sin usar. Lee el texto fuente, así que es una estimación: las funciones con el mismo nombre se combinan y no se ven las llamadas por punteros o reflexión. Doble clic para ir al código; Ctrl+rueda amplía un grafo.
- **Prueba de carga**: envía solicitudes desde 1–200 usuarios simultáneos hasta 10 minutos y dibuja en vivo solicitudes por segundo, tiempo de respuesta y errores; al final da la mediana, el 90% y el 99% del tiempo de respuesta y los códigos de estado. Los servidores fuera de este equipo y de tu red local piden confirmación primero. Prueba solo servidores que administres o tengas permiso para probar.
- **Editor de traducciones**: abre archivos `.json`, `.arb`, `.po` y Qt `.ts` como una sola tabla, junto con los demás idiomas que están al lado del archivo. Las traducciones faltantes se marcan; **Solo faltantes** oculta el resto. **Rellenar faltantes con IA** traduce hasta 40 cadenas faltantes de la columna seleccionada con el modelo del chat de IA; revísalas y luego guarda. Los archivos sin cambios se escriben byte a byte igual.
- **Tareas programadas**: escribe una expresión cron para leerla en palabras y ver las cinco próximas ejecuciones. Edita como tabla la crontab de este equipo o de un host SSH (Herramientas › Equipos remotos) y guárdala, y lista los temporizadores de systemd (Linux) y abre sus archivos de unidad.
- **Dependencias**: lista los paquetes de `package.json` (con el archivo de bloqueo), `requirements.txt`, `pyproject.toml`, `Cargo.toml`, `go.mod`, `vcpkg.json` y `FetchContent` de CMake. **Comprobar en línea** consulta a los registros de paquetes licencias y versiones más recientes, y a osv.dev vulnerabilidades conocidas (solo se envían nombres y versiones); los paquetes vulnerables se ven en rojo y los desactualizados en amarillo. **Exportar SBOM…** guarda un archivo CycloneDX 1.5 JSON.
- **Grabación de pantalla**: graba la ventana de RYTE o el área del editor a 10 fotogramas por segundo durante hasta 2 minutos; pulsa el botón otra vez para detener y guardar como GIF o MP4. Necesita `ffmpeg`. Solo se captura la ventana de RYTE, no otras aplicaciones.

# Comparar archivos

El editor de diferencias muestra dos versiones lado a lado y resalta las líneas y caracteres cambiados; F7 y Shift+F7 van al cambio siguiente y anterior. El lado derecho se puede editar cuando es un archivo. Ábrelo desde:

- Archivo › **Comparar**: el archivo activo con su versión guardada (Ctrl+K D), con el portapapeles (Ctrl+K C) o con otro archivo.
- Control de código fuente: haz clic en un archivo cambiado (árbol de trabajo o almacenado provisionalmente).
- Explorador: *Seleccionar para comparar* y *Comparar con '…'*; entradas de la escala de tiempo.

*Editor de diferencias › Ignorar espacios iniciales y finales* oculta los cambios solo de espacios.

# Métodos abreviados de teclado

**Ctrl+K Ctrl+S** abre el editor de métodos abreviados. Busca por nombre de comando o tecla, o pulsa **Grabar teclas** y una combinación para ver qué la usa. Haz doble clic en un comando (o clic derecho › Cambiar enlace de teclado) y pulsa hasta dos acordes como Ctrl+K Ctrl+X; los conflictos se muestran antes de aceptar. Con clic derecho puedes agregar, quitar o restablecer un enlace, o copiar el id. del comando. Tus enlaces se guardan en `keybindings.json` (*Abrir métodos abreviados de teclado (JSON)*), con el mismo formato que VS Code; un `-` delante del comando quita una tecla predefinida.

# Historial local

Cada vez que guardas, RYTE conserva una copia del archivo. La sección ESCALA DE TIEMPO del Explorador muestra esas copias junto con los commits de Git del archivo: haz clic en una para comparar y clic derecho para restaurarla o eliminar el historial. El número de copias y el tamaño máximo de archivo están en Configuración › Archivos (*Historial local*).

# Inteligencia de código

RYTE inicia un servidor de lenguaje para los lenguajes que conoce y lo descarga la primera vez que hace falta:

| Lenguaje | Servidor |
|---|---|
| C, C++, Objective-C | clangd |
| Python | basedpyright |
| C# | csharp-ls |
| Java | Eclipse JDT LS (necesita un JDK) |
| Kotlin | Kotlin Language Server |

Con el servidor en marcha tienes:

- **Sugerencias** al escribir y con Ctrl+Space, incluidos fragmentos.
- **Ayuda de firmas** al escribir argumentos.
- **Información** al dejar el ratón sobre el código.
- **Diagnósticos**: errores y avisos subrayados, marcados en el margen y listados en el panel Problemas (Ctrl+Shift+M). F8 salta al siguiente.
- **Ir a la definición** (F12 o Ctrl+clic), **Buscar todas las referencias** (Shift+F12), **Renombrar símbolo** (F2) y **Corrección rápida** (Ctrl+.).
- **Esquema** y **ruta de navegación**.

La barra de estado muestra el estado de cada servidor. *Ejecutar › Reiniciar servidor de lenguaje* lo reinicia. En Configuración › Servidores de lenguaje puedes desactivarlos, indicar tu propio ejecutable o pasar argumentos. Sin servidor, RYTE sigue sugiriendo palabras del documento y palabras clave.

- **Ir a la declaración**, **Ir a la definición de tipo** e **Ir a implementaciones** (Ctrl+F12) están en el menú Ir y en el menú contextual del editor.

**Resaltado semántico, sugerencias insertadas y CodeLens**: con un servidor de lenguaje, los nombres se colorean según lo que son (tipos, funciones, macros, símbolos obsoletos tachados), los nombres de parámetros y los tipos deducidos aparecen dentro del código como pequeñas sugerencias grises, y los CodeLens (referencias, implementaciones, ejecutar) aparecen tras las declaraciones: haz clic para usarlos. **Jerarquía de llamadas y de tipos**: *Ir › Mostrar jerarquía de llamadas* (Shift+Alt+H) lista los llamadores de la función bajo el cursor en el panel *Jerarquía*; el botón cambia a las llamadas que hace. *Mostrar jerarquía de tipos* hace lo mismo con supertipos y subtipos. *Ir a símbolo en el área de trabajo…* (Ctrl+T) busca todos los símbolos que conoce el servidor de lenguaje. Cada uno se puede desactivar en Configuración › Editor.

## IntelliSense

La lista de sugerencias se abre al escribir (o con Ctrl+Espacio) y **coincide de forma flexible**: escribe las letras de un nombre en orden — `gEBI` encuentra `getElementById` y `calT` encuentra `calculateTotal`. Las letras coincidentes se resaltan y la mejor coincidencia va primero.

- Un icono muestra qué es cada sugerencia: **m** método, **f** función, **v** variable, **C** clase, **I** interfaz, **k** palabra clave, **s** fragmento, **p** propiedad, etc.
- El panel junto a la lista muestra la firma y la documentación del elemento seleccionado; Ctrl+Espacio lo muestra u oculta.
- **Tab** o **Entrar** inserta la selección; Escape cierra la lista. Los caracteres que indica el servidor de lenguaje (como `.` o `(`) también la insertan y se escriben después.
- Las sugerencias que necesitan una importación agregan también la línea de importación (importación automática).
- El resto de la sugerencia seleccionada se ve en gris en el editor (*Vista previa de sugerencia*); *Selección de sugerencia* puede elegir la usada más recientemente.
- Dentro de una cadena que parece una ruta (`"./"`, `"../src/"`) se sugieren los archivos y carpetas de ese lugar.
- Sin servidor de lenguaje, RYTE sugiere nombres de los archivos abiertos del mismo lenguaje y adivina si cada uno es una función, clase, variable o propiedad; después de `.` van primero los miembros.

Ahora hay servidores de lenguaje para JavaScript y TypeScript (typescript-language-server), HTML, CSS / SCSS y JSON (vscode-langservers-extracted), Bash, YAML, PHP (Intelephense) y Dockerfile —que necesitan Node.js—, además de Go (gopls, necesita Go), Rust (rust-analyzer), Lua (lua-language-server), y Swift, Dart y Zig cuando sus herramientas están instaladas. Como los demás, se buscan en el PATH o se descargan la primera vez.

**Ver definición** (Alt+F12) muestra la definición en un cuadro bajo la línea sin salir del archivo; Entrar la abre y Escape cierra el cuadro. **Dar formato a la selección** (Ctrl+K Ctrl+F) y **Organizar importaciones** (Mayús+Alt+O) usan el servidor de lenguaje.

## Sugerencias en línea

Mientras escribes, RYTE muestra lo que probablemente sigue como **texto fantasma gris** después del cursor:

- **Tab** lo acepta, **Ctrl+Derecha** acepta la siguiente palabra y **Escape** lo oculta.
- **Alt+]** y **Alt+[** cambian entre sugerencias cuando hay varias (se muestra 1/3); **Alt+\\** pide una sugerencia al momento.
- Escribir los mismos caracteres conserva el resto de la sugerencia.

Las sugerencias salen del propio código, sin internet: una línea que repite un patrón cercano con los nombres cambiados (con `user.age = 4;` arriba, al escribir `user.email =` se sugiere ` 4;`), bloques enteros que se repiten y un pequeño modelo aprendido de los archivos abiertos. También se consulta a los servidores de lenguaje que ofrecen completados en línea.

**Sugerencias con IA (opcional)**: *IA: Elegir modelo de sugerencias en línea…* (también en el menú ⋯ del chat de IA) elige el proveedor y el modelo de las sugerencias de IA, aparte del chat: cualquier proveedor del chat de IA (Anthropic, OpenAI, Google AI Studio, OpenRouter, NVIDIA NIM, xAI, Ollama o uno que hayas añadido), con la lista de modelos cargada del proveedor. Un modelo pequeño y rápido funciona mejor. El código alrededor del cursor se envía a ese proveedor; Ollama se ejecuta en tu equipo y los modelos de código con fill-in-the-middle reciben también el código tras el cursor. Las sugerencias de IA aparecen tras una breve pausa y van primero.

**Activar o desactivar el autocompletado**: *Configuración › Editor: sugerencias › Autocompletado* (o *Alternar autocompletado* en la paleta de comandos, o las casillas del mismo diálogo) desactiva a la vez la lista de sugerencias al escribir, el texto fantasma y el completado con Tab; Ctrl+Espacio y Alt+\\ siguen funcionando a demanda.

## Motor de autocompletado sin conexión

Sin servidor de lenguaje —y junto a uno— el motor de autocompletado de RYTE analiza el código: los ámbitos alrededor del cursor, los tipos declarados e inferidos, los miembros de clases y contenedores estándar, y las declaraciones de todos los archivos de la carpeta (indexadas en segundo plano y guardadas en caché entre sesiones). Funciona sin conexión, sin IA ni GPU, y está pensado para portátiles normales.

- **Lista de sugerencias**: primero las variables, parámetros y miembros visibles, arriba los nombres cuyo tipo encaja (`int total = |` prefiere variables int), declaraciones del proyecto, palabras clave. Después de `.`, `->` o `::`, solo miembros.
- **Texto fantasma** (Tab acepta): la siguiente línea de una serie (`to.x = from.x;` `to.y = from.y;` → `to.z = from.z;`), una línea escrita como otra anterior con los nombres cambiados, líneas del proyecto que empiezan igual y código generado: bucles sobre colecciones (`for` → `for (const auto &item : items) {`), comprobaciones tras valores que pueden ser nulos y errores de Go (`if err != nil { return 0, err }`), `switch` sobre todos los valores de un enum, el valor a `return`, bloques `try`, getters, setters, constructores, la siguiente asignación de campo en un constructor y cuerpos de métodos C++ declarados en la cabecera pero aún no definidos (escribe `Clase::`).
- **Tab** después de una palabra la completa con el mejor nombre del motor cuando no hay servidor de lenguaje.
- **Hover**: sin servidor de lenguaje, al dejar el ratón sobre un nombre se ve su declaración, el tipo inferido y el comentario de documentación; los problemas en ese punto aparecen arriba.
- Aprende qué sugerencias aceptas y descartas (solo se guarda en este equipo, nunca texto que parezca una clave o contraseña). *Autocompletado: Borrar sugerencias aprendidas*, *Autocompletado: Mostrar estado del motor* (perfil, índice, latencia), *Autocompletado: Reconstruir índice del proyecto*.
- **Configuración › Editor: Motor de autocompletado**: activar o no la lista, el texto fantasma, la generación de código, la predicción de líneas, el código del proyecto y el aprendizaje; confianza mínima del texto fantasma; archivos excluidos del índice; perfil de rendimiento (Automático elige Eco, Balanced o Full según la memoria y baja un nivel cuando el autocompletado se vuelve lento).

Lenguajes: C, C++, Objective-C, Java, C#, Kotlin, Swift, Dart, PHP, JavaScript, TypeScript, Python y Rust se analizan con tipos; Go, Lua y Ruby solo con declaraciones; los demás lenguajes usan autocompletado por palabras.

## Lenguajes y fragmentos

El resaltado cubre más de 350 lenguajes. Cambia el lenguaje del archivo con Ctrl+K M o haciendo clic en el lenguaje de la barra de estado. Los fragmentos aparecen en la lista de sugerencias y se expanden con Tab.

Después de insertar un fragmento, **Tab** y **Mayús+Tab** se mueven entre sus marcadores (`$1`, `$2` … `$0`) y **Escape** sale; un marcador usado varias veces cambia en todas partes a la vez y las opciones `${1|a,b|}` abren una lista. Los fragmentos pueden usar variables como `$TM_FILENAME`, `$TM_SELECTED_TEXT`, `$CLIPBOARD`, `$CURRENT_YEAR` y `$UUID`.

**Completado con Tab**: sin lista de sugerencias abierta, Tab después de una palabra inserta la mejor coincidencia: un prefijo de fragmento exacto o, si no, una sugerencia del servidor de lenguaje, una palabra cercana del archivo o una palabra clave (*Editor › Completado con Tab*: mejor coincidencia / solo fragmentos / desactivado).

**Tus propios fragmentos**: coloca archivos de fragmentos de VS Code en la carpeta `snippets` junto a `settings.json` — `<lenguaje>.json` o `*.code-snippets` con un `"scope": "cpp,python"` opcional — o en la carpeta `.vscode` del proyecto. Los cambios se aplican en unos segundos. *Archivo › Configurar fragmentos de usuario* abre o crea estos archivos: uno por lenguaje, un archivo `.code-snippets` global o uno para el proyecto.

RYTE incluye unos 470 fragmentos para unos 40 lenguajes: C, C++, C#, Java, Kotlin, Python, JavaScript, TypeScript, React (JSX / TSX), Go, Rust, Swift, Dart, Lua, Ruby, PHP, shell, PowerShell, HTML, CSS, SCSS, SQL, Markdown, Dockerfile, CMake, YAML, Vue y más. Prefijos comunes: `for`, `forr`, `while`, `if`, `ifelse`, `switch`, `try`, `fn` / `def` / `func`, `class`, `main`, `import`, `log` / `print`, `test`. Escribe el prefijo, pulsa Tab y luego Tab para recorrer los marcadores de posición.

# Ejecutar y compilar

- **F5** inicia la depuración (o continúa en pausa). **Ctrl+F5** ejecuta sin depurar. **Ctrl+Shift+B** compila el proyecto.
- RYTE detecta el sistema de compilación de la carpeta: CMake (con Ninja si está disponible), Gradle (Groovy y Kotlin DSL), Maven, .NET y Python. La vista **Proyecto** muestra las herramientas detectadas y las tareas de Gradle.
- **Ejecutar archivo actual** compila y ejecuta un único archivo: C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust y más.
- La salida aparece en el terminal. Tipo y carpeta de compilación, argumentos de CMake/Gradle, el estándar de C++ y las opciones del compilador están en Configuración › Ejecución y compilación.

- **Tareas**: Terminal › Ejecutar tarea… ejecuta una tarea de `.vscode/tasks.json` (formato de VS Code: `command`, `args`, `options.cwd`, `env`, ajustes por sistema operativo, variables como `${workspaceFolder}` y `dependsOn`). La tarea de compilación predeterminada se ejecuta con Ctrl+Shift+B y la de prueba con *Ejecutar tarea de prueba*. *Configurar tareas…* crea el archivo. El `problemMatcher` de una tarea (`$gcc`, `$msCompile`, `$tsc`, `$eslint-stylish`, `$rustc`, `$python`, `$javac`, `$kotlinc`, `$go`, `$cmake` o tus propias expresiones `pattern`, de varias líneas con `loop`) convierte su salida en problemas: aparecen en el panel Problemas, como subrayados en el editor y como nombres de archivo en rojo o amarillo. Sin buscador, la salida de Ejecutar, compilaciones y tareas se revisa igualmente en busca de errores comunes de compilador (*Problemas › Problemas en la salida*).
- **Errores explicados**: cada error encontrado en la salida de Ejecutar, compilaciones y tareas lleva debajo, en el panel Problemas (y en la descripción de su subrayado), líneas de **Paquete** (el destino de CMake de tu proyecto, el paquete de Cargo / npm / Python / Go, o la biblioteca: site-packages, node_modules, módulo de Qt, Homebrew, registro de Cargo, el SDK), **Dónde** ocurrió y **Corrección**. Un error producido dentro de una biblioteca se subraya en la línea de tu código que llevó a él (tu último marco de traceback o de pila, el `#include` o el uso de la plantilla). Un paquete de Python / npm / Rust / Go / Java, una cabecera de Qt o un paquete de CMake que falte indica qué instalar o añadir (`pip install`, `npm install`, `cargo add`, `go get`, `find_package` / `target_link_libraries`). Los símbolos sin definir al enlazar se subrayan en la línea `add_executable` / `add_library` del destino en CMakeLists.txt. También se leen las trazas de pila de Node.js.

# Depuración

1. Haz clic en el margen izquierdo de una línea, o pulsa F9, para poner un **punto de interrupción**. Clic derecho para añadir una condición.
2. Pulsa **F5**. RYTE compila si hace falta e inicia el depurador del lenguaje: lldb-dap o GDB para C/C++, debugpy para Python, netcoredbg para C#, java-debug para Java y kotlin-debug-adapter para Kotlin. Los que faltan se descargan cuando es posible.
3. Al detenerse, la línea se resalta. Usa la barra flotante o las teclas: Continuar F5, Pausa F6, Paso a paso por procedimientos F10, por instrucciones F11, Salir Shift+F11, Reiniciar Ctrl+Shift+F5, Detener Shift+F5.
4. La vista **Ejecutar y depurar** (Ctrl+Shift+D) muestra la pila de llamadas, variables y expresiones inspeccionadas. Pasa el ratón sobre una variable para ver su valor. La **Consola de depuración** (Ctrl+Shift+Y) evalúa expresiones en pausa.

# Python

- **Python: seleccionar intérprete** (o clic en la versión de Python de la barra de estado) muestra los entornos virtuales de la carpeta (`.venv`, `venv`, `env`…), entornos de conda, versiones de pyenv, instalaciones del lanzador `py` y Python del PATH. La elección se recuerda por carpeta.
- El intérprete elegido se usa en todo: ejecutar, depurar, el servidor de lenguaje (basedpyright) y el terminal, donde su entorno va primero en el PATH para que `python` y `pip` lo usen.
- **Python: crear entorno** crea `.venv`, instala `requirements.txt` si existe y lo selecciona.
- **Python: iniciar REPL** abre Python interactivo en el terminal.
- **Mayús+Intro** en un archivo Python ejecuta la selección en el REPL. Sin selección envía la línea actual —o el bloque entero si la línea termina en `:`— y pasa a la siguiente.
- Rigor de tipos, alcance de diagnósticos, rutas extra e indicaciones en línea están en Configuración › Servidores de lenguaje.

# Terminal

El terminal (Ctrl+`) es un terminal real: una pseudoconsola (ConPTY) en Windows y un pseudoterminal en macOS que ejecutan tu shell — PowerShell en Windows y tu shell de inicio de sesión (zsh) en macOS por defecto, o cualquier shell indicado en *Terminal › Shell*. Los programas a pantalla completa (vim, htop, less), los colores, el ratón, la escritura con IME y los caracteres anchos funcionan como en un terminal normal. Selecciona para copiar (Ctrl+Shift+C / ⌘C), pega con Ctrl+Shift+V / ⌘V y usa Ctrl/⌘+clic en una ruta (`src/main.cpp:12:5`) o dirección web para abrirla. Con la integración del shell (zsh, bash, PowerShell), RYTE sigue la carpeta actual y sabe cuándo terminan los comandos. *Terminal › Tipo de terminal* vuelve al ejecutor de comandos simple.

Abre varios terminales con **Ctrl+Shift+`** (Nuevo terminal) y divide uno con **Ctrl+Shift+5**. La lista de la derecha cambia de terminal; clic derecho para cambiar el nombre o terminarlo. Ejecutar, compilar y las tareas nunca escriben en tu shell: cada uno se ejecuta en un terminal propio, muestra el código de salida al terminar y ese terminal se reutiliza en la siguiente ejecución (pulsa una tecla en él para abrir un shell).

# Control de código fuente (Git)

La vista Control de código fuente (Ctrl+Shift+G) muestra los cambios preparados y los cambios:

- Haz clic en un archivo para ver las diferencias. Clic derecho para preparar, quitar o descartar.
- Escribe un mensaje y pulsa Ctrl+Intro o **Confirmar**. Sin nada preparado, *Confirmar todo* prepara todo primero (confirmación inteligente).
- El menú de ramas cambia de rama o crea una. Extraer, Enviar y Recuperar están arriba; también se pueden añadir o cambiar remotos.
- Clona un repositorio con Archivo › Clonar repositorio Git…
- Las líneas cambiadas se marcan en el margen: agregadas, modificadas y eliminadas.

Recuperación automática, extraer con rebase, aviso de longitud del mensaje y más en Configuración › Git.

- **Blame**: la línea del cursor muestra quién la cambió por última vez, cuándo y el mensaje del commit (*Git › Anotaciones de Blame*, se alterna con *Git: Alternar anotaciones de Blame*).
- **Guardado provisional (stash)**: menú Git › Guardar provisionalmente, Guardar provisionalmente (incluir sin seguimiento), Aplicar y quitar el último, y Aplicar / Aplicar y quitar / Descartar… para elegir uno. *Git: Desproteger en…* cambia a una rama o crea una nueva.
- **Conflictos de fusión**: los bloques en conflicto se resaltan con *Aceptar cambio actual | Aceptar cambio entrante | Aceptar ambos cambios | Comparar cambios* encima. El menú Git también acepta todo un lado y va al conflicto siguiente o anterior.
- Haz clic en un archivo cambiado para abrirlo en el editor de diferencias.
- Haz clic en la rama (por ejemplo `main*`) de la barra de estado para ver los archivos modificados con las líneas añadidas y quitadas; haz clic en uno para abrir sus diferencias.

# Búsqueda

Buscar (Ctrl+Shift+F) recorre todos los archivos de la carpeta. Activa mayúsculas y expresiones regulares y limita a archivos como `*.cpp, *.h`. Los resultados se agrupan por archivo; haz clic para abrirlo en esa línea. Carpetas excluidas, máximo de resultados y tamaño máximo están en Configuración › Buscar.

Haz clic en la flecha a la izquierda del cuadro de búsqueda (o pulsa Ctrl+Shift+H) para **reemplazar en archivos**. Las expresiones regulares pueden usar grupos `$1`. Reemplaza un resultado, todo un archivo o todo; los archivos abiertos se cambian en el editor (un solo paso de deshacer) y también se busca el texto sin guardar. *Solo palabras completas* y el campo *archivos para excluir* acotan la búsqueda.

**Editor de búsqueda**: *Abrir en el editor* (el botón junto al título BUSCAR) o *Ver › Nuevo editor de búsqueda* (Ctrl+Shift+J) muestra los resultados en una pestaña con líneas de contexto alrededor de cada coincidencia. Cambia allí la consulta, los archivos a incluir y el contexto y pulsa Enter para volver a buscar; doble clic, Enter o F12 en una línea la abre. Guarda la pestaña como archivo `.code-search` para conservar la búsqueda y repetirla más tarde. Clic derecho en una carpeta del explorador › *Buscar en la carpeta…* limita la búsqueda a esa carpeta (los patrones como `./src/**` funcionan en todas partes).

# Visor de imágenes

- La **rueda del ratón** amplía hacia el ratón con suavidad. **Clic** amplía, **Alt+clic** reduce.
- **Espacio + arrastrar** (o arrastrar con el botón central, o arrastrar sin más) mueve la imagen.
- Con mucho zoom los píxeles se ven nítidos y aparece una cuadrícula de píxeles para inspeccionarlos uno a uno. La barra inferior muestra el tamaño, el zoom y la posición y el color del píxel bajo el ratón.
- Teclas: + y − zoom, 0 ajusta a la ventana, 1 tamaño real, flechas para moverse.
- Clic derecho: Copiar imagen, Copiar color, zoom, Copiar ruta, Guardar una copia como… y Mostrar en el Explorador de archivos.
- Las imágenes animadas GIF, WebP y APNG se reproducen. Espacio (una pulsación, sin arrastrar) o K pausa, coma y punto avanzan un fotograma, y el botón de abajo a la izquierda reproduce y pausa. *Configuración › Visor de imágenes › Reproducir animaciones*.

# Visor de PDF

Los archivos PDF se abren en el visor de PDF de RYTE.

- La barra tiene miniaturas de páginas, página anterior/siguiente, un campo de número de página (un número o una etiqueta impresa como `iv`), zoom (Ajustar al ancho, Ajustar a la página o un porcentaje) y búsqueda en el documento.
- Ctrl+rueda o Ctrl+= / Ctrl+- hacen zoom, Ctrl+0 ajusta al ancho. Ctrl+F busca; Entrar y Mayús+Entrar van a la coincidencia siguiente y anterior.
- Los documentos protegidos con contraseña la piden.
- Clic derecho: Copiar texto de la página, zoom, **Páginas oscuras** (invierte las páginas con un tema oscuro) y las acciones de archivo.
- El zoom inicial, las miniaturas, las páginas oscuras y la separación están en Configuración › Visor de PDF.

# Visor de fuentes

Al abrir una fuente se muestran su familia, estilo y detalles, y cuatro pestañas:

- **Probador de texto**: escribe directamente con la fuente. Elige texto de ejemplo y tamaño.
- **Cascada**: el ejemplo en muchos tamaños.
- **Glifos**: todos los caracteres. Filtra por caracteres o por un punto de código como `U+AC00`; haz clic en un glifo para ver sus detalles y copiarlo.
- **Información**: nombres, versión, licencia y demás metadatos.

Clic derecho: Copiar carácter, Copiar nombre de la familia, Copiar vista previa como imagen y las acciones de archivo.

# Audio y vídeo

Los archivos de audio y vídeo se reproducen dentro de RYTE.

- Espacio (o K) reproduce y pausa, Izquierda/Derecha saltan, Arriba/Abajo cambian el volumen, M silencia, L repite, Inicio vuelve al principio.
- La barra tiene reproducir/pausa, barra de progreso (clic en cualquier punto para saltar), tiempo, repetir, velocidad (0,25× a 2×), silencio y volumen.
- Vídeo: clic en la imagen para reproducir o pausar, doble clic o F para pantalla completa, Escape para salir. Clic derecho para copiar o guardar el fotograma actual.
- El audio muestra la carátula, título, artista, álbum, duración y tasa de bits si el archivo los contiene.
- Reproducción automática, repetir, volumen inicial y salto están en Configuración › Audio y vídeo.

# Vista previa de Markdown

Con un archivo Markdown abierto, Ctrl+Shift+V abre una vista previa en directo al lado. Fuente, tamaño y márgenes en Configuración › Markdown. Pega una captura de pantalla o suelta archivos de imagen en un archivo Markdown para guardarlos en una carpeta `assets/` junto a él e insertar enlaces `![](assets/…)` (*Markdown › Carpeta de imágenes*).

# Vista previa de HTML

Con un archivo HTML abierto, Ctrl+Shift+V (o *Abrir vista previa* en el menú contextual del explorador) muestra la página renderizada por Chromium junto al código.

- **En vivo**: la vista previa se recarga cuando cambian el archivo HTML o el CSS, JavaScript e imágenes que enlaza. Desactívalo para pausar el enlace; Recargar (Ctrl+R) actualiza a mano.
- Los cambios sin guardar se ven mientras escribes (*Configuración › Vista previa de HTML › Actualizar mientras escribes*).
- **JS** activa o desactiva JavaScript. Los mensajes de `console.log` aparecen en el panel Salida.
- **Herramientas para desarrolladores** (F12) abre DevTools de Chromium junto a la página: elementos, estilos, consola, red.
- Desde la barra puedes abrir la página en el navegador de RYTE o en el del sistema.

# Navegador web

El globo de la barra de actividad (o *Navegador web* en la paleta de comandos) abre una pestaña de navegador con el estilo de RYTE. Escribe palabras para buscar con Google o una dirección para abrirla.

- Atrás/Adelante (Alt+Left/Right), Recargar (Ctrl+R), Inicio, barra de direcciones (Ctrl+L), buscar en la página (Ctrl+F), DevTools (F12).
- La página usa el motor web del sistema (Microsoft Edge WebView2 en Windows, WebKit de Safari en macOS), así que sitios como Google funcionan como en un navegador normal. En Windows, DevTools se abre en su propia ventana.
- Selecciona texto en el editor y haz clic derecho › **Buscar en la web**, o usa *Buscar en la web…* (Ctrl+K Ctrl+W).
- Las páginas usan la fuente, las barras de desplazamiento y el modo oscuro de RYTE. El buscador, la página de inicio, el zoom, JavaScript y el estilo están en Configuración › Navegador web.

# Abrir archivos desde el Explorador de archivos

En Windows, *Archivo › Asociaciones de archivos…* permite que RYTE abra tipos como .py, .js y .ts desde el Explorador de archivos, como VS Code. Elige los tipos, añade si quieres **Abrir con RYTE** al menú contextual y aplica. RYTE se añade a *Abrir con*; la primera vez, Windows pregunta qué aplicación usar. **Quitar todo** lo deshace todo. Solo se cambia tu cuenta de usuario.

Los archivos abiertos así van a la ventana de RYTE que ya está abierta (*Configuración › Ventana › Abrir archivos en la ventana en ejecución*).

# Fuentes

La interfaz usa la fuente Pretendard incluida. En el editor de código y el terminal, los caracteres coreanos (hangul) usan la fuente D2Coding incluida y el texto latino mantiene la fuente del editor. Cámbiala en *Configuración › Editor › Fuente para hangul*.

# Theme Studio

Theme Studio (icono de paleta en la barra de actividades, o Ctrl+K Ctrl+T) edita cada parte del aspecto de RYTE con vista previa en directo:

- Todos los colores de la interfaz, el editor y el resaltado.
- Radio de las esquinas, bordes, separación entre paneles, opacidad de ventana y paneles.
- Una imagen de fondo con su opacidad y colocación.
- Tamaño de iconos y cualquier icono reemplazado por tu propio SVG o PNG.
- Fuentes y velocidad de animación.
- **Colores de sintaxis por lenguaje**: da a un lenguaje sus propios colores de palabras clave, cadenas, comentarios…; los demás mantienen los generales.
- **Paquete de idioma** (*Editar textos…* o *Preferencias: Editar paquete de idioma…*): cambia cualquier texto de la interfaz de RYTE en tu idioma. Tu redacción se guarda en un archivo propio, así que las actualizaciones nunca la sobrescriben; expórtala o impórtala para compartirla.

Guarda un tema para conservarlo, o impórtalo y expórtalo como JSON para compartirlo. Tema de color… (Ctrl+K Ctrl+Shift+T) cambia de tema rápidamente. Al pulsar una muestra de color se abre el selector de color de RYTE: arrastra en el cuadrado para la saturación y el brillo, usa las barras para el tono y la opacidad, escribe un valor hexadecimal o RGBA, elige entre los colores del tema o los recientes, o toma un color de cualquier parte de la pantalla con el cuentagotas.

# Configuración

Configuración (Ctrl+,) muestra todas las opciones por categoría. Escribe en el cuadro de búsqueda para encontrar una por nombre, clave o descripción; escribe `@modified` para ver solo lo que cambiaste. Cada ajuste cambiado tiene un punto y un botón para restablecerlo.

- **Ámbito de lenguaje**: elige un lenguaje arriba para cambiar ajustes solo para él (por ejemplo, otro tamaño de tabulación para Python).
- **settings.json**: todos los ajustes se guardan en un archivo JSON editable (*Abrir settings.json*); los cambios se aplican al guardar.
- La rueda del ratón desplaza la página en lugar de cambiar campos numéricos, controles deslizantes y listas (*La rueda cambia valores* lo vuelve a activar).
- **Idioma de la interfaz**: English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский y Português (Brasil). RYTE se reinicia para aplicarlo.

La lista completa de ajustes con descripción y valor predeterminado está al final de esta ayuda.

**Configuración del área de trabajo**: una carpeta puede tener su propio `.vscode/settings.json` (y un archivo `.code-workspace` su bloque `"settings"`), como en VS Code. Esos valores reemplazan tu configuración de usuario en esa carpeta, incluidos los bloques de lenguaje `"[python]": { … }`. *Archivo › Abrir configuración del área de trabajo (JSON)* crea el archivo.

# Instalar y actualizar

- **Windows**: ejecuta `RYTE-Setup-<versión>-x64.exe`. RYTE se instala para tu usuario sin permisos de administrador (en `%LOCALAPPDATA%\Programs\RYTE`); en Opciones eliges la carpeta, los accesos directos del menú Inicio y del escritorio, abrir archivos de código desde el Explorador y añadir RYTE al PATH. Ejecutar una instalación más nueva actualiza RYTE y conserva la configuración. Desinstala desde *Configuración › Aplicaciones* o con *Uninstall RYTE.exe*; la configuración solo se borra si marcas la casilla. `--silent` instala sin preguntas.
- **macOS**: abre `RYTE-macOS-universal.dmg` y arrastra RYTE a Aplicaciones.

# Archivos y carpetas en disco

- Configuración: `settings.json` en la carpeta de datos de RYTE (*Abrir configuración (JSON)* lo abre).
- Servidores de lenguaje y depuradores descargados: la carpeta `servers` junto a él.
- Tus temas: la carpeta `themes` junto a él.

# Solución de problemas

- **Sin sugerencias ni errores**: revisa el servidor de lenguaje en la barra de estado. Si indica *no instalado* o *error de instalación*, revisa la conexión o indica el ejecutable en Configuración › Servidores de lenguaje y usa *Reiniciar servidor de lenguaje*. Java necesita un JDK.
- **No se encuentra Python**: instala Python o elígelo con *Python: seleccionar intérprete*.
- **Ejecutar no hace nada**: abre una carpeta con un archivo de compilación o usa *Ejecutar archivo actual* para archivos sueltos. Lee los mensajes del compilador en el terminal.
- **Un archivo se abrió como texto ilegible**: ciérralo y vuelve a abrirlo; los binarios muestran un aviso. Usa **Abrir de todos modos** solo con archivos de texto en una codificación inusual.
- **Todo se ve muy pequeño o grande**: cambia *Tamaño de fuente de la interfaz* en Configuración › Apariencia o el zoom en Configuración › Ventana.

# Extensiones

Las extensiones añaden a RYTE comandos, atajos, menús, ajustes, temas de color, fragmentos, lenguajes, servidores de lenguaje, vistas de la barra lateral, elementos de la barra de estado y páginas web. Usan el mismo formato y los mismos nombres de API que las extensiones de VS Code. **RYTE no trae ninguna extensión**: la vista Extensiones (Ctrl+Shift+X) está vacía hasta que añadas las tuyas.

- **Instalar**: en la vista Extensiones o el menú *Extensiones*, *Instalar desde archivo* (.rytex o .vsix), *Instalar desde carpeta* o *Instalar desde enlace de descarga* (un .rytex que publicaste, p. ej. en GitHub). Desde un script: `RYTE --install-extension archivo.rytex`, `--uninstall-extension publisher.name`, `--list-extensions`.
- **Administrar**: el engranaje junto a una extensión la habilita o deshabilita, la recarga, la desinstala o abre sus ajustes. Haz clic en una extensión para ver su página: README, lo que aporta, registro de cambios y su registro.
- **Crea la tuya**: *Extensiones › Nueva extensión…* crea una extensión lista para ejecutarse desde una plantilla (comando, tema de color, fragmentos, soporte de lenguaje, panel webview, vista de árbol, funciones de lenguaje, servidor de lenguaje). Se carga desde su carpeta y se recarga cada vez que guardas; los errores aparecen como notificaciones y en *Salida › Host de extensiones*. `types/ryte.d.ts` sugiere toda la API mientras escribes.
- **Compartir**: *Extensiones › Empaquetar extensión…* crea un archivo `.rytex` que otros instalan con *Instalar desde archivo*.
- **Código**: las extensiones se ejecutan en un proceso aparte (`ryte-exthost`), así que una extensión rota no puede congelar RYTE. `require('ryte')` (o `require('vscode')`) da la API; funciona JavaScript moderno, no los módulos de Node.js salvo `path`, `os` y `events`.
- **Editores de Studio**: con `ryte.studio` una extensión puede leer como JSON el documento, la hoja, las diapositivas, la escena 3D, el dibujo, el sonido, el vídeo o la imagen abiertos y cambiarlos con operaciones (cada cambio es un paso de deshacer), añadir funciones de hoja de cálculo escritas en JavaScript (`registerSheetFunction`), añadir herramientas que aparecen en *Studio: ejecutar herramienta de extensión…* (`registerProcessor`), seguir los cambios (`onDidChange`), crear y abrir archivos, cambiar de Studio y añadir reglas de hoja de estilo o un título a la ventana de RYTE. Todo lo que añadió desaparece cuando la extensión se detiene. Ver `docs/EXTENSION-STUDIO-API.md`.
- **Permisos**: antes de que una extensión se conecte a Internet, ejecute un programa o toque archivos fuera del área de trabajo, RYTE te pregunta. Configuración › Extensiones desactiva la ejecución de extensiones o cambia esto. *Configuración › Extensiones › Acceso total para extensiones* deja que todas las extensiones hagan todo esto sin preguntar; solo para extensiones de total confianza.

## Flujos avanzados

- **Nodos de juego**: en **Grafo de lógica**, añade eventos, condiciones y acciones. Arrastra salidas entre nodos; verdadero/falso bifurca. Doble clic edita, arrastrar al vacío desconecta. Se guarda en la escena y funciona en editor y exportaciones HTML/escritorio.
- **Grabación nativa**: **Nativo: Grabar programa…** usa rr en Linux. Replay abre su carpeta; retroceder envía `reverse-stepi`. Exportar/Importar usa archivos `.trace` nativos, distintos de los JSON Python. Requiere rr, CPU y kernel compatibles.
- **Nativo: Sustituir función en caliente…** recompila C/C++/Rust al guardar y sustituye una función exportada con LLDB. Introduce PID, símbolo (`imagen!símbolo` en bibliotecas) y opciones. Rechaza llamadas activas, entradas cortas y estructuras incompatibles. La migración POD necesita `.ryte/hot-reload-state.json` y manejadores registrados sin alias desconocidos; no adivina punteros. C# usa `dotnet watch`. **Nativo: Detener recarga en caliente** detiene la vigilancia. Se necesitan permisos de depuración del sistema.
- **Gráfico: Representar selección** abre `vec3(r*cos(x),r*sin(x),h*x)`, `ray(0,0,0,dx,dy,dz)` y componentes `bezier(u,a,b,c,d)`. Los coeficientes son deslizadores; arrastra para girar 3D. `x`: −10…10, `u`: 0…1; trigonometría en radianes. `length3`, `dot3`, `raySphere`, `rayPlane` calculan valores vectoriales e intersecciones.
- **GPU: Capturar perfil de código…** requiere NVIDIA Nsight Compute, su interfaz Python e información de líneas. Elige programa, argumentos y módulo SDK. Aplica mediciones a archivos abiertos; CSV admite File/Line/Metric/Unit/Value. Conserva muestras/ciclos, sin inventar nanosegundos. La captura es para CUDA, no todas las API gráficas.
- **AST del compilador** en Code Map usa Clang y `compile_commands.json`. Resalta llamadores transitivos y lectores de datos; líneas discontinuas muestran dependencias de datos. Siguen existiendo límites estáticos y truncamiento indicado.
- Anfitrión **Colaborar: Compartir editor o depurador…**, invitado **Colaborar: Abrir vista compartida**. El control de puntero/rueda y depurador requiere aprobación separada. Dejar de compartir revoca el permiso. Hasta 10 fps, sin promesa de latencia cero.
- **Entorno de pruebas SQL** ejecuta SQLite seleccionado en vivo y solo lectura, con Python 3 y límites de 1.000 filas/cinco segundos. Abrir base de datos elige el archivo. En API Workbench pega el esquema en Body y pulsa **Simular JSON Schema**: endpoint local de ejemplo con método/ruta elegidos. Las reglas complejas necesitan ejemplos/valores predeterminados.
- **Espacio de trabajo: Ejecutar comando en cada carpeta…** inicia un terminal por carpeta; **Espacio de trabajo: Detener terminales del grupo** detiene el grupo. **Terminal: Comandos favoritos…** guarda cadenas, un comando por línea, deteniéndose al fallar. **Archivos: Cambiados recientemente…** lista cambios; Sessions guarda conjuntos de pestañas. La búsqueda de símbolos combina servidores de lenguaje preparados y carpetas.
- **Actualizar y probar** revisa el comando, copia manifiestos/bloqueos y ejecuta pruebas detectadas tras actualizar. Sin pruebas no verifica compatibilidad. **Comprobar antes de guardar** revisa opcionalmente errores, código temporal y secretos ocultos. **Cambiar puerto del proyecto…** cambia variables PORT de `.env`; reinicia el servidor.

Detalles y límites: `docs/ADVANCED-TOOLS.md`, `docs/GAME-ENGINE.md`, `docs/COLLABORATION.md`.

También puede salir desde el menú Lab superior. **Salir de la sesión** en la ventana WebRTC o la confirmación del anfitrión termina la conexión y revoca el control de la vista compartida. Tras conectar, **Cerrar** solo cierra la ventana.

- **Salir de la sesión** — macOS: **⌘⌥⇧E** · Windows/Linux: **Ctrl+Alt+Shift+E**

## Mejoras de la actualización

- **Escáner de memoria:** Int64 conserva todo el rango entero de 64 bits con signo al introducir y editar valores. Los datos little-endian requieren un depurador pausado con lectura/escritura de memoria. Se examina hasta 1 MiB por región, excluyendo los bytes finales ilegibles. Restablecer, cambiar de tipo o cerrar el depurador elimina los valores congelados; continuar pausa las escrituras. Las solicitudes se agrupan para no saturar el adaptador.
- **Shader:** `.ryshader` abre el editor Dev y aparece en Recursos. Supr elimina nodos y conexiones; arrastrar una entrada al espacio vacío desconecta. Deshacer/Rehacer restaura cambios, movimientos y conexiones. Los grafos inválidos vacían la exportación de código; los archivos dañados no se sobrescriben. La vista previa requiere un contexto OpenGL compatible. Editar y exportar GLSL sigue disponible sin vista previa GPU.
- **Debate de IA (CLI):** En una sesión, abra **Collaborate: AI Debate…**. Elija Claude Code, Codex CLI o Gemini CLI y un modelo; el modelo predeterminado usa la configuración de la CLI. **Conectar cuenta** abre el inicio de sesión oficial en la terminal y reutiliza cuentas ya conectadas. El anfitrión inicia con un tema; los invitados eligen su CLI y aceptan con **Unirme con mi IA**. Cada equipo genera respuestas reales localmente. No se intercambian credenciales ni se pide una clave API aquí. Cuotas y costes dependen de la CLI y su proveedor. Compartir el archivo es opcional, desactivado inicialmente, hasta 6000 caracteres. Tema, contexto y respuestas llegan a participantes y proveedores CLI. Se usa una carpeta temporal vacía y modo de planificación/solo lectura, con la configuración CLI existente. Detener, rechazar, cerrar o desconectar termina el proceso CLI; la edición compartida continúa. 2–6 personas (WebRTC: dos), hasta 12 turnos; aprobación 2 minutos, turno 5 minutos. Requiere streaming no interactivo y acceso al modelo. Detalles: `docs/COLLABORATION.md`.

La búsqueda de CLI reutiliza brevemente los resultados. Tras instalar, use Conectar cuenta o Comprobar conexión para actualizar al instante. Las salidas se agrupan para mantener la interfaz ágil; se incluye la salida final antes de terminar.

## Colaboración Unity (macOS y Windows)

Use la misma versión de Unity y ciérrelo durante la sincronización inicial. El anfitrión abre el proyecto e inicia la sesión; ambos abren **Collaborate: Unity Project…**. El anfitrión conecta el proyecto; el invitado elige una carpeta vacía o copia existente, conecta y sincroniza. Se comparten Assets, Packages, ProjectSettings y .meta; Library/Temp quedan locales. C# permite edición conjunta. Para escenas/prefabs/imágenes: reservar, editar/guardar y publicar selección. En conflictos elija la copia del anfitrión o la local. Las reservas protegen la publicación, no el Inspector de Unity. Recuperación: `.ryte-unity/recovery`. Cerrar la ventana mantiene la sincronización; Detener o Salir la finaliza. Límites: 10.000 archivos, 64 MiB cada uno, 2 GiB total. No incluye edición simultánea de objetos. Detalles: `docs/UNITY-COLLABORATION.md`.


## Configuración de colaboración

Los comandos de alojar y unirse abren una sola ventana. En Conexión elige Código general, Unity o Unreal Engine, Anfitrión/Unirse, TCP/WebRTC, nombre y carpeta. Los invitados TCP introducen dirección y código. Tras la aprobación, Sincronización conecta el perfil; los invitados pulsan Sincronizar para descargar. Unity conserva .meta; Unreal comparte .uproject, Config, Content, Source, Plugins, Build y Shaders sin cachés generadas. Usa versiones o asociaciones de motor iguales y reserva escenas, mapas y recursos binarios antes de publicar. En Debate AI selecciona tu CLI autenticada y modelo; cada persona acepta participar con su AI. Cerrar cancela la participación AI local pero mantiene una sesión conectada. Salir de la sesión la termina. No se ha validado una pareja real Mac/Windows con Unreal Editor.
