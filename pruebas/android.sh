#!/bin/bash
# Usa la app en un Android simulado (ver .github/workflows/probar-android.yml).
P=es.doc.doctextplus
foto() { # sale en el registro
    adb exec-out screencap -p > /tmp/f.png
    convert /tmp/f.png -resize 400x -quality 55 /tmp/f.jpg
    echo "FOTO $1"; base64 -w 3000 /tmp/f.jpg; echo "FIN $1"
}
toca() { adb shell input tap "$1" "$2"; sleep "${3:-0.6}"; }
adb install -r app.apk
adb install -r teclado.apk || true
adb shell pm list packages | grep -i -E "keyboard|inputmethod|leantype"
adb shell ime list -a -s
IME=$(adb shell ime list -a -s | tr -d '\r' | grep -i -E "lean|heli" | head -1)
if [ -n "$IME" ]; then adb shell ime enable "$IME"; adb shell ime set "$IME"; fi
adb shell settings get secure default_input_method
adb shell appops set $P MANAGE_EXTERNAL_STORAGE allow
{ echo "# Prueba"; echo; echo "- uno"; echo "- dos"; echo; for i in $(seq 80); do echo "Línea $i con unas cuantas palabras"; done; } > /tmp/prueba.md
adb push /tmp/prueba.md /sdcard/Download/prueba.md
adb logcat -c
adb shell am start -W -a android.intent.action.VIEW -d file:///sdcard/Download/prueba.md -t text/markdown -n $P/.Actividad
sleep 6; foto 1
toca 500 1400 2; foto 2
adb shell dumpsys window InputMethod | grep -i -E "frame|touchable" | head
adb shell uiautomator dump --windows /sdcard/v.xml; adb pull /sdcard/v.xml /tmp/v.xml; python3 - <<'P'
import re
t=open('/tmp/v.xml').read()
for m in re.finditer(r'<node [^>]*>',t):
    n=m.group(0); g=lambda k:(re.search(k+r'="([^"]*)"',n) or [0,''])[1]
    if g('content-desc') or g('text'): print(g('package'),g('text')[:30],'|',g('content-desc')[:30],g('bounds'))
P
adb logcat -d | grep -E "Qt|doctext|AndroidRuntime" | tail -30
