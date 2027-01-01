# DOCTextPlus

Versión nativa de [DOCText](https://github.com/daviddoc/DOCText) en C++ y Qt 6, para que gaste mucha menos memoria. En desarrollo: todavía no sustituye a DOCText.

El prototipo cumplió las dos condiciones para seguir: menos de 120 MB en Linux con la bóveda cargada, y escribir con comodidad en el móvil. Los 120 MB siguen siendo el tope.

## Etapas

1. **Guardar sin riesgo** (hecha).
2. **Uso diario en escritorio** (hecha): pestañas, árbol de carpetas, paleta de comandos, atajos, panel derecho, paneles divididos, vista de lectura, buscar y reemplazar, tamaño de letra y varias bóvedas.
3. **Escribir** (hecha): tablas, listas, títulos, llamadas, plegado, snippets, personas, etiquetas (también renombrarlas en todas las notas) y autocompletado.
4. **Agenda y Procesos** (en marcha): la agenda y los procesos están hechos, con el buscador único.
5. **Android** (primera versión hecha): archivos sueltos de otras apps y bóveda en una carpeta del dispositivo. También la barra de botones sobre el teclado.
6. **El resto** (exportar y tarjetas, hechos): ver PDF, audio, temas y actualizaciones.

## Cómo cuida las notas

- Cada bóveda se abre en **solo lectura** hasta que se da permiso.
- Antes de escribir comprueba que el archivo sigue como lo leyó. Si ha cambiado fuera, no escribe: enseña las diferencias y pregunta.
- Escribe una copia temporal y sustituye el archivo de una vez. Un corte no deja notas a medias.
- Si la nota no ha cambiado, no la toca.
- Lo que no podría devolver igual (no está en UTF-8, o mezcla saltos de línea de Windows y de Linux) se abre en solo lectura.
- Las versiones anteriores y lo que quede sin guardar van a los datos del programa, en el equipo, nunca a la bóveda.

## Usar

- `./doctextplus [carpeta]`, o elegir la carpeta al abrir. Recuerda la última.
- **Ctrl+K** (o Ctrl+P): todas las órdenes y los ajustes. Los atajos se cambian en Ajustes; de entrada son los de DOCText.
- **Ctrl+O**: abrir una nota escribiendo unas letras; con Ctrl+Intro, en otra pestaña. Con `nota#título`, va a ese título.
  Con una barra al final (`actas/`) busca solo carpetas, e Intro la abre en el árbol.
- **Ctrl+S**: guardar. **Ctrl+N**: nota nueva. **F2**: renombrar.
- **Ctrl+W**, **Ctrl+Mayús+T**, **Ctrl+Tab**: cerrar, reabrir y cambiar de pestaña. **Ctrl+Alt+←/→**: atrás y adelante.
- **Mover a…** (botón derecho en el árbol, menú de la nota o paleta): se busca la carpeta, o se escribe una nueva.
- En el árbol, con ratón: arrastrar para mover, botón derecho para lo demás, y Ctrl+clic o botón central para abrir en otra pestaña.
- En el árbol, con teclado (**Ctrl+Mayús+E** para ir): flechas, Intro para abrir, F2, Supr, Ctrl+Z para deshacer el último movimiento, escribir para saltar a un nombre y Esc para volver a la nota.
- **Ctrl+Alt+V** y **Ctrl+Alt+H**: dividir a la derecha y abajo. La misma nota puede verse en varios paneles. También vale arrastrar una pestaña a un borde, o a la barra de otro panel. **Ctrl+Alt+RePág/AvPág**: cambiar de panel.
- **Alt+Z**: partir o no las líneas largas. Clic en un número de línea: seleccionarla.
- El título de arriba es el nombre del archivo: al cambiarlo se renombra.
- **Ctrl+Mayús+F**: buscar en todas. Vale `"frase exacta"`, `#etiqueta` y `ruta:carpeta`.
- **Todos los buscadores** (paleta, notas, enlaces, esquema, etiquetas, snippets, personas y atajos) van igual: buscan al escribir, aunque falten letras. Intro elige el primero y ↓ baja a los resultados; allí, flechas, Inicio, Fin, RePág y AvPág, Intro para elegir, y Esc (o ↑ en el primero) para volver a lo escrito.
- **Ctrl+Alt+O**: las bóvedas que se han abierto. Cada una recuerda sus pestañas y su permiso, y solo se carga una a la vez.
- **Ctrl++**, **Ctrl+-** y **Ctrl+0**, o Ctrl+rueda: tamaño de letra de las notas, al editar y al leer.
- **Ctrl+clic** en un enlace, una dirección o una etiqueta: abrirlo.
- **Mayús+rueda**: de lado, en las pestañas, las notas sin partir y las tablas anchas.
- Tras unos segundos sin tocar nada, devuelve al sistema la memoria que ya no necesita.
- Las pestañas guardadas que llevan más de tres minutos sin verse dejan la memoria. Al volver a ellas se leen otra vez, sin lo que se podía deshacer.

## Escribir

- **Tablas**: se alinean al salir de la celda. **Tab** y **Mayús+Tab** cambian de celda e **Intro** baja; al final añaden una fila, e Intro en una última fila vacía sale de la tabla. Los botones de encima (y la paleta, escribiendo «tabla») insertan, borran, mueven, ordenan, transponen y filtran.
- Al **pegar** desde Excel, una web o un CSV se crea la tabla, o se rellena la que haya. **Ctrl+Mayús+V** pega sin convertir. «Copiar para Excel» (también en el botón derecho) hace lo contrario, con la tabla o con lo seleccionado de ella.
- **Listas**: Intro sigue la lista y en un elemento vacío sube un nivel. Tab y Mayús+Tab mueven el elemento con sus hijos, y **Alt+↑/↓** lo cambia de sitio. Las numeradas se numeran solas. **Mayús+Intro**: otra línea en el mismo elemento.
- **Plegar** títulos y listas: flechas del margen o **Ctrl+Alt+[**. Hace falta Qt 6.8 o posterior; con uno más antiguo no aparece, ni tampoco el filtro de tablas.
- En Ajustes → Escritura: nivel de los títulos (H1, H2…) a la izquierda o al final, qué pone Tab, numeración y guías de las listas.

- Al escribir **`[[`**, **`#`**, **`@`** o **`/`** se ofrecen notas y sus títulos, etiquetas, personas y fechas («mañana», «en 3 semanas»), y bloques y snippets. Flechas, e Intro o Tab para elegir; Esc lo quita. **Ctrl+Espacio** lo pide. Con una nota marcada en la lista de `[[`, `#` enseña sus títulos.
- **Snippets, etiquetas base y personas** salen de la carpeta `.doctext`, con los archivos de DOCText (`snippets.md`, `etiquetas.md`, `personas.md` o `personas.csv`). Se cambian desde el panel derecho (F2 o el lápiz) o abriendo el archivo.
- **Barra de botones** encima del teclado del móvil. En Ajustes se eligen los botones y su orden, o que salga también en el ordenador.

- **Varios cursores**: **Ctrl+Alt+↑/↓**, **Alt+clic**, **Ctrl+D** (la siguiente aparición de lo elegido) y **Ctrl+Mayús+L** (todas). Se escribe, se borra y se pega en todos a la vez; todos con la forma y el color del cursor. Esc deja uno.
- **Ordenar, unir y limpiar líneas**, y cambiar las comillas: en la paleta, escribiendo «texto». Actúa sobre lo elegido.
- **Texto de un PDF**: al pegarlo se ofrece quitar los cortes de línea y los guiones; antes se ve cómo queda. Se puede apagar en Ajustes.
- **Emojis**: **Ctrl+Alt+.**, y se buscan por su nombre en español.
- **Apartados** (un título y lo que lleva debajo): **Ctrl+Alt+S** lo elige, **Ctrl+Alt+C** lo copia y **Ctrl+Alt+X** lo corta. También con el botón derecho en el esquema.
- **Copiar o mover a otras notas** lo elegido o el apartado, y **comparar** la nota con otra o con el portapapeles: en la paleta.
- Una dirección pegada encima de unas palabras las convierte en enlace.

## Buscar y reemplazar

Aquí la búsqueda es exacta: ni letras salteadas ni tildes de más.

- **Ctrl+F**: en la nota. Intro o ↓, el siguiente; Mayús+Intro o ↑, el anterior; **F3** y **Mayús+F3**, sin tener el buscador abierto. Distingue mayúsculas (Aa), palabra completa ([ab]), expresión regular (.*) y solo lo seleccionado (Sel).
- **Ctrl+H**: reemplazar. Intro cambia el que toca y va al siguiente; Ctrl+Intro, todos de una vez. Ctrl+Z lo deshace.
- **Ctrl+Mayús+H**: en todas las notas, o en una carpeta. Antes se ve cada cambio y se desmarca lo que no se quiera (con la casilla o con Espacio).
- **Renombrar una etiqueta**: en el panel de etiquetas, con el lápiz o F2. También las de dentro (`#una/dos`), las de las propiedades y la lista base. El código no se toca.
- Los cambios en varias notas se deshacen de una vez, y antes de escribir se guarda la versión de cada nota. Si una nota ha cambiado desde que se vio, no se toca y se avisa. Si está abierta y sin guardar, el cambio se hace en su pestaña y sigue sin guardar. Las tablas alineadas lo siguen estando.
- En una expresión regular valen `$1`, `$&`, `$<nombre>`, `\n` y `\t` en lo nuevo.

## Leer

- **Ctrl+E**, o los tres botones de arriba: editar, las dos cosas a la par, o leer la nota con su formato. Cada panel recuerda cómo se veía.
- Las casillas se marcan con un clic, y las llamadas con `-` o `+` se pliegan. Los enlaces abren la nota (con Ctrl, en otra pestaña), las etiquetas las buscan y lo de fuera se abre en su programa.
- Se ven las imágenes (`![[foto.png|300]]`), las notas incrustadas (`![[nota#Apartado]]`), las propiedades y el código con colores. Las imágenes de internet no se bajan: queda su enlace.
- Con el teclado: flechas, espacio, RePág, AvPág, Inicio y Fin. Botón derecho (o pulsación larga): copiar, o editar por ahí.
- De momento, el texto se selecciona trozo a trozo; fórmulas, Mermaid y PDF llegarán más adelante.

## Tarjetas

- Un `.csv` de preguntas (el de **NotebookLM**, el de **Anki** o uno propio con *Pregunta* y *Respuesta*) se abre como un mazo. Ctrl+K → **Tarjetas: abrir un mazo**. Con Ctrl+E, el texto, los dos a la par o las tarjetas.
- **Estudiar**: Espacio enseña la respuesta y 1–4 la califica (Otra vez, Difícil, Bien, Fácil); H, la pista; Z vuelve atrás; E la edita. Cuándo vuelve cada una se calcula como en DOCText.
- **Test**: con opciones o escribiendo la respuesta (sin contar tildes ni mayúsculas), nota final y repetir las falladas.
- **Editar**: en fichas; en el archivo solo cambia el trozo de esa tarjeta.
- Lo aprendido va aparte, en `.doctext/tarjetas-plus.json`. El de DOCText se lee la primera vez y no se toca.

## PDF

Los PDF se abren en una pestaña (también desde `[[apuntes.pdf]]`, y `![[apuntes.pdf#page=5]]` va a esa página). Solo se leen.

| Para | Teclas |
|---|---|
| Desplazarse | flechas, AvPág/RePág, Espacio, Inicio, Fin |
| Ampliar, reducir, ajustar al ancho | `+`, `−` (o Ctrl+rueda), `0` |
| Buscar (no distingue acentos) | Ctrl+F; Intro y Mayús+Intro |
| Índice | `I` |
| Ir a una página | Ctrl+G |
| Copiar lo seleccionado | Ctrl+C |

Recuerda por dónde ibas en cada PDF. En Linux hace falta el paquete `libqt6pdf6`; sin él, el PDF se abre con otro programa y lo demás funciona igual.

## Audio

Al abrir un audio (desde el árbol o un enlace) suena en una barra fija abajo, aunque cambies de nota. Lista de la misma carpeta, velocidad de 0,5× a 3×, saltos, repetir, y recuerda por dónde ibas.

Con el foco en la barra: Espacio o K, ← → (5 s), J y L (saltos), `<` y `>` (velocidad), Esc. Las órdenes «Audio: …» están en Ctrl+K.

En Linux hace falta `libqt6multimedia6`. En el móvil no suena en segundo plano.

## Exportar

- **Exportar…** (menú de la nota, botón derecho en el árbol o Ctrl+K): **PDF**, **Word**, **EPUB** o **HTML**. Se recuerda lo último que se eligió.
- **PDF**: hoja A4 vertical u horizontal, márgenes y letra; con índice, enlaces y número de página. Una tabla ancha encoge un poco; si no basta, va en una hoja horizontal; y si tampoco, se reparte en varias repitiendo la columna que dice qué es cada fila.
- **Word** (.docx): para seguir editándolo. Títulos, listas y tablas propios de Word, casillas que se marcan, imágenes y enlaces. Las tablas anchas, como en el PDF.
- **EPUB**: para un lector de libros. De una nota, con un capítulo por cada título grande; o de una **carpeta entera** (botón derecho en el árbol, o Ctrl+K), con un capítulo por nota, el índice por carpetas y los enlaces entre ellas. Si se vuelve a exportar, el lector lo toma por el mismo libro.
- **HTML**: un solo archivo, con las imágenes dentro.
- Siempre en claro. Los enlaces a otras notas y las etiquetas quedan como texto.

## Agenda

Una nota es una agenda si tiene dos de estas tres cosas: `proyectos:` en sus propiedades, `## Calendario`, y alguno de los apartados `## Tareas`, `## En espera` o `## Difusión`. Se ve como agenda al abrirla, esté dentro o fuera de la bóveda; lo que se hace en ella cambia el texto de la nota, y nada más que las líneas que toca.

- **Ctrl+Alt+A** abre la agenda, y cambia entre agenda y texto. **Ctrl+Alt+Q** añade algo desde cualquier nota.
- Cinco vistas, con las teclas **1** a **5**: lista por días, semana, mes, curso y tablero. **AvPág** y **RePág** pasan de semana, mes o curso; **T** vuelve a hoy. Se recuerda la última.
- Se arrastra de un día a otro, o entre columnas del tablero: con el ratón, o con el dedo tras mantener pulsado. Manteniendo pulsado sin mover, o con el botón derecho, sale el menú.
- Tareas y eventos salen juntos, por días. **E**, tocar la hora o el dibujo, o deslizar a la derecha cambia una tarea en evento y al revés; **Supr** o deslizar a la izquierda la borra. Todo se deshace con **Ctrl+Z**.
- **N** añade: `mañana 17:00-18:30 #etiqueta @persona Asunto`. Cada dato pasa a su botón al escribirlo, y los botones también lo ponen. Varios días (`12, 14 y 21 abr`) hacen una serie.
- En el panel también están las subtareas, la categoría y la cuenta atrás (`#countdown`), que se ve bajo el árbol de notas. Las categorías propias son columnas del tablero y apartados `## Nombre` de la nota.
- **Intro** edita con el mismo panel; Intro guarda y Esc lo deja como estaba.
- Las etiquetas y las personas son las de la bóveda (`.doctext`).
- Varias a la vez: **Ctrl+clic** o **Espacio** las elige (en el móvil, «Elegir varias» del menú), y abajo se cambian de día o se borran.
- **/** o **Ctrl+Mayús+F** busca a la vez en la agenda, en los procesos y en las notas, con `#etiqueta` y `@persona`. En la agenda queda solo lo que coincide, en la vista que sea: una franja lo avisa, con el recuento, flechas para ir de uno a otro y una × (o **Esc**) para quitarlo.
- **Ctrl+E**, o los tres botones de arriba, como en las demás notas: el texto, los dos a la par, o solo la agenda (o los procesos). Se recuerda lo último.
- A la par, lo que se cambia en un lado se ve en el otro. Al tocar una tarea o una casilla, el texto va a su línea o a su celda y la marca; el cursor del texto señala la suya. La línea del centro se arrastra.
- En la lista, al tocar un día del calendario se ve ese día, aunque haya pasado o no tenga nada.

## Procesos

Una nota de procesos lleva tablas con un paso en cada fila y un centro o una actividad en cada columna: `████████` es hecho, `▒▒▒▒▒▒▒▒` no aplica, y el código del paso, pendiente. **Ctrl+Alt+P** la abre, y cambia entre procesos y texto. Cada cambio toca solo sus casillas.

- En el escritorio se ve la tabla entera; el nombre de una columna abre su ficha al lado. En el móvil, la lista y la ficha de cada uno; la tabla también se puede ver.
- Cada clic, **Espacio** o **Intro** pasa al siguiente estado: vacío, hecho (verde), no aplica (naranja) y otra vez vacío. **D**, **N** y **P** van directos a hecho, no aplica y vacío. A trazos, lo que depende de otros.
- Por tandas: se arrastra sobre las casillas, o **Mayús+flechas**, **Ctrl+clic** o **Ctrl+A**; en el móvil, se mantiene pulsada una y se tocan las demás.
- Al elegir un resultado del buscador se va a su casilla. `roble informe final` lleva a la de ese centro y ese paso; un centro solo, al paso por el que va; `@persona`, a su nombre.
- **O**, o el botón derecho sobre un nombre: **organizar**. Dos listas, columnas y pasos, que se ordenan arrastrando o con **Alt+↑** y **Alt+↓**; **Intro** cambia el nombre, **Supr** quita y **N** añade. También se ponen y quitan las separaciones `░░░` y los ponentes. **A** añade un centro o una actividad con su etiqueta.
- Los pasos nuevos que llevan un texto tienen un `=` delante del código.
- «Reiniciar el año» vacía lo hecho en los bloques que se elijan. «Llevar a la agenda» hace una tarea con el paso y su etiqueta.
- El nombre de un paso, o **M**, lo enseña en todos, para marcarlo de seguido.
- Las filas con un lápiz llevan un valor (nombre, horas, importe): al pulsar una celda se escribe, sin riesgo de borrarlo dando la vuelta a los estados.
- Los bloques a medias salen desplegados. En los ajustes, cada bloque puede estar siempre plegado o desplegado, por separado en centros y actividades. **H** oculta lo hecho.

## Adjuntos y otros archivos

- **Ctrl+Alt+F**, `/` y «Adjuntar un archivo», soltarlo sobre la nota o pegar una imagen: se copia a la carpeta «adjuntos» que hay junto a la nota y se pone su enlace.
- El árbol enseña también adjuntos y archivos de texto, con un punto hueco. Los adjuntos se pueden ocultar en Ajustes. Se renombran, se mueven y se borran como las notas, y sus enlaces se corrigen.
- Las imágenes se abren en un visor, con ampliación. El resto, en su programa.
- CSV, HTML, XML, CSS, JSON, YAML, INI, Python, JavaScript, SQL y guiones de terminal salen con colores.
- **Ctrl+Mayús+S**: guardar como. **Ctrl+Alt+N**: nota suelta, un borrador sin nombre. Con bóveda va a «Borradores»; sin ella la guarda el programa hasta que se elija sitio («Notas sueltas»).
- En Android, «Compartir» manda el texto o el archivo a otra app.

## Contador de caracteres

Un bloque ```` ```contador:280 ```` cuenta lo que lleva dentro, al escribir, al leer y en la barra de abajo. Pasa de verde a rojo según se acerca al máximo, y marca lo que sobra. **Ctrl+Alt+I** o `/contador` lo ponen; con líneas elegidas, quedan dentro.

## Aspecto y ajustes

- Letra, ancho del texto, tamaño de la interfaz, y forma, color y parpadeo del cursor: en Ajustes (**Ctrl+,**) o con **Ctrl+K**.
- «Llevar los ajustes con la bóveda» los guarda en `.doctext/ajustes-plus.json` y los pone al abrirla en otro equipo. No viajan los tamaños, los paneles ni la barra del móvil. Los de DOCText no se tocan.

## Archivos de fuera de la bóveda

**Ctrl+Mayús+O**, o `./doctextplus archivo.md`. Vale cualquier archivo de texto. Llevan una flecha (↗) en la pestaña.

En Android llegan con «Abrir con» o «Compartir». Mientras se escribe, el texto queda a salvo en el dispositivo; en el original se escribe al salir de la app, al cerrar la nota o al pulsar «Guardar», para no subir a la nube a cada letra. Si el original ha cambiado, no se pisa: se enseñan las dos versiones.

## Compilar

A mano, en Actions → «Compilar» → Run workflow.

- **Linux:** usa el Qt 6 del sistema (Plasma 6 ya lo trae).
- **Windows:** carpeta portable, sin instalar nada.
- **Android:** firmada con una clave pública de pruebas (ver `firma-pruebas`).

Identificador en Android: `es.doc.doctextplus` (convive con DOCText).

## Medir la memoria

Con el programa abierto, en Linux:

```
./medir-memoria.sh            # DOCText Plus
./medir-memoria.sh DOCText    # DOCText, con el mismo método
```

En Windows, `medir-memoria.bat` o `medir-memoria.bat DOCText`. Ahí se mide el «conjunto de trabajo privado», la misma cifra que enseña el Administrador de tareas; no es exactamente la misma medida que en Linux.

## Pruebas

`cmake -DPRUEBAS=ON` y `ctest`. `etapa1` prueba la lectura, el guardado, el historial y los enlaces; `sesion`, el editor entero con cambios desde fuera, conflictos y errores. `escribir`, las tablas, las listas, el plegado y la lectura con la vista de verdad. `paridad` compara tablas y listas con casos resueltos por DOCText, y `volcar` escribe en JSON lo que entiende el índice, para compararlo con DOCText.

## Licencias

Iconos y colores de Breeze (KDE), letra DejaVu Sans Mono y md4c para leer el Markdown: ver [LICENCIAS.md](LICENCIAS.md).
