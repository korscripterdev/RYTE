# Primeros pasos

RYTE es un editor de código nativo. Todo viene integrado: no hay extensiones que instalar.

- **Abrir una carpeta**: Archivo › Abrir carpeta… (Ctrl+K Ctrl+O), arrastra una carpeta a la ventana o elige una en *Recientes* de la página de bienvenida. La carpeta es el espacio de trabajo: explorador, búsqueda, Git, servidores de lenguaje, herramientas de compilación y terminal trabajan dentro de ella.
- **Abrir un archivo**: haz clic en el explorador, usa la apertura rápida (Ctrl+P), Archivo › Abrir archivo… (Ctrl+O) o arrástralo a la ventana.
- **Encontrar cualquier comando**: la paleta de comandos (Ctrl+Shift+P) muestra todos los comandos con su atajo. Escribe unas letras para filtrar.
- **Cambiar cualquier cosa**: Configuración (Ctrl+,) tiene todas las opciones; Theme Studio cambia el aspecto de RYTE.
- RYTE recuerda la carpeta, los archivos, el diseño y el tamaño de la ventana y los restaura la próxima vez (*Configuración › Área de trabajo › Restaurar sesión*).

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

# Área de trabajo y diseño

La ventana está formada por paneles redondeados:

- **Barra de actividades** (a la izquierda): Explorador, Buscar, Control de código fuente, Proyecto, Ejecutar y depurar, y abajo Theme Studio y Configuración. Pulsa de nuevo el icono activo para ocultar la barra lateral.
- **Barra lateral principal**: muestra la vista elegida en la barra de actividades.
- **Área de edición**: pestañas de los archivos abiertos. Divídela con Ctrl+\ para ver archivos lado a lado; cada división es un *grupo de editores*.
- **Barra lateral secundaria**: el esquema del archivo actual.
- **Panel**: Terminal, Salida, Problemas, Referencias y Consola de depuración.
- **Barra de estado**: rama de Git, problemas, posición del cursor, sangría, codificación, lenguaje, intérprete de Python, estado del servidor de lenguaje y tema. Haz clic en un elemento para actuar sobre él.

## Botones de diseño

Los cuatro botones de arriba a la derecha muestran u ocultan la barra lateral principal (Ctrl+B), el panel (Ctrl+J) y la barra lateral secundaria (Ctrl+Alt+B). El primero abre **Personalizar diseño**: mostrar u ocultar cada parte, mover la barra lateral a la izquierda o derecha, el panel abajo, a la izquierda o a la derecha, modo Zen (Ctrl+K Z) y pantalla completa (F11).

## Pestañas

Arrastra las pestañas para reordenarlas. Con clic derecho: Cerrar, Cerrar los demás, Dividir a la derecha, Copiar ruta y Mostrar en el explorador. Un punto (●) indica cambios sin guardar. Ctrl+Tab y Ctrl+Shift+Tab cambian de pestaña; Ctrl+W cierra una.

Ctrl+K Ctrl+W cierra todos los editores y Ctrl+K U cierra los guardados. **Ctrl+Shift+T** vuelve a abrir el último editor cerrado. **Ctrl+R** (Abrir reciente) muestra las carpetas y archivos recientes; Archivo › Nueva ventana (Ctrl+Shift+N) abre otra ventana.

## Paleta de comandos y apertura rápida

- **Ctrl+P** — busca un archivo por nombre. Escribe `:` y un número para ir a una línea.
- **Ctrl+Shift+P** — ejecuta cualquier comando.
- **Ctrl+Shift+O** — salta a un símbolo (función, clase…) del archivo actual.
- **Ctrl+G** — ir a una línea.

El cuadro de búsqueda de la parte superior (*centro de comandos*) también abre la apertura rápida.

# Explorador

- Haz clic en una carpeta para abrirla —su flecha gira hacia abajo— y otra vez para cerrarla.
- Un clic abre un archivo (o doble clic, ver *Explorador › Abrir con un clic*).
- Clic derecho: Archivo nuevo, Carpeta nueva, Renombrar, Mover a la papelera, Copiar ruta, Copiar ruta relativa, Mostrar en el Explorador de archivos/Finder y Abrir en terminal.
- Arrastra archivos y carpetas para moverlos (con una confirmación que puedes desactivar).
- Los nombres se colorean según su estado en Git: modificado, agregado, sin seguimiento, eliminado.
- Archivos ocultos, nombres excluidos (*Archivos › Excluir*, admite comodines), orden, iconos, sangría y espaciado están en Configuración › Explorador.

- **EDITORES ABIERTOS** (encima de la carpeta) lista los archivos abiertos por grupo de editores; ● marca los no guardados y × los cierra.
- **ESCALA DE TIEMPO** (debajo de la carpeta) muestra el historial local y los commits de Git del archivo activo. Haz clic en una entrada para compararla con el archivo actual; clic derecho para restaurarla.
- Clic derecho en un archivo › **Seleccionar para comparar** y luego clic derecho en otro › **Comparar con '…'** para abrirlos en el editor de diferencias.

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

