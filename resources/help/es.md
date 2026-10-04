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
- Los nombres de archivo muestran su estado como en VS Code: **rojo** si el archivo tiene errores, **amarillo** si tiene advertencias y, si no, el color de Git. Un distintivo tras el nombre muestra el número de problemas y la letra de Git — **M** modificado, **U** sin seguimiento, **A** agregado, **D** eliminado, **R** renombrado, **!** conflicto (p. ej. `2, M`). Las carpetas muestran un punto y el color de su contenido. Los editores abiertos y las pestañas usan los mismos colores (*Explorador › Distintivos de decoración*, *Problemas › Problemas en nombres de archivo*, *Área de trabajo › Colores / Distintivos de decoración en pestañas*).
- Archivos ocultos, nombres excluidos (*Archivos › Excluir*, admite comodines), orden, iconos, sangría y espaciado están en Configuración › Explorador.

- **EDITORES ABIERTOS** (encima de la carpeta) lista los archivos abiertos por grupo de editores; ● marca los no guardados y × los cierra.
- **ESCALA DE TIEMPO** (debajo de la carpeta) muestra el historial local y los commits de Git del archivo activo. Haz clic en una entrada para compararla con el archivo actual; clic derecho para restaurarla.
- Clic derecho en un archivo › **Seleccionar para comparar** y luego clic derecho en otro › **Comparar con '…'** para abrirlos en el editor de diferencias.

**Áreas de trabajo con varias carpetas**: *Archivo › Agregar carpeta al área de trabajo…* pone varias carpetas en una ventana (o abre varias carpetas a la vez, o un archivo `.code-workspace` de VS Code con *Abrir área de trabajo desde archivo…*). Cada carpeta tiene su propio árbol con encabezado; haz clic derecho en el encabezado para agregar o quitar carpetas, buscar en la carpeta o abrir un terminal. *Guardar área de trabajo como…* escribe un archivo `.code-workspace`; la búsqueda, Apertura rápida y el editor de búsqueda abarcan todas las carpetas.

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

**Sugerencias con IA (opcional)**: en Configuración › IA elige **Claude** (introduce una clave de API de Anthropic; el código alrededor del cursor se envía a Anthropic) u **Ollama** (un modelo de código en tu equipo; nada sale de él). Las sugerencias de IA aparecen tras una breve pausa y van primero.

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
- **Permisos**: antes de que una extensión se conecte a Internet, ejecute un programa o toque archivos fuera del área de trabajo, RYTE te pregunta. Configuración › Extensiones desactiva la ejecución de extensiones o cambia esto.
