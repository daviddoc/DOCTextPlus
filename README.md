# DOCTextPlus

Prototipo nativo de [DOCText](https://github.com/daviddoc/DOCText) en C++ y Qt 6, para decidir si merece la pena reescribirlo.

Sigue adelante solo si se cumplen las dos condiciones:

- Menos de **120 MB** de memoria en Linux con la bóveda cargada.
- Escribir y seleccionar texto en el móvil resulta cómodo.

## Fases

1. **Escribir** (hecha, a falta de confirmar un arreglo en el móvil).
2. **La bóveda** (en curso): abrirla en solo lectura, con índice, lista, búsqueda y apertura rápida. Las notas se pueden editar, pero los cambios no se guardan.
3. **Todo junto**: últimas medidas y decisión.

En Android se abre una bóveda inventada que va dentro del programa (carpeta `ejemplo`).

## Usar

- `./doctextplus [carpeta]`, o elegir la carpeta al abrir. Recuerda la última.
- **Ctrl+O**: abrir una nota escribiendo unas letras.
- **Ctrl+Mayús+F**: buscar en todas. Vale `"frase exacta"`, `#etiqueta` y `ruta:carpeta`.
- **Ctrl+clic** en un enlace `[[ ]]`: abrir esa nota.

## Compilar

A mano, en Actions → «Compilar» → Run workflow.

- **Linux:** usa el Qt 6 del sistema (Plasma 6 ya lo trae).
- **Windows:** carpeta portable, sin instalar nada.
- **Android:** sale sin firmar. La clave de firma no está en el repositorio ni en GitHub.

Identificador en Android: `es.doc.doctextplus` (convive con DOCText).

## Medir la memoria

Con el programa abierto, en Linux:

```
./medir-memoria.sh            # DOCText Plus
./medir-memoria.sh DOCText    # DOCText, con el mismo método
```

En Windows, `medir-memoria.bat` o `medir-memoria.bat DOCText`. Ahí se mide el «conjunto de trabajo privado», la misma cifra que enseña el Administrador de tareas; no es exactamente la misma medida que en Linux.

## Pruebas

`cmake -DPRUEBAS=ON` compila `volcar`, que escribe en JSON lo que el índice entiende de una bóveda. Sirve para compararlo con el índice de DOCText.
