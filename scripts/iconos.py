#!/usr/bin/env python3
"""Rehace los iconos del programa a partir de recursos/app/escritorio.svg y recursos/app/android.svg. Necesita rsvg-convert y Pillow."""
import io, re, subprocess
from pathlib import Path
from PIL import Image, ImageDraw

raiz = Path(__file__).resolve().parent.parent


def dibujar(svg, lado):
    r = subprocess.run(["rsvg-convert", "-w", str(lado), "-h", str(lado)], input=svg.encode(), capture_output=True, check=True)
    return Image.open(io.BytesIO(r.stdout)).convert("RGBA")


# Escritorio: el marco va de 3 a 45 en un lienzo de 48; se recorta para que no queden márgenes.
svg = (raiz / "recursos/app/escritorio.svg").read_text()
justo = svg.replace('viewBox="0 0 48 48"', 'viewBox="3 3 42 42"', 1)
app = raiz / "recursos/app"
medidas = [16, 24, 32, 48, 64, 128, 256]
imagenes = [dibujar(justo, n) for n in medidas]
imagenes[-1].save(app / "doctextplus.ico", sizes=[(n, n) for n in medidas], append_images=imagenes[:-1])
for n in (48, 128, 256):
    imagenes[medidas.index(n)].save(app / f"icono-{n}.png", optimize=True)

# Android: los de respaldo, para antes de Android 8. El fondo es negro, como en el adaptativo.
svg = (raiz / "recursos/app/android.svg").read_text()
for nombre, lado in {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}.items():
    for archivo, parte, redondo in (("ic_launcher", 0.82, False), ("ic_launcher_round", 0.66, True)):
        g = lado * 4  # grande y luego reducido: los bordes salen limpios
        lienzo = Image.new("RGBA", (g, g), (0, 0, 0, 255))
        d = round(g * parte)
        dibujo = dibujar(svg, d)
        lienzo.alpha_composite(dibujo, ((g - d) // 2, (g - d) // 2))
        if redondo:
            mascara = Image.new("L", (g, g), 0)
            ImageDraw.Draw(mascara).ellipse((0, 0, g - 1, g - 1), fill=255)
            lienzo.putalpha(mascara)
        lienzo.resize((lado, lado), Image.LANCZOS).save(raiz / f"android/res/mipmap-{nombre}/{archivo}.png", optimize=True)
