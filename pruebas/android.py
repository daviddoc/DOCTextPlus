#!/usr/bin/env python3
"""Usa la app en un Android simulado, tocando la pantalla y las teclas de un teclado de verdad (ver probar-android.yml)."""
import base64, re, subprocess, sys, time, wave

P = "es.doc.doctextplus"
mal = 0


def adb(*a, bruto=False, falla=False):
    r = subprocess.run(["adb", *a], capture_output=True)
    if falla and r.returncode:
        print("adb", a, r.stderr.decode()[:300])
    return r.stdout if bruto else r.stdout.decode(errors="replace").replace("\r", "")


def foto(n):
    open("/tmp/f.png", "wb").write(adb("exec-out", "screencap", "-p", bruto=True))
    subprocess.run("convert /tmp/f.png -resize 400x -quality 55 /tmp/f.jpg", shell=True)
    b = base64.b64encode(open("/tmp/f.jpg", "rb").read()).decode()
    print("FOTO", n, *[b[i:i + 3000] for i in range(0, len(b), 3000)], "FIN " + n, sep="\n", flush=True)


def nodos():
    for _ in range(3):
        adb("shell", "rm", "-f", "/sdcard/v.xml") # que no valga la de antes
        adb("shell", "uiautomator", "dump", "--windows", "/sdcard/v.xml")
        t = adb("shell", "cat", "/sdcard/v.xml")
        if "<node" in t:
            break
    for m in re.finditer(r"<node [^>]*>", t):
        g = lambda k: (re.search(k + r'="([^"]*)"', m[0]) or ["", ""])[1]
        x = [int(v) for v in re.findall(r"-?\d+", g("bounds"))]
        yield g("package"), g("class"), g("text"), g("content-desc"), x


def toca(x, y, espera=0.5):
    adb("shell", "input", "tap", str(int(x)), str(int(y)))
    time.sleep(espera)


class Teclado:
    def __init__(self, paquete):
        self.p, self.t, self.sin_signos = paquete, {}, False

    def mira(self, cual):
        teclas, zona = {}, None
        for p, clase, texto, dice, b in nodos():
            if p != self.p or len(b) != 4:
                continue
            d = (dice or texto).lower()
            teclas.setdefault(d, ((b[0] + b[2]) / 2, (b[1] + b[3]) / 2))
        self.t[cual] = teclas
        print("teclas", cual, len(teclas), " ".join(teclas)[:700], flush=True)

        # Si no dice sus teclas, van por su sitio: cuatro filas iguales debajo de la barra de sugerencias.
        self.zonas = [n for n in nodos() if n[0] == self.p] if len(teclas) < 20 else []
        if len(teclas) < 20 and "leantype" in self.p:  # en un Pixel 6 de pie
            e = 2.7
            for fila, x, y in (("qwertyuiop", 24, 677), ("asdfghjkl", 44, 722), ("zxcvbnm", 83, 768)):
                for i, c in enumerate(fila):
                    teclas[c] = ((x + 39.1 * i) * e, y * e)
            teclas.update({"delete": (366 * e, 768 * e), "space": (200 * e, 813 * e), "enter": (365 * e, 813 * e), "/": (26 * e, 590 * e)})
            self.sin_signos = True

    def da(self, cual, *nombres):
        for n in nombres:
            if n in self.t[cual]:
                toca(*self.t[cual][n], 0.12)
                return True
        print("falta la tecla", nombres)
        return False

    INTRO = ("enter", "intro", "return", "new line")
    SIGNOS = ("symbol keyboard", "symbols", "symbol", "?123", "more symbols")
    LETRAS = ("letters", "letter keyboard", "abc", "alphabet")

    def prepara(self):
        self.mira("letras")
        if self.sin_signos:
            return
        self.da("letras", *self.SIGNOS)
        time.sleep(0.6)
        self.mira("signos")
        self.da("signos", *self.LETRAS)
        time.sleep(0.6)

    def escribe(self, s):
        for c in s:
            if c == "\n":
                self.da("letras", *self.INTRO)
            elif c == " ":
                self.da("letras", "space", "espacio")
            elif c.isalpha():
                self.da("letras", c)
            elif c in self.t["letras"]:
                self.da("letras", c)
            else:
                nombre = {"/": ("/", "slash"), "#": ("#", "hash", "number", "number sign"), "-": ("-", "minus", "hyphen", "dash"), "@": ("@", "at", "at sign"), "[": ("[", "left bracket")}[c]
                self.da("letras", *self.SIGNOS)
                time.sleep(0.4)
                self.da("signos", *nombre)
                time.sleep(0.3)
                if c not in "/":  # tras «/» algunos vuelven solos
                    pass
                self.vuelve()
        time.sleep(0.5)

    def vuelve(self):
        # Hay teclados que vuelven solos a las letras: se mira antes de tocar.
        ahora = {(d or t).lower() for p, _, t, d, b in nodos() if p == self.p}
        if "q" not in ahora:
            self.da("signos", *self.LETRAS)
            time.sleep(0.4)


