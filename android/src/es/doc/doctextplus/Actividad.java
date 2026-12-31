package es.doc.doctextplus;

import android.Manifest;
import android.app.Activity;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.provider.Settings;

import org.json.JSONArray;
import org.json.JSONObject;
import org.qtproject.qt.android.bindings.QtActivity;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayDeque;

// Lo que solo se puede hacer desde Java: recibir archivos de otras apps, los selectores y los permisos.
// Lo que pasa se deja en una cola que recoge el programa (src/externos.cpp).
public class Actividad extends QtActivity {
    private static final int ABRIR = 7101, CARPETA = 7102, GUARDAR = 7103, PERMISO = 7104, ADJUNTAR = 7105, EXPORTAR = 7106;
    private static final int LIMITE = 16 * 1024 * 1024;
    private static final String DOCFILES = "es.doc.docfilesplus";

    private static Actividad yo;
    private static final ArrayDeque<String> cola = new ArrayDeque<>();
    private static volatile String fallo = "";
    private boolean esperandoPermiso = false;

    public static native void avisar(); // hay algo en la cola

    private static void apuntar(JSONObject o) {
        synchronized (cola) { cola.add(o.toString()); }
        try { avisar(); } catch (UnsatisfiedLinkError e) { /* aún está arrancando: lo recogerá luego */ }
    }

    public static String tomar() {
        synchronized (cola) { return cola.isEmpty() ? "" : cola.poll(); }
    }

    public static String fallo() { return fallo; }

    @Override
    public void onCreate(Bundle estado) {
        yo = this;
        super.onCreate(estado);
        if (estado == null) recibir(getIntent());
    }

    @Override
    protected void onDestroy() {
        if (yo == this) yo = null;
        super.onDestroy();
    }

