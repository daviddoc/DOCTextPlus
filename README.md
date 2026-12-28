# DOCTextPlus

Prototipo nativo de [DOCText](https://github.com/daviddoc/DOCText) en C++ y Qt 6, para decidir si merece la pena reescribirlo.

Sigue adelante solo si se cumplen las dos condiciones:

- Menos de **120 MB** de memoria en Linux con la bóveda cargada.
- Escribir y seleccionar texto en el móvil resulta cómodo.

## Fases

1. **Escribir** (en curso): un editor con dos notas inventadas. No lee ni guarda archivos.
2. **La bóveda**: abrirla en solo lectura, con índice, lista, búsqueda y apertura rápida.
3. **Todo junto**: abrir y editar notas de la bóveda, sin guardar.

## Compilar

A mano, en Actions → «Compilar» → Run workflow.

- **Linux:** usa el Qt 6 del sistema (Plasma 6 ya lo trae).
- **Android:** sale sin firmar. La clave de firma no está en el repositorio ni en GitHub.

Identificador en Android: `es.doc.doctextplus` (convive con DOCText).

## Medir la memoria

Con el programa abierto, en Linux:

```
./medir-memoria.sh            # DOCText Plus
./medir-memoria.sh DOCText    # DOCText, con el mismo método
```
