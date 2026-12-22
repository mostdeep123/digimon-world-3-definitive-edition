package com.al4xdev.dw2003;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.View;
import android.widget.ProgressBar;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;
import java.util.ArrayList;
import java.util.List;

public class Dw3Activity extends SDLActivity {
    private static final int REQ_PICK_DISC = 9001;
    private static final int REQ_EXPORT_FILE = 9002;
    private static final int REQ_IMPORT_CARD = 9003;

    private static native void nativeSetFilesDir(String dir);
    private static native void nativeOnDiscPicked(boolean ok);
    private static native void nativeOnExportDone(boolean ok);
    private static native void nativeOnMemoryCardPicked(String path, boolean ok);
    private String pendingExportPath;
    private boolean pendingExportIsTemp;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    private File resolveAppDataDir() {
        File ext = getExternalFilesDir(null);
        if (ext != null) return ext;
        return getFilesDir();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        File dir = resolveAppDataDir();
        if (dir != null) {
            dir.mkdirs();
            new File(dir, "game").mkdirs();
            new File(dir, "logs").mkdirs();
            try {
                nativeSetFilesDir(dir.getAbsolutePath());
            } catch (Throwable ignored) {}
        }
        enableImmersiveMode();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) enableImmersiveMode();
    }

    private void enableImmersiveMode() {
        try {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        } catch (Throwable ignored) {}
    }

    /* One HTTP request for launcher/cloud.c (android_http_request in android/android_entry.c): Android has no curl
     * to exec, and this uses the system's CA store. headers holds "Name: value" lines. Returns the response body for
     * any status (the status in statusOut[0], the headers as "Name: value\n" lines in headersOut[0]), or null when
     * no response arrived. Called on the SDL thread, never the UI thread, so blocking here is fine. */
    public static byte[] httpRequest(String method, String url, String headers, byte[] body, int[] statusOut,
                                     String[] headersOut) {
        java.net.HttpURLConnection conn = null;
        try {
            conn = (java.net.HttpURLConnection) new java.net.URL(url).openConnection();
            conn.setConnectTimeout(4000);
            conn.setReadTimeout(12000);
            conn.setUseCaches(false);
            conn.setRequestMethod(method);
            for (String line : headers.split("\n")) {
                int colon = line.indexOf(':');
                if (colon > 0) conn.setRequestProperty(line.substring(0, colon).trim(), line.substring(colon + 1).trim());
            }
            if (body != null) {
                conn.setDoOutput(true);
                conn.setFixedLengthStreamingMode(body.length);
                try (java.io.OutputStream os = conn.getOutputStream()) {
                    os.write(body);
                }
            }
            int status = conn.getResponseCode();
            InputStream in = status >= 400 ? conn.getErrorStream() : conn.getInputStream();
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            if (in != null) {
                try (InputStream is = in) {
                    byte[] buf = new byte[16384];
                    int n;
                    while ((n = is.read(buf)) > 0) out.write(buf, 0, n);
                }
            }
            StringBuilder hb = new StringBuilder();
            for (java.util.Map.Entry<String, List<String>> e : conn.getHeaderFields().entrySet()) {
                if (e.getKey() == null) continue; // the status line
                for (String v : e.getValue()) hb.append(e.getKey()).append(": ").append(v).append('\n');
            }
            statusOut[0] = status;
            headersOut[0] = hb.toString();
            return out.toByteArray();
        } catch (Throwable t) {
            return null;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    public void pickDiscFiles() {
        runOnUiThread(() -> {
            try {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                startActivityForResult(Intent.createChooser(i, "Select Digimon World 3 (.cue / .bin)"), REQ_PICK_DISC);
            } catch (Throwable t) {
                nativeOnDiscPicked(false);
            }
        });
    }

    public void pickMemoryCard() {
        runOnUiThread(() -> {
            try {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("*/*");
                i.putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"application/octet-stream", "application/zip", "application/x-zip-compressed"});
                startActivityForResult(Intent.createChooser(i, "Select a PS1 memory card (.mcd) or save ZIP"), REQ_IMPORT_CARD);
            } catch (Throwable t) {
                nativeOnMemoryCardPicked("", false);
            }
        });
    }

    public void exportFile(String sourcePath, String fileName, String mimeType) {
        runOnUiThread(() -> beginExportPicker(sourcePath, fileName, mimeType, false));
    }

    public void exportSave(String cardPath, String jsonPath, String fileName) {
        runOnUiThread(() -> {
            new Thread(() -> {
                File archive = new File(getCacheDir(), "dw3-memory-card-export.zip");
                boolean ok = false;
                try (ZipOutputStream zip = new ZipOutputStream(new FileOutputStream(archive))) {
                    addZipEntry(zip, new File(cardPath), "card1.mcd");
                    File json = jsonPath == null || jsonPath.isEmpty() ? null : new File(jsonPath);
                    if (json != null && json.isFile()) {
                        addZipEntry(zip, json, "card1.def.json");
                    }
                    zip.finish();
                    ok = true;
                } catch (Throwable ignored) {}

                final boolean prepared = ok;
                runOnUiThread(() -> {
                    if (!prepared) {
                        nativeOnExportDone(false);
                        return;
                    }
                    beginExportPicker(archive.getAbsolutePath(), fileName,
                        "application/zip", true);
                });
            }).start();
        });
    }

    public void exportLogs(String gameLogPath) {
        runOnUiThread(() -> {
            new Thread(() -> {
                File diagnostic = new File(getCacheDir(), "dw3-diagnostic-logs.txt");
                try (FileOutputStream out = new FileOutputStream(diagnostic)) {
                    writeLogSection(out, "ANDROID LOGCAT (most recent 4000 lines)");
                    Process process = new ProcessBuilder("/system/bin/logcat", "-d", "-v", "threadtime", "-t", "4000")
                        .redirectErrorStream(true).start();
                    try (InputStream in = process.getInputStream()) {
                        byte[] buffer = new byte[32768];
                        int n;
                        while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
                    }
                    int exitCode = process.waitFor();
                    if (exitCode != 0) {
                        out.write(("\nlogcat exited with status " + exitCode + "\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
                    }
                    File gameLog = gameLogPath == null || gameLogPath.isEmpty() ? null : new File(gameLogPath);
                    if (gameLog != null && gameLog.isFile()) {
                        out.write("\n\n===== GAME LOG =====\n".getBytes(java.nio.charset.StandardCharsets.UTF_8));
                        try (InputStream in = new FileInputStream(gameLog)) {
                            byte[] buffer = new byte[32768];
                            int n;
                            while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
                        }
                    }
                } catch (Throwable t) {
                    try (FileOutputStream out = new FileOutputStream(diagnostic)) {
                        out.write(("Could not collect Android logcat: " + t + "\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
                    } catch (Throwable ignored) {}
                }
                runOnUiThread(() -> beginExportPicker(diagnostic.getAbsolutePath(), "dw3-android-logs.txt", "text/plain", true));
            }).start();
        });
    }

    private void writeLogSection(OutputStream out, String title) throws java.io.IOException {
        out.write(("===== " + title + " =====\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
    }

    private void addZipEntry(ZipOutputStream zip, File source, String entryName)
            throws java.io.IOException {
        if (!source.isFile()) throw new java.io.IOException("Missing " + entryName);
        zip.putNextEntry(new ZipEntry(entryName));
        try (InputStream in = new FileInputStream(source)) {
            byte[] buffer = new byte[32768];
            int n;
            while ((n = in.read(buffer)) != -1) zip.write(buffer, 0, n);
        }
        zip.closeEntry();
    }

    private void beginExportPicker(String sourcePath, String fileName,
                                   String mimeType, boolean isTemp) {
        try {
            File source = new File(sourcePath);
            if (!source.isFile()) {
                nativeOnExportDone(false);
                return;
            }
            pendingExportPath = sourcePath;
            pendingExportIsTemp = isTemp;

            Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType(mimeType);
            intent.putExtra(Intent.EXTRA_TITLE, fileName);
            startActivityForResult(intent, REQ_EXPORT_FILE);
        } catch (Throwable t) {
            pendingExportPath = null;
            pendingExportIsTemp = false;
            nativeOnExportDone(false);
        }
    }

    private void exportResult(Uri destination, String sourcePath, boolean isTemp) {
        new Thread(() -> {
            boolean success = false;
            try (InputStream in = new FileInputStream(sourcePath);
                 OutputStream out = getContentResolver().openOutputStream(destination, "w")) {
                if (out != null) {
                    byte[] buffer = new byte[65536];
                    int n;
                    while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
                    out.flush();
                    success = true;
                }
            } catch (Throwable ignored) {}

            if (isTemp) {
                try { new File(sourcePath).delete(); } catch (Throwable ignored) {}
            }

            final boolean result = success;
            runOnUiThread(() -> {
                android.widget.Toast.makeText(this,
                    result ? "Export completed" : "Export failed",
                    android.widget.Toast.LENGTH_LONG).show();
                nativeOnExportDone(result);
            });
        }).start();
    }

    private long querySize(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[]{OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.SIZE);
                if (idx >= 0 && !c.isNull(idx)) return c.getLong(idx);
            }
        } catch (Throwable ignored) {}
        return -1;
    }

    private String queryDisplayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) return c.getString(idx);
            }
        } catch (Throwable ignored) {}
        String last = uri.getLastPathSegment();
        if (last == null) return "disc.bin";
        int slash = last.lastIndexOf('/');
        return slash >= 0 ? last.substring(slash + 1) : last;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);

        if (requestCode == REQ_EXPORT_FILE) {
            String source = pendingExportPath;
            boolean isTemp = pendingExportIsTemp;
            pendingExportPath = null;
            pendingExportIsTemp = false;

            if (resultCode != Activity.RESULT_OK || data == null ||
                data.getData() == null || source == null) {
                if (isTemp && source != null) {
                    try { new File(source).delete(); } catch (Throwable ignored) {}
                }
                nativeOnExportDone(false);
                return;
            }
            exportResult(data.getData(), source, isTemp);
            return;
        }

        if (requestCode == REQ_IMPORT_CARD) {
            if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null) {
                nativeOnMemoryCardPicked("", false);
                return;
            }
            final Uri uri = data.getData();
            final String displayName = queryDisplayName(uri);
            final ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
            bar.setIndeterminate(true);
            bar.setMax(1000);
            bar.setPadding(48, 32, 48, 32);
            final AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("Reading the save file")
                .setView(bar)
                .setCancelable(false)
                .create();
            dialog.show();
            new Thread(() -> {
                File copied = null;
                boolean ok = false;
                String lowerName = displayName.toLowerCase(java.util.Locale.ROOT);
                boolean zip = lowerName.endsWith(".zip");
                File target = new File(getCacheDir(), zip ? "dw3-import.zip" : "dw3-import.mcd");
                File part = new File(target.getAbsolutePath() + ".part");
                long total = 0;
                try (InputStream in = getContentResolver().openInputStream(uri);
                     FileOutputStream out = new FileOutputStream(part)) {
                    if (in != null) {
                        byte[] buf = new byte[32768];
                        int n;
                        while ((n = in.read(buf)) != -1) {
                            total += n;
                            if (total > 64L * 1024 * 1024) throw new java.io.IOException("Save archive is too large");
                            out.write(buf, 0, n);
                        }
                        out.flush();
                        ok = true;
                    }
                } catch (Throwable ignored) { ok = false; }
                if (ok && part.renameTo(target)) copied = target;
                else { ok = false; part.delete(); }
                final String path = copied == null ? "" : copied.getAbsolutePath();
                final boolean result = ok;
                runOnUiThread(() -> {
                    dialog.dismiss();
                    nativeOnMemoryCardPicked(path, result);
                });
            }).start();
            return;
        }

        if (requestCode != REQ_PICK_DISC) return;

        if (resultCode != Activity.RESULT_OK || data == null) {
            nativeOnDiscPicked(false);
            return;
        }

        final List<Uri> uris = new ArrayList<>();
        ClipData clip = data.getClipData();
        if (clip != null) {
            for (int i = 0; i < clip.getItemCount(); i++) {
                Uri u = clip.getItemAt(i).getUri();
                if (u != null) uris.add(u);
            }
        } else if (data.getData() != null) {
            uris.add(data.getData());
        }

        if (uris.isEmpty()) {
            nativeOnDiscPicked(false);
            return;
        }

        // The copy of a ~660 MB image takes from seconds to a minute; the launcher cannot draw while it waits, so the
        // progress is a dialog of the activity's own.
        long total = 0;
        for (Uri u : uris) {
            long n = querySize(u);
            if (n > 0) total += n;
        }
        final long totalBytes = total;
        final ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setIndeterminate(totalBytes <= 0);
        bar.setMax(1000);
        bar.setPadding(48, 32, 48, 32);
        final AlertDialog dialog = new AlertDialog.Builder(this)
            .setTitle("Copying the disc image")
            .setView(bar)
            .setCancelable(false)
            .create();
        dialog.show();

        new Thread(() -> {
            boolean anyCopied = false;
            File gameDir = new File(resolveAppDataDir(), "game");
            gameDir.mkdirs();
            byte[] buf = new byte[1 << 20];
            long done = 0;
            int shown = -1;
            for (Uri u : uris) {
                String name = queryDisplayName(u).replaceAll("[/\\\\]", "_");
                File out = new File(gameDir, name);
                // Into a .part first: a copy cut short (no space, the file vanished) must not leave a truncated image
                // where the launcher looks for the disc.
                File part = new File(gameDir, name + ".part");
                boolean ok = false;
                try (InputStream in = getContentResolver().openInputStream(u);
                     FileOutputStream fos = new FileOutputStream(part)) {
                    if (in == null) continue;
                    int r;
                    while ((r = in.read(buf)) > 0) {
                        fos.write(buf, 0, r);
                        done += r;
                        int p = totalBytes > 0 ? (int)(done * 1000 / totalBytes) : 0;
                        if (p != shown) {
                            shown = p;
                            final int pp = p;
                            runOnUiThread(() -> bar.setProgress(pp));
                        }
                    }
                    ok = true;
                } catch (Throwable ignored) {}
                // A re-import replaces the image: rename does not overwrite on every storage, so the old one goes
                // first.
                if (ok && (!out.exists() || out.delete()) && part.renameTo(out)) {
                    anyCopied = true;
                } else {
                    part.delete();
                }
            }
            final boolean copied = anyCopied;
            runOnUiThread(() -> {
                try { dialog.dismiss(); } catch (Throwable ignored) {}
                // Without a word the launcher's own file browser opens next, which reads as the picker not working.
                if (!copied) {
                    android.widget.Toast.makeText(this, "Could not copy the disc image into the app",
                        android.widget.Toast.LENGTH_LONG).show();
                }
            });
            nativeOnDiscPicked(anyCopied);
        }).start();
    }
}