def ver(que, si):
    global mal
    mal += not si
    print("BIEN" if si else "MAL ", que, flush=True)


ARCHIVO = "/sdcard/Download/prueba.md"


def abre(texto):
    adb("shell", "am", "force-stop", P)
    adb("shell", "rm", "-f", ARCHIVO)
    open("/tmp/prueba.md", "w").write(texto)
    adb("push", "/tmp/prueba.md", ARCHIVO)
    adb("shell", "am", "start", "-W", "-a", "android.intent.action.VIEW", "-d", "file://" + ARCHIVO, "-t", "text/markdown", "-n", P + "/.Actividad")
    time.sleep(4)


def guardado():  # se escribe al salir
    adb("shell", "input", "keyevent", "KEYCODE_HOME")
    time.sleep(2)
    t = adb("shell", "cat", ARCHIVO)
    adb("shell", "am", "start", "-n", P + "/.Actividad")
    time.sleep(1.5)
    return t


def con_teclado():
    return "mInputShown=true" in adb("shell", "dumpsys", "input_method")


def linea(n):  # altura de una línea de texto normal, contando desde la primera que hay bajo un título
    return 583 + 52.5 * n


def prueba(nombre, ime):
    print("=====", nombre, ime, flush=True)
    adb("shell", "ime", "enable", ime)
    print(adb("shell", "ime", "set", ime))
    k = Teclado(ime.split("/")[0])
    cuerpo = "# Prueba\n\n- uno\n- dos\n\n" + "".join(f"Línea {i} con unas cuantas palabras\n" for i in range(1, 81))
    abre(cuerpo)
    toca(900, linea(1), 2)
    foto(nombre + "-1")
    k.prepara()
    if len(k.t["letras"]) < 20:
        ver("se ven las teclas", False)
        foto(nombre + "-2")
        print(k.zonas)
        return
    k.escribe("\ntres\n\n")
    foto(nombre + "-2")
    t = guardado()
    ver("la lista sigue y termina con Intro", "- dos\n- tres\n\n\nLínea 1" in t.lower().replace("línea 1", "Línea 1"))
    print(repr(t[:90]))

    # Desplazar no saca el teclado; tocar pone el cursor donde se toca.
    abre(cuerpo)
    adb("shell", "input", "swipe", "500", "2000", "500", "700", "400")
    time.sleep(2)
    ver("al desplazar no sale el teclado", not con_teclado())
    foto(nombre + "-3")
    toca(1040, 1900, 2)
    ver("al tocar, sí", con_teclado())
    k.escribe("zz")
    foto(nombre + "-4")
    t = guardado()
    print([l for l in t.split("\n") if "zz" in l.lower()])
    ver("escribe en la línea tocada", any(re.search(r"palabras ?zz$", l, re.I) for l in t.split("\n")))

    # Lo que se ofrece.
    abre("# Prueba\n\n\n")
    toca(500, 1200, 2)
    k.escribe("/")
    foto(nombre + "-5")
    k.escribe("tab")
    foto(nombre + "-6")
    k.escribe("\n")
    t = guardado()
    ver("«/tab» e Intro ponen una tabla", "| ---" in t or "|---" in t)
    print(repr(t[:200]))
    foto(nombre + "-7")
    # Una palabra a medias, y a otra app.
    abre("# Prueba\n\nhola \n")
    toca(900, linea(0), 2)
    k.escribe("mundo")
    t = guardado()
    ver("la palabra a medias se guarda", "mundo" in t)
    print(repr(t))