- Haz clic en la codificación de la barra de estado para **Volver a abrir con codificación** o **Guardar con codificación**: UTF-8, UTF-8 con BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 y más. Con *Adivinar codificación* activado, los archivos que no son UTF-8 válido se abren con la codificación del sistema.
- Haz clic en LF/CRLF para cambiar el fin de línea y en la sangría para cambiar entre tabulaciones y espacios, cambiar el tamaño o volver a detectarla.
- Se siguen los archivos **.editorconfig**: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` e `insert_final_newline` (*Archivos › EditorConfig*).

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

## Lenguajes y fragmentos

El resaltado cubre más de 350 lenguajes. Cambia el lenguaje del archivo con Ctrl+K M o haciendo clic en el lenguaje de la barra de estado. Los fragmentos aparecen en la lista de sugerencias y se expanden con Tab.

# Ejecutar y compilar

- **F5** inicia la depuración (o continúa en pausa). **Ctrl+F5** ejecuta sin depurar. **Ctrl+Shift+B** compila el proyecto.
- RYTE detecta el sistema de compilación de la carpeta: CMake (con Ninja si está disponible), Gradle (Groovy y Kotlin DSL), Maven, .NET y Python. La vista **Proyecto** muestra las herramientas detectadas y las tareas de Gradle.
- **Ejecutar archivo actual** compila y ejecuta un único archivo: C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust y más.
- La salida aparece en el terminal. Tipo y carpeta de compilación, argumentos de CMake/Gradle, el estándar de C++ y las opciones del compilador están en Configuración › Ejecución y compilación.

- **Tareas**: Terminal › Ejecutar tarea… ejecuta una tarea de `.vscode/tasks.json` (formato de VS Code: `command`, `args`, `options.cwd`, `env`, ajustes por sistema operativo, variables como `${workspaceFolder}` y `dependsOn`). La tarea de compilación predeterminada se ejecuta con Ctrl+Shift+B y la de prueba con *Ejecutar tarea de prueba*. *Configurar tareas…* crea el archivo.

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

El panel del terminal (Ctrl+`) ejecuta comandos en tu shell: cmd.exe en Windows por defecto, o PowerShell, Git Bash o el que pongas en *Terminal › Shell*. Arriba y Abajo recuperan comandos anteriores, Ctrl+C detiene el comando y `cd` cambia de carpeta. Los programas que leen entrada (`input()` de Python, el REPL) reciben lo que escribes. Colores, barras de progreso y salida UTF-8 se muestran correctamente. Fuente, historial, variables de entorno y más están en Configuración › Terminal.

Abre varios terminales con **Ctrl+Shift+`** (Nuevo terminal) y divide uno con **Ctrl+Shift+5**. La lista de la derecha cambia de terminal; clic derecho para cambiar el nombre o terminarlo. Si el terminal activo está ocupado, Ejecutar y Compilar usan otro terminal.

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

# Búsqueda

Buscar (Ctrl+Shift+F) recorre todos los archivos de la carpeta. Activa mayúsculas y expresiones regulares y limita a archivos como `*.cpp, *.h`. Los resultados se agrupan por archivo; haz clic para abrirlo en esa línea. Carpetas excluidas, máximo de resultados y tamaño máximo están en Configuración › Buscar.

Haz clic en la flecha a la izquierda del cuadro de búsqueda (o pulsa Ctrl+Shift+H) para **reemplazar en archivos**. Las expresiones regulares pueden usar grupos `$1`. Reemplaza un resultado, todo un archivo o todo; los archivos abiertos se cambian en el editor (un solo paso de deshacer) y también se busca el texto sin guardar. *Solo palabras completas* y el campo *archivos para excluir* acotan la búsqueda.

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

Con un archivo Markdown abierto, Ctrl+Shift+V abre una vista previa en directo al lado. Fuente, tamaño y márgenes en Configuración › Markdown.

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

Guarda un tema para conservarlo, o impórtalo y expórtalo como JSON para compartirlo. Tema de color… (Ctrl+K Ctrl+Shift+T) cambia de tema rápidamente. Al pulsar una muestra de color se abre el selector de color de RYTE: arrastra en el cuadrado para la saturación y el brillo, usa las barras para el tono y la opacidad, escribe un valor hexadecimal o RGBA, elige entre los colores del tema o los recientes, o toma un color de cualquier parte de la pantalla con el cuentagotas.

# Configuración

Configuración (Ctrl+,) muestra todas las opciones por categoría. Escribe en el cuadro de búsqueda para encontrar una por nombre, clave o descripción; escribe `@modified` para ver solo lo que cambiaste. Cada ajuste cambiado tiene un punto y un botón para restablecerlo.

- **Ámbito de lenguaje**: elige un lenguaje arriba para cambiar ajustes solo para él (por ejemplo, otro tamaño de tabulación para Python).
- **settings.json**: todos los ajustes se guardan en un archivo JSON editable (*Abrir settings.json*); los cambios se aplican al guardar.
- La rueda del ratón desplaza la página en lugar de cambiar campos numéricos, controles deslizantes y listas (*La rueda cambia valores* lo vuelve a activar).
- **Idioma de la interfaz**: English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский y Português (Brasil). RYTE se reinicia para aplicarlo.

La lista completa de ajustes con descripción y valor predeterminado está al final de esta ayuda.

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