    @Override
    protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        setIntent(i);
        recibir(i);
    }

    // «Abrir con» o «Compartir» desde otra app.
    private void recibir(Intent i) {
        if (i == null || (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) return;
        String a = i.getAction();
        Uri u = null;
        if (Intent.ACTION_VIEW.equals(a) || Intent.ACTION_EDIT.equals(a)) u = i.getData();
        else if (Intent.ACTION_SEND.equals(a)) {
            u = i.getParcelableExtra(Intent.EXTRA_STREAM);
            CharSequence t = i.getCharSequenceExtra(Intent.EXTRA_TEXT), titulo = i.getCharSequenceExtra(Intent.EXTRA_SUBJECT);
            if (u == null && t != null && t.length() > 0) { // texto suelto o la dirección de una página
                try { apuntar(new JSONObject().put("tipo", "texto").put("titulo", titulo == null ? "" : titulo.toString()).put("texto", t.toString())); } catch (Exception e) { /* JSON: no pasa */ }
                return;
            }
        }
        else return;
        abierto(u, i.getFlags());
    }

    private void abierto(Uri u, int permisos) {
        try {
            JSONObject o = new JSONObject().put("tipo", "abrir");
            if (u == null) { apuntar(o.put("error", "Lo que se ha compartido no trae ni un archivo ni texto.")); return; }
            if ("file".equals(u.getScheme())) { apuntar(o.put("ruta", u.getPath())); return; }
            boolean escribe = conservar(u) || (permisos & Intent.FLAG_GRANT_WRITE_URI_PERMISSION) != 0
                    || checkCallingOrSelfUriPermission(u, Intent.FLAG_GRANT_WRITE_URI_PERMISSION) == PackageManager.PERMISSION_GRANTED;
            apuntar(o.put("ruta", u.toString()).put("nombre", nombreDe(u)).put("escribe", escribe));
        } catch (Exception e) { /* JSON: no pasa */ }
    }

    // Guarda el permiso para otro día, si quien da el archivo lo ofrece. Verdadero si también deja escribir.
    private boolean conservar(Uri u) {
        try {
            getContentResolver().takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            return true;
        } catch (SecurityException e) {
            try { getContentResolver().takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION); } catch (SecurityException x) { /* dura lo que la app abierta */ }
            return false;
        }
    }

    private String nombreDe(Uri u) {
        String n = null;
        try (Cursor c = getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) n = c.getString(0);
        } catch (Exception e) { /* hay gestores que no lo dicen */ }
        if (n == null) n = u.getLastPathSegment();
        if (n == null) n = "Sin nombre.txt";
        return n.substring(n.lastIndexOf('/') + 1);
    }

    @Override
    protected void onActivityResult(int pedido, int resultado, Intent datos) {
        super.onActivityResult(pedido, resultado, datos);
        Uri u = resultado == RESULT_OK && datos != null ? datos.getData() : null;
        try {
            if (pedido == ABRIR && u != null) {
                abierto(u, datos.getFlags());
            } else if (pedido == CARPETA && u != null) {
                JSONObject o = new JSONObject().put("tipo", "carpeta");
                File f = rutaDeArbol(u);
                if (f == null) o.put("error", "Elige una carpeta del propio dispositivo o de la tarjeta SD, no de OneDrive ni de otra nube.");
                else o.put("ruta", f.getAbsolutePath());
                apuntar(o);
            } else if (pedido == ADJUNTAR && resultado == RESULT_OK && datos != null) {
                JSONArray rutas = new JSONArray();
                ClipData varios = datos.getClipData();
                if (varios != null)
                    for (int i = 0; i < varios.getItemCount(); i++) {
                        Uri v = varios.getItemAt(i).getUri();
                        if (v != null) rutas.put(new JSONObject().put("ruta", v.toString()).put("nombre", nombreDe(v)));
                    }
                else if (u != null) rutas.put(new JSONObject().put("ruta", u.toString()).put("nombre", nombreDe(u)));
                apuntar(new JSONObject().put("tipo", "adjuntos").put("rutas", rutas));
            } else if (pedido == GUARDAR) {
                if (u == null) { copiaPorGuardar().delete(); return; }
                final boolean escribe = conservar(u);
                new Thread(() -> terminarGuardado(u, escribe, "guardada")).start(); // una nube puede tardar
            } else if (pedido == EXPORTAR) {
                if (u == null) { copiaPorGuardar().delete(); return; }
                new Thread(() -> terminarGuardado(u, false, "exportada")).start();
            }
        } catch (Exception e) { /* JSON: no pasa */ }
    }

    // Lo que se va a guardar espera en un archivo: Android puede cerrar la app mientras se elige dónde.
    private File copiaPorGuardar() { return new File(getFilesDir(), "guardar-como.tmp"); }

    private void terminarGuardado(Uri u, boolean escribe, String tipo) {
        try {
            JSONObject o = new JSONObject().put("tipo", tipo);
            File f = copiaPorGuardar();
            byte[] d = null;
            if (f.exists()) {
                d = new byte[(int) f.length()];
                try (java.io.DataInputStream i = new java.io.DataInputStream(new java.io.FileInputStream(f))) { i.readFully(d); }
                catch (IOException e) { d = null; }
            }
            if (d == null) {
                // Mejor sin archivo que con uno vacío.
                try { DocumentsContract.deleteDocument(getContentResolver(), u); } catch (Exception e) { /* no se deja */ }
                o.put("error", "No se ha podido guardar. Vuelve a intentarlo.");
            } else if (escribirEn(u, d)) {
                o.put("ruta", u.toString()).put("nombre", nombreDe(u)).put("escribe", escribe);
                f.delete();
            } else o.put("error", "No se ha podido guardar en ese sitio.");
            apuntar(o);
        } catch (Exception e) { /* JSON: no pasa */ }
    }

    private static File rutaDeArbol(Uri u) {
        if (!"com.android.externalstorage.documents".equals(u.getAuthority())) return null;
        String id = DocumentsContract.getTreeDocumentId(u);
        int dos = id.indexOf(':');
        if (dos < 0) return null;
        String disco = id.substring(0, dos), resto = id.substring(dos + 1);
        File base = "primary".equalsIgnoreCase(disco) ? Environment.getExternalStorageDirectory() : new File("/storage/" + disco);
        return resto.isEmpty() ? base : new File(base, resto);
    }

    // ---------- Lo que llama el programa ----------

    public static byte[] leer(String uri) {
        fallo = "";
        Activity a = yo;
        if (a == null) return null;
        try (InputStream i = a.getContentResolver().openInputStream(Uri.parse(uri))) {
            if (i == null) throw new IOException("no se puede leer");
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[32768];
            int n;
            while ((n = i.read(b)) > 0) {
                o.write(b, 0, n);
                if (o.size() > LIMITE) throw new IOException("es demasiado grande");
            }
            return o.toByteArray();
        } catch (Exception e) {
            fallo = String.valueOf(e.getMessage());
            return null;
        }
    }

    // Si queda permiso para escribir, aunque la app se haya cerrado desde que se abrió el archivo.
    public static boolean deja(String uri) {
        Activity a = yo;
        return a != null && a.checkCallingOrSelfUriPermission(Uri.parse(uri), Intent.FLAG_GRANT_WRITE_URI_PERMISSION) == PackageManager.PERMISSION_GRANTED;
    }

    public static boolean escribir(String uri, byte[] datos) {
        fallo = "";
        Actividad a = yo;
        if (a == null) { fallo = "la app se está cerrando"; return false; }
        return a.escribirEn(Uri.parse(uri), datos);
    }

    private boolean escribirEn(Uri u, byte[] datos) {
        ContentResolver cr = getContentResolver();
        OutputStream o = null;
        try {
            // «wt» vacía antes el archivo. Quien no lo admita, con «rwt»; con «w» a secas podría quedar el final de lo viejo.
            try { o = cr.openOutputStream(u, "wt"); } catch (SecurityException e) { throw e; } catch (Exception e) { /* se prueba el otro */ }
            if (o == null) o = cr.openOutputStream(u, "rwt");
            if (o == null) throw new IOException("no deja escribir");
            o.write(datos);
            o.flush();
            o.close();
            o = null;
            return true;
        } catch (Exception e) {
            fallo = String.valueOf(e.getMessage());
            return false;
        } finally {
            if (o != null) try { o.close(); } catch (IOException e) { /* ya ha fallado */ }
        }
    }

    // Copia un archivo de otra app a uno nuevo del dispositivo.
    public static boolean copiar(String uri, String hasta) {
        fallo = "";
        Activity a = yo;
        if (a == null) { fallo = "la app se está cerrando"; return false; }
        File f = new File(hasta);
        try {
            if (!f.createNewFile()) { fallo = "ya existe"; return false; }
        } catch (Exception e) { fallo = String.valueOf(e.getMessage()); return false; }
        try (InputStream i = a.getContentResolver().openInputStream(Uri.parse(uri)); OutputStream o = new FileOutputStream(f)) {
            if (i == null) throw new IOException("no se puede leer");
            byte[] b = new byte[65536];
            int n;
            while ((n = i.read(b)) > 0) o.write(b, 0, n);
            o.flush();
            return true;
        } catch (Exception e) {
            f.delete(); // es nuestro y está a medias
            fallo = String.valueOf(e.getMessage());
            return false;
        }
    }

    private static Uri paraOtra(Activity a, File f) { return androidx.core.content.FileProvider.getUriForFile(a, "es.doc.doctextplus.archivos", f); }

    public static boolean abrirFuera(String ruta, String tipo) {
        final Actividad a = yo;
        if (a == null) return false;
        try {
            Intent i = new Intent(Intent.ACTION_VIEW).setDataAndType(paraOtra(a, new File(ruta)), tipo).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            a.startActivity(Intent.createChooser(i, null));
            return true;
        } catch (Exception e) {
            fallo = String.valueOf(e.getMessage());
            return false;
        }
    }

    private void enviar(Intent i) {
        try { startActivity(Intent.createChooser(i, null)); }
        catch (Exception e) { contar("No se ha podido abrir el panel de compartir."); }
    }

    public static void compartirTexto(String titulo, String texto) {
        final Actividad a = yo;
        if (a == null) return;
        a.runOnUiThread(() -> a.enviar(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_SUBJECT, titulo).putExtra(Intent.EXTRA_TEXT, texto)));
    }

    // La copia vive en la caché; las de otras veces se quitan.
    public static void compartirCopia(String nombre, String tipo, byte[] datos) {
        final Actividad a = yo;
        if (a == null) return;
        try {
            File c = new File(a.getCacheDir(), "compartir");
            File[] viejas = c.listFiles();
            if (viejas != null) for (File v : viejas) v.delete();
            c.mkdirs();
            File f = new File(c, nombre.replace('/', ' '));
            try (OutputStream o = new FileOutputStream(f)) { o.write(datos); }
            compartirArchivo(f.getAbsolutePath(), tipo);
        } catch (Exception e) { a.contar("No se ha podido preparar el archivo para compartirlo."); }
    }

    public static void compartirArchivo(String ruta, String tipo) {
        final Actividad a = yo;
        if (a == null) return;
        a.runOnUiThread(() -> {
            try {
                Uri u = paraOtra(a, new File(ruta));
                Intent i = new Intent(Intent.ACTION_SEND).setType(tipo).putExtra(Intent.EXTRA_STREAM, u).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                i.setClipData(ClipData.newRawUri("", u));
                a.enviar(i);
            } catch (Exception e) { a.contar("No se puede compartir ese archivo."); }
        });
    }

    public static void elegirAdjuntos() {
        final Actividad a = yo;
        if (a == null) return;
        a.runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            try { a.startActivityForResult(i, ADJUNTAR); }
            catch (Exception e) { a.contar("No se ha podido abrir el selector de archivos."); }
        });
    }

    public static boolean hayDocfiles() {
        Activity a = yo;
        return a != null && a.getPackageManager().getLaunchIntentForPackage(DOCFILES) != null;
    }

    // con: 1, el selector de Android; 2, DOCFiles+. Vacío si ha podido abrirlo.
    public static void elegirArchivo(int con) {
        final Actividad a = yo;
        if (a == null) return;
        a.runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            try {
                if (con == 2) {
                    // Si algún día DOCFiles+ ofrece su propio selector, se usa; mientras, se abre la app y de allí llega con «Abrir con».
                    Intent propio = new Intent(i).setPackage(DOCFILES);
                    if (propio.resolveActivity(a.getPackageManager()) != null) { a.startActivityForResult(propio, ABRIR); return; }
                    Intent app = a.getPackageManager().getLaunchIntentForPackage(DOCFILES);
                    if (app != null) { a.startActivity(app); return; }
                }
                a.startActivityForResult(i, ABRIR);
            } catch (Exception e) { a.contar("No se ha podido abrir el selector de archivos."); }
        });
    }

    private void contar(String que) {
        try { apuntar(new JSONObject().put("tipo", "abrir").put("error", que)); } catch (Exception e) { /* JSON: no pasa */ }
    }

    public static void elegirCarpeta() {
        final Actividad a = yo;
        if (a == null) return;
        a.runOnUiThread(() -> {
            try { a.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), CARPETA); }
            catch (Exception e) { a.contar("Este dispositivo no tiene selector de carpetas."); }
        });
    }

    public static void guardarComo(String nombre, byte[] datos) {
        final Actividad a = yo;
        if (a == null) return;
        try (OutputStream o = new FileOutputStream(a.copiaPorGuardar())) { o.write(datos); }
        catch (IOException e) { a.contar("No hay sitio para preparar el archivo."); return; }
        a.runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, nombre);
            try { a.startActivityForResult(i, GUARDAR); }
            catch (Exception e) { a.contar("No se ha podido abrir el selector de archivos."); }
        });
    }

    // Lo exportado ya está hecho en un archivo de la app: se elige dónde dejarlo.
    public static void guardarArchivo(String ruta, String nombre) {
        final Actividad a = yo;
        if (a == null) return;
        try (InputStream i = new java.io.FileInputStream(ruta); OutputStream o = new FileOutputStream(a.copiaPorGuardar())) {
            byte[] trozo = new byte[65536];
            for (int n; (n = i.read(trozo)) > 0; ) o.write(trozo, 0, n);
        } catch (IOException e) { a.contar("No hay sitio para preparar el archivo."); return; }
        a.runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, nombre);
            try { a.startActivityForResult(i, EXPORTAR); }
            catch (Exception e) { a.contar("No se ha podido abrir el selector de archivos."); }
        });
    }

    public static boolean tienePermiso() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) return Environment.isExternalStorageManager();
        Activity a = yo;
        return a != null && a.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    public static void pedirPermiso() {
        final Actividad a = yo;
        if (a == null) return;
        a.runOnUiThread(() -> {
            a.esperandoPermiso = true;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                try { a.startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + a.getPackageName()))); }
                catch (Exception e) {
                    try { a.startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)); }
                    catch (Exception x) { a.permisoVisto(); }
                }
            } else {
                a.requestPermissions(new String[]{Manifest.permission.READ_EXTERNAL_STORAGE, Manifest.permission.WRITE_EXTERNAL_STORAGE}, PERMISO);
            }
        });
    }

    private void permisoVisto() {
        if (!esperandoPermiso) return;
        esperandoPermiso = false;
        try { apuntar(new JSONObject().put("tipo", "permiso").put("vale", tienePermiso())); } catch (Exception e) { /* JSON: no pasa */ }
    }

    @Override
    public void onResume() {
        super.onResume();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) permisoVisto(); // al volver de los ajustes de Android
    }

    @Override
    public void onRequestPermissionsResult(int pedido, String[] permisos, int[] resultados) {
        super.onRequestPermissionsResult(pedido, permisos, resultados);
        if (pedido == PERMISO) permisoVisto();
    }
}