# Lo primero: que abra. Si no, lo que ha dicho el sistema, y no se sigue.
def arranque():
    adb("logcat", "-c")
    print(adb("shell", "am", "start", "-W", "-n", P + "/.Actividad"))
    time.sleep(15)
    vivo = bool(adb("shell", "pidof", P).strip())
    dice = [t for p, _, t, _, _ in nodos() if t]
    print(adb("logcat", "-d", "-b", "crash")[-5000:])
    registro = adb("logcat", "-d").split("\n")
    suyos = {m[1] for l in registro for m in [re.search(r"Start proc (\d+):" + re.escape(P), l)] if m}
    print("PROCESOS", suyos)
    graves = [l for l in registro if len(l.split()) > 4 and (l.split()[2] in suyos or re.search(r"UnsatisfiedLink|dlopen failed|libdoctext|" + re.escape(P), l))]
    print("\n".join(graves[:150]))
    print("EN PANTALLA", dice[:12])
    ver("la app abre y sigue viva", vivo and not any("fatal" in t.lower() or "grave" in t.lower() for t in dice))
    foto("arranque")
    if mal:
        sys.exit(1)
    adb("shell", "am", "force-stop", P)


# Un PDF y un audio inventados, abiertos desde fuera: sus bibliotecas solo se cargan entonces.
def pdf_y_audio():
    adb("shell", "settings", "put", "global", "hide_error_dialogs", "1")
    adb("shell", "am", "broadcast", "-a", "android.intent.action.CLOSE_SYSTEM_DIALOGS")
    objetos = ["<< /Type /Catalog /Pages 2 0 R >>", "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
               "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 400] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>",
               None, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"]
    t = "BT /F1 24 Tf 40 340 Td (Prueba de PDF) Tj ET"
    objetos[3] = f"<< /Length {len(t)} >>\nstream\n{t}\nendstream"
    d, sitios = b"%PDF-1.4\n", []
    for i, o in enumerate(objetos, 1):
        sitios.append(len(d))
        d += f"{i} 0 obj\n{o}\nendobj\n".encode()
    x = len(d)
    d += f"xref\n0 6\n0000000000 65535 f \n{''.join(f'{n:010d} 00000 n ' + chr(10) for n in sitios)}trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n{x}\n%%EOF\n".encode()
    open("/tmp/prueba.pdf", "wb").write(d)
    with wave.open("/tmp/prueba.wav", "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(8000)
        w.writeframes(bytes(2 * 8000 * 60))
    adb("shell", "appops", "set", P, "MANAGE_EXTERNAL_STORAGE", "allow")
    for nombre, tipo in (("prueba.pdf", "application/pdf"), ("prueba.wav", "audio/wav")):
        adb("shell", "am", "force-stop", P)
        adb("push", "/tmp/" + nombre, "/sdcard/Download/" + nombre)
        adb("logcat", "-c")
        print(adb("shell", "am", "start", "-W", "-a", "android.intent.action.VIEW", "-d", "file:///sdcard/Download/" + nombre, "-t", tipo, "-n", P + "/.Actividad"))
        time.sleep(10)
        registro = adb("logcat", "-d")
        print("\n".join([l for l in registro.split("\n") if re.search(r"UnsatisfiedLink|dlopen failed|Can't load|qml|FATAL|Fatal signal", l)][-20:]))
        ver(nombre + ": la app sigue viva", bool(adb("shell", "pidof", P).strip()) and "UnsatisfiedLink" not in registro)
        foto(nombre)
        if nombre.endswith(".pdf"):
            pulsa("Índice y páginas", 2)
            foto("paginas")
            # Subrayar con el dedo: pulsación larga y arrastrar.
            adb("shell", "rm", "-f", "/sdcard/Download/prueba.pdf.notas.md")
            pulsa("Índice y páginas", 1)
            adb("shell", "input", "draganddrop", "200", "600", "700", "600", "1500")
            time.sleep(1)
            foto("seleccion")
            pulsa("Categoría 2", 2)
            foto("subrayado")
            t = adb("shell", "cat", "/sdcard/Download/prueba.pdf.notas.md")
            print(t)
            ver("subrayar un PDF con el dedo", "“Prueba de PDF”" in t and "\U0001F7E2" in t)
        else:
            adb("shell", "rm", "-f", "/sdcard/Download/prueba.wav.notas.md")
            toca(416, 2265, 1) # en pausa: mientras avanza no se pueden leer los botones
            pulsa("Velocidad", 1)
            foto("velocidad") # 1,1×
            pulsa("Velocidad", 1, largo=True)
            foto("velocidades")
            adb("shell", "input", "keyevent", "KEYCODE_BACK")
            time.sleep(1)
            pulsa("Anotar este momento", 2)
            # Con las teclas de la pantalla, una a una: «input text» las mete de golpe y el teclado las desordena.
            ime = adb("shell", "settings", "get", "secure", "default_input_method").strip()
            k = Teclado(ime.split("/")[0])
            k.mira("letras")
            k.escribe("titulo de prueba")
            pulsa("Tu nota", 1)
            k.escribe("nota algo larga")
            foto("anotar")
            pulsa("Guardar", 2)
            t = adb("shell", "cat", "/sdcard/Download/prueba.wav.notas.md")
            print(ime, t)
            ver("anotar un audio, con título y nota", "**titulo de prueba**" in t.lower() and "nota algo larga" in t.lower() and "#t=" in t)
            pulsa("Ver sus anotaciones", 3)
            foto("anotaciones")
    adb("shell", "am", "force-stop", P)


# Lo que llega de otra aplicación, y anotar un texto.
def desde_otras():
    for tipo in ("application/pdf", "audio/mpeg", "text/markdown"):
        r = adb("shell", "cmd", "package", "query-activities", "--brief", "-a", "android.intent.action.VIEW", "-t", tipo, "-d", "content://otra/archivo")
        ver("sale en «Abrir con» para " + tipo, P in r)
    def abrir(uri, tipo):
        adb("shell", "am", "force-stop", P)
        print(adb("shell", "am", "start", "-W", "-a", "android.intent.action.VIEW", "-d", uri, "-t", tipo, "-n", P + "/.Actividad"))
        time.sleep(9)
    def subraya():
        adb("shell", "input", "draganddrop", "200", "600", "700", "600", "1500")
        time.sleep(1)
        pulsa("Categoría 3", 2)
    # Del dispositivo: las notas, al lado.
    adb("push", "/tmp/prueba.pdf", "/sdcard/Download/local.pdf")
    adb("shell", "rm", "-f", "/sdcard/Download/local.pdf.notas.md")
    abrir("content://com.android.externalstorage.documents/document/primary%3ADownload%2Flocal.pdf", "application/pdf")
    subraya()
    ver("un PDF del dispositivo: notas al lado", "Prueba de PDF" in adb("shell", "cat", "/sdcard/Download/local.pdf.notas.md"))
    # De un sitio que no dice dónde está: una copia, y las notas dentro del programa.
    adb("push", "/tmp/prueba.pdf", "/sdcard/Download/nube.pdf")
    adb("shell", "content", "call", "--uri", "content://media", "--method", "scan_volume", "--arg", "external_primary")
    time.sleep(3)
    r = adb("shell", "content query --uri content://media/external/file --projection _id --where \"_display_name='nube.pdf'\"")
    print(r)
    n = re.search(r"_id=(\d+)", r)
    if n:
        adb("logcat", "-c")
        abrir("content://media/external/file/" + n[1], "application/pdf")
        foto("nube")
        subraya()
        pulsa("Ver sus anotaciones", 2)
        foto("nube-panel")
        dice = [t or d for p, _, t, d, _ in nodos() if p == P]
        ver("un PDF de la nube: notas dentro del programa", any("Guardarlas en otro sitio" in x for x in dice) and "Prueba" not in adb("shell", "cat", "/sdcard/Download/nube.pdf.notas.md"))
        abrir("content://media/external/file/" + n[1], "application/pdf")
        foto("nube-otra-vez")
        pulsa("Ver sus anotaciones", 2)
        ver("al volver a abrirlo siguen ahí", any("Guardarlas en otro sitio" in (t or d) for p, _, t, d, _ in nodos() if p == P))
    else:
        ver("el simulador da una dirección", False)
    # Un texto.
    abre("# Prueba\n\nUna línea de texto\n")
    adb("shell", "rm", "-f", ARCHIVO + ".notas.md")
    pulsa("Menú de la nota", 1)
    pulsa("Anotar", 2)
    foto("texto-anotar")
    pulsa("Guardar", 2)
    t = adb("shell", "cat", ARCHIVO + ".notas.md")
    print(t)
    ver("anotar un texto", "tipo: texto" in t and "#L" in t)
    adb("shell", "am", "force-stop", P)


# Importar las notas de otro archivo con el selector de Android, y repasarlas con el dedo.
def importar_y_repasar():
    notas = "/sdcard/Download/repaso.pdf.notas.md"
    open("/tmp/trae.notas.md", "w").write("---\ndocnotas: 1\ntipo: pdf\nfuente: \"repaso.pdf\"\n---\n\n- [p. 1](<repaso.pdf#page=1>) \U0001F534 **Pregunta uno** “Una cita.” <!-- id:zz11 repaso:repetir -->\n    La respuesta.\n")
    adb("shell", "am", "force-stop", P)
    adb("shell", "rm", "-f", notas)
    adb("push", "/tmp/prueba.pdf", "/sdcard/Download/repaso.pdf")
    adb("push", "/tmp/trae.notas.md", "/sdcard/Download/trae.notas.md")
    adb("shell", "content", "call", "--uri", "content://media", "--method", "scan_volume", "--arg", "external_primary")
    adb("shell", "am", "start", "-W", "-a", "android.intent.action.VIEW", "-d", "file:///sdcard/Download/repaso.pdf", "-t", "application/pdf", "-n", P + "/.Actividad")
    time.sleep(9)
    pulsa("Ver sus anotaciones", 2)
    pulsa("Repasar e importar", 1)
    foto("menu-importar")
    pulsa("Importar notas", 4)
    foto("selector")
    def elige():
        for p, _, t, d, b in nodos():
            if p != P and t.startswith("trae.notas") and len(b) == 4:
                toca((b[0] + b[2]) / 2, (b[1] + b[3]) / 2, 3)
                return True
        return False
    hecho = elige()
    if not hecho: # «Recientes» no lo enseña: por la carpeta de descargas
        for que in ("Show roots", "Downloads"):
            for p, _, t, d, b in nodos():
                if p != P and que in (t, d) and len(b) == 4:
                    toca((b[0] + b[2]) / 2, (b[1] + b[3]) / 2, 2)
                    break
        foto("selector-descargas")
        hecho = elige()
    ver("el selector enseña el archivo", hecho)
    foto("importar")
    pulsa("Importar", 3)
    t = adb("shell", "cat", notas)
    print(t)
    ver("importar notas", "Pregunta uno" in t and "La respuesta." in t and "repaso:repetir" in t)
    foto("importadas")
    pulsa("Repasar e importar", 1)
    pulsa("Repasar las de repetir", 2)
    foto("repaso")
    pulsa("Ver la respuesta", 1)
    foto("repaso-vista")
    pulsa("Aprendida", 2)
    foto("repaso-fin")
    t = adb("shell", "cat", notas)
    print(t)
    ver("repasar", "repaso:aprendida" in t)
    adb("shell", "am", "force-stop", P)


# El menú de la pestaña, junto a ella; los números de línea; y varios cursores con el teclado de la pantalla.
def pestanas_y_cursores():
    abre("hola uno\nhola dos\nhola tres\n")
    foto("numeros")
    pulsa("prueba", 1, largo=True)
    foto("menu-pestana")
    alto = [b[1] for p, _, t, d, b in nodos() if p == P and (d or t) == "Cerrar" and len(b) == 4]
    ver("el menú de la pestaña sale a su lado", bool(alto) and min(alto) < 450)
    adb("shell", "input", "keyevent", "KEYCODE_BACK")
    time.sleep(1)
    adb("shell", "input", "tap", "260", str(int(linea(0)) - 110))
    time.sleep(2)
    foto("toque")
    adb("shell", "input", "keycombination", "113", "57", "20") # Ctrl+Alt+abajo
    time.sleep(1)
    adb("shell", "input", "keycombination", "113", "57", "20")
    time.sleep(2)
    foto("tres-cursores")
    k = Teclado(adb("shell", "settings", "get", "secure", "default_input_method").split("/")[0].strip())
    k.mira("letras")
    k.escribe("casa y perro")
    foto("tres-escritos")
    t = guardado()
    print(t)
    ver("varios cursores con el teclado de la pantalla", t.lower().count("casa y perro") == 3 and len(t) == 29 + 3 * 12)
    adb("shell", "am", "force-stop", P)


def pulsa(nombre, espera, largo=False):
    """Toca de verdad el botón que se llama así."""
    for p, _, t, d, b in nodos():
        if p == P and (d or t).startswith(nombre) and len(b) == 4:
            x, y = (b[0] + b[2]) // 2, (b[1] + b[3]) // 2
            if largo:
                adb("shell", "input", "swipe", *map(str, (x, y, x, y, 1200)))
            else:
                adb("shell", "input", "tap", str(x), str(y))
            time.sleep(espera)
            return True
    ver("está el botón «" + nombre + "»", False)
    print([(t, d) for p, _, t, d, _ in nodos() if p == P and (t or d)][:40])
    return False


adb("install", "-r", "app.apk", falla=True)
arranque()
pdf_y_audio()
desde_otras()
importar_y_repasar()
pestanas_y_cursores()
if "corta" in sys.argv:
    print("MAL:", mal)
    sys.exit(1 if mal else 0)
adb("install", "-r", "teclado.apk", falla=True)
# El simulador dice tener teclado físico, y Leantype entonces esconde el suyo: fuera ese aparato.
adb("root")
time.sleep(3)
adb("wait-for-device")
for trozo in re.split(r"add device \d+: ", adb("shell", "getevent", "-pl"))[1:]:
    if "KEY_Q" in trozo:
        print("fuera", trozo.split("\n")[0:2], adb("shell", "rm", trozo.split("\n")[0].strip()))
adb("shell", "stop; sleep 2; setprop sys.boot_completed 0; start")
for _ in range(60):
    time.sleep(3)
    if adb("shell", "getprop", "sys.boot_completed").strip() == "1":
        break
time.sleep(10)
adb("unroot")
time.sleep(3)
adb("wait-for-device")
adb("shell", "appops", "set", P, "MANAGE_EXTERNAL_STORAGE", "allow")
print("config", re.findall(r"\S*keys\S*|\S*qwerty\S*", adb("shell", "am", "get-config")))
adb("shell", "input", "keyevent", "82")
adb("shell", "settings", "put", "secure", "show_ime_with_hard_keyboard", "1")
adb("shell", "settings", "put", "global", "hide_error_dialogs", "1")  # los avisos del propio simulador
time.sleep(20)
adb("shell", "am", "broadcast", "-a", "android.intent.action.CLOSE_SYSTEM_DIALOGS")
imes = adb("shell", "ime", "list", "-a", "-s").split()
print(imes)
adb("logcat", "-c")
for i in sorted(imes, key=lambda x: "leantype" not in x):
    if "leantype" in i:
        prueba("lean", i)
    elif "inputmethod.latin" in i:
        prueba("gboard", i)
print(adb("logcat", "-d", "-b", "crash")[-3000:])
print("\n".join([l for l in adb("logcat", "-d").split("\n") if re.search(r"libdoctext|Input method out of sync|qml|FATAL", l)][-30:]))
print("MAL:", mal)
sys.exit(1 if mal else 0)
