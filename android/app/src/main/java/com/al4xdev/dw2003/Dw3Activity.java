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
import java.io.IOException;
import java.io.OutputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.SocketTimeoutException;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;
import android.util.Base64;

public class Dw3Activity extends SDLActivity {
    private static final int REQ_PICK_DISC = 9001;
    private static final int REQ_EXPORT_LOGS = 9002;
    private static final MultiplayerSocket multiplayerSocket = new MultiplayerSocket();
    private static final MultiplayerUdp multiplayerUdp = new MultiplayerUdp();
    private String pendingLogExportPath;

    private static native void nativeSetFilesDir(String dir);
    private static native void nativeOnDiscPicked(boolean ok);
    private static native void nativeOnLogsExported(boolean ok);

    public static boolean multiplayerStart(String url, String role, String resumeToken) {
        return multiplayerSocket.start(url, role, resumeToken);
    }

    public static boolean multiplayerSend(String frame) {
        return multiplayerSocket.send(frame);
    }

    public static boolean multiplayerSendMovement(String frame) {
        return multiplayerSocket.sendMovement(frame);
    }

    public static String multiplayerPoll() {
        return multiplayerSocket.poll();
    }

    public static void multiplayerStop() {
        multiplayerUdp.stop();
        multiplayerSocket.stop();
    }

    public static boolean multiplayerUdpStart(String url, String role, String token, int port) {
        return multiplayerUdp.start(url, role, token, port);
    }

    public static boolean multiplayerUdpSend(String frame) { return multiplayerUdp.send(frame); }
    public static boolean multiplayerUdpReady() { return multiplayerUdp.isReady(); }
    public static String multiplayerUdpPoll() { return multiplayerUdp.poll(); }
    public static void multiplayerUdpStop() { multiplayerUdp.stop(); }

    /* A small WebSocket bridge does all socket work off the SDL/game thread. WSS uses Android's system CA store;
     * plain WS is available for trusted prototype networks. Frames are bounded to the relay's 8 KiB limit. */
    private static final class MultiplayerSocket {
        private static final SecureRandom websocketMaskRandom = new SecureRandom();
        private volatile ArrayBlockingQueue<String> outgoing = new ArrayBlockingQueue<>(32);
        private volatile ArrayBlockingQueue<String> movementOutgoing = new ArrayBlockingQueue<>(8);
        private volatile ArrayBlockingQueue<String> incoming = new ArrayBlockingQueue<>(32);
        private final AtomicBoolean running = new AtomicBoolean(false);
        private final AtomicInteger generation = new AtomicInteger();
        private final Object connectionLock = new Object();
        private volatile Socket socket;

        boolean start(String address, String role, String resumeToken) {
            if (address == null || role == null || resumeToken == null ||
                !(role.equals("defender") || role.equals("raider")) ||
                (!resumeToken.isEmpty() && !resumeToken.matches("[0-9A-Fa-f]{64}"))) return false;
            final int connectionGeneration;
            final ArrayBlockingQueue<String> sessionOutgoing = new ArrayBlockingQueue<>(32);
            final ArrayBlockingQueue<String> sessionMovementOutgoing = new ArrayBlockingQueue<>(8);
            final ArrayBlockingQueue<String> sessionIncoming = new ArrayBlockingQueue<>(32);
            synchronized (connectionLock) {
                if (!running.compareAndSet(false, true)) return false;
                connectionGeneration = generation.incrementAndGet();
                outgoing = sessionOutgoing;
                movementOutgoing = sessionMovementOutgoing;
                incoming = sessionIncoming;
            }
            new Thread(() -> connect(address, role, resumeToken, connectionGeneration,
                sessionOutgoing, sessionMovementOutgoing, sessionIncoming), "dw3-mp-connect").start();
            return true;
        }

        boolean send(String frame) {
            ArrayBlockingQueue<String> queue = outgoing;
            return running.get() && frame != null && frame.length() <= 8192 && queue.offer(frame);
        }

        boolean sendMovement(String frame) {
            ArrayBlockingQueue<String> queue = movementOutgoing;
            if (!running.get() || frame == null || frame.length() > 8192) return false;
            if (queue.offer(frame)) return true;
            queue.poll();
            return queue.offer(frame);
        }

        String poll() { return incoming.poll(); }

        void stop() {
            Socket current;
            synchronized (connectionLock) {
                generation.incrementAndGet();
                running.set(false);
                current = socket;
                socket = null;
                outgoing.clear();
                movementOutgoing.clear();
            }
            if (current != null) try { current.close(); } catch (IOException ignored) {}
        }

        private boolean isCurrent(int connectionGeneration) {
            return running.get() && generation.get() == connectionGeneration;
        }

        private void connect(String address, String role, String resumeToken, int connectionGeneration,
                             ArrayBlockingQueue<String> sessionOutgoing,
                             ArrayBlockingQueue<String> sessionMovementOutgoing,
                             ArrayBlockingQueue<String> sessionIncoming) {
            Socket current = null;
            try {
                URI uri = URI.create(address);
                boolean secure = "wss".equalsIgnoreCase(uri.getScheme());
                if ((!secure && !"ws".equalsIgnoreCase(uri.getScheme())) || uri.getHost() == null ||
                    (uri.getRawPath() != null && !uri.getRawPath().equals("/ws/raid")))
                    throw new IOException("invalid WebSocket address");
                int port = uri.getPort() > 0 ? uri.getPort() : (secure ? 443 : 80);
                String path = uri.getRawPath() == null || uri.getRawPath().isEmpty() ? "/ws/raid" : uri.getRawPath();
                if (uri.getRawQuery() != null) path += "?" + uri.getRawQuery();
                if (secure) {
                    SSLSocket tls = (SSLSocket)SSLSocketFactory.getDefault().createSocket(uri.getHost(), port);
                    javax.net.ssl.SSLParameters tlsParams = tls.getSSLParameters();
                    tlsParams.setEndpointIdentificationAlgorithm("HTTPS");
                    tls.setSSLParameters(tlsParams);
                    tls.startHandshake();
                    current = tls;
                } else {
                    current = new Socket();
                    current.connect(new InetSocketAddress(uri.getHost(), port), 10000);
                }
                if (!isCurrent(connectionGeneration)) {
                    current.close();
                    return;
                }
                /* Pose and input packets are tiny and frequent. Avoid Nagle buffering them behind
                 * delayed ACKs, which makes remote avatars visibly trail on the other client. */
                current.setTcpNoDelay(true);
                synchronized (connectionLock) {
                    if (!isCurrent(connectionGeneration)) {
                        current.close();
                        return;
                    }
                    socket = current;
                }
                current.setSoTimeout(30000);
                byte[] nonce = new byte[16];
                new SecureRandom().nextBytes(nonce);
                String key = Base64.encodeToString(nonce, Base64.NO_WRAP);
                OutputStream out = current.getOutputStream();
                InputStream in = current.getInputStream();
                String host = uri.getPort() > 0 ? uri.getHost() + ":" + port : uri.getHost();
                String request = "GET " + path + " HTTP/1.1\r\nHost: " + host +
                    "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key +
                    "\r\nSec-WebSocket-Version: 13\r\n\r\n";
                out.write(request.getBytes(StandardCharsets.US_ASCII)); out.flush();
                String headers = readHttpHeaders(in);
                String expected = Base64.encodeToString(MessageDigest.getInstance("SHA-1")
                    .digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(StandardCharsets.US_ASCII)), Base64.NO_WRAP);
                if (!headers.startsWith("HTTP/1.1 101") || !headers.toLowerCase(java.util.Locale.ROOT)
                    .contains(("sec-websocket-accept: " + expected).toLowerCase(java.util.Locale.ROOT)))
                    throw new IOException("WebSocket upgrade rejected");

                String auth = "{\"type\":\"auth\",\"protocolVersion\":2,\"role\":\"" + role + "\"";
                if (!resumeToken.isEmpty()) auth += ",\"resumeToken\":\"" + resumeToken + "\"";
                auth += "}";
                writeFrame(out, 1, auth.getBytes(StandardCharsets.UTF_8));
                final Socket connected = current;
                Thread writer = new Thread(() -> writeLoop(connected, connectionGeneration,
                    sessionOutgoing, sessionMovementOutgoing), "dw3-mp-send");
                writer.start();
                while (isCurrent(connectionGeneration)) {
                    WsFrame frame = readFrame(in);
                    if (frame.opcode == 8) break;
                    if (frame.opcode == 9) { writeFrame(out, 10, frame.data); continue; }
                    if (frame.opcode == 1 && frame.data.length <= 8192 && isCurrent(connectionGeneration)) {
                        String text = new String(frame.data, StandardCharsets.UTF_8);
                        if ("{\"type\":\"server.heartbeat\"}".equals(text) ||
                            "{\"type\":\"raid.heartbeat\"}".equals(text)) continue;
                        sessionIncoming.offer(text);
                    }
                }
            } catch (Throwable ignored) {
                // A failed connection is surfaced to the game as a normal peer disconnect.
            } finally {
                boolean reportDisconnect = false;
                synchronized (connectionLock) {
                    if (current != null && socket == current) socket = null;
                    if (generation.get() == connectionGeneration && running.compareAndSet(true, false))
                        reportDisconnect = true;
                }
                if (current != null) try { current.close(); } catch (IOException ignored) {}
                if (reportDisconnect) sessionIncoming.offer("{\"type\":\"transport.disconnected\"}");
            }
        }

        private static final class WsFrame {
            final int opcode;
            final byte[] data;
            WsFrame(int opcode, byte[] data) { this.opcode = opcode; this.data = data; }
        }

        private void writeLoop(Socket current, int connectionGeneration,
                              ArrayBlockingQueue<String> sessionOutgoing,
                              ArrayBlockingQueue<String> sessionMovementOutgoing) {
            try {
                OutputStream out = current.getOutputStream();
                long lastHeartbeatMs = System.currentTimeMillis();
                while (isCurrent(connectionGeneration) && !current.isClosed()) {
                    String frame = sessionOutgoing.poll();
                    if (frame == null) frame = sessionMovementOutgoing.poll(50, TimeUnit.MILLISECONDS);
                    if (!isCurrent(connectionGeneration)) return;
                    if (frame != null) {
                        writeFrame(out, 1, frame.getBytes(StandardCharsets.UTF_8));
                    } else if (System.currentTimeMillis() - lastHeartbeatMs >= 3000) {
                        writeFrame(out, 1, "{\"type\":\"raid.heartbeat\"}".getBytes(StandardCharsets.UTF_8));
                        lastHeartbeatMs = System.currentTimeMillis();
                    }
                }
            } catch (Throwable ignored) {
                try { current.close(); } catch (IOException ignoredClose) {}
            }
        }

        private static String readHttpHeaders(InputStream in) throws IOException {
            StringBuilder value = new StringBuilder();
            int state = 0;
            while (value.length() < 8192) {
                int b = in.read();
                if (b < 0) throw new IOException("WebSocket handshake ended");
                value.append((char)b);
                state = (state == 0 && b == '\r') ? 1 : (state == 1 && b == '\n') ? 2 :
                        (state == 2 && b == '\r') ? 3 : (state == 3 && b == '\n') ? 4 : 0;
                if (state == 4) return value.toString();
            }
            throw new IOException("WebSocket handshake too large");
        }

        private static void writeFrame(OutputStream out, int opcode, byte[] payload) throws IOException {
            if (payload.length > 8192) throw new IOException("WebSocket frame too large");
            synchronized (out) {
                int headerLength = payload.length < 126 ? 6 : 8;
                byte[] frame = new byte[headerLength + payload.length];
                byte[] mask = new byte[4];
                websocketMaskRandom.nextBytes(mask);
                frame[0] = (byte)(0x80 | opcode);
                if (payload.length < 126) frame[1] = (byte)(0x80 | payload.length);
                else {
                    frame[1] = (byte)(0x80 | 126);
                    frame[2] = (byte)((payload.length >>> 8) & 0xff);
                    frame[3] = (byte)(payload.length & 0xff);
                }
                int maskOffset = headerLength - 4;
                System.arraycopy(mask, 0, frame, maskOffset, mask.length);
                for (int i = 0; i < payload.length; i++) frame[headerLength + i] = (byte)(payload[i] ^ mask[i & 3]);
                out.write(frame);
                out.flush();
            }
        }

        private static WsFrame readFrame(InputStream in) throws IOException {
            int first = in.read(), second = in.read();
            if (first < 0 || second < 0) throw new IOException("WebSocket closed");
            int len = second & 0x7f;
            if (len == 126) len = (in.read() << 8) | in.read();
            else if (len == 127) throw new IOException("large WSS frame rejected");
            if (len > 8192) throw new IOException("WebSocket frame too large");
            boolean masked = (second & 0x80) != 0;
            byte[] mask = masked ? readBytes(in, 4) : new byte[0];
            byte[] data = readBytes(in, len);
            if (data.length != len || (masked && mask.length != 4)) throw new IOException("short WSS frame");
            if (masked) for (int i = 0; i < len; i++) data[i] ^= mask[i & 3];
            return new WsFrame(first & 0x0f, data);
        }

        private static byte[] readBytes(InputStream in, int length) throws IOException {
            byte[] data = new byte[length];
            int offset = 0;
            while (offset < length) {
                int n = in.read(data, offset, length - offset);
                if (n < 0) throw new IOException("short WSS frame");
                offset += n;
            }
            return data;
        }
    }

    /* Movement datagrams are isolated from the WebSocket worker and bounded to the relay's 1200-byte limit. */
    private static final class MultiplayerUdp {
        private volatile ArrayBlockingQueue<String> outgoing = new ArrayBlockingQueue<>(32);
        private volatile ArrayBlockingQueue<String> incoming = new ArrayBlockingQueue<>(32);
        private final AtomicBoolean running = new AtomicBoolean(false);
        private final AtomicInteger generation = new AtomicInteger();
        private final Object connectionLock = new Object();
        private volatile boolean ready;
        private volatile DatagramSocket socket;

        boolean start(String address, String role, String token, int port) {
            if (address == null || role == null || token == null || port < 1 || port > 65535 ||
                !(role.equals("defender") || role.equals("raider")) || !token.matches("[0-9A-Fa-f]{64}")) return false;
            final int connectionGeneration;
            final ArrayBlockingQueue<String> sessionOutgoing = new ArrayBlockingQueue<>(32);
            final ArrayBlockingQueue<String> sessionIncoming = new ArrayBlockingQueue<>(32);
            synchronized (connectionLock) {
                if (!running.compareAndSet(false, true)) return false;
                connectionGeneration = generation.incrementAndGet();
                ready = false;
                outgoing = sessionOutgoing;
                incoming = sessionIncoming;
            }
            new Thread(() -> run(address, role, token, port, connectionGeneration,
                sessionOutgoing, sessionIncoming), "dw3-mp-udp").start();
            return true;
        }

        boolean send(String frame) {
            ArrayBlockingQueue<String> queue;
            synchronized (connectionLock) {
                if (!running.get() || !ready) return false;
                queue = outgoing;
            }
            if (frame == null) return false;
            byte[] bytes = frame.getBytes(StandardCharsets.UTF_8);
            if (bytes.length == 0 || bytes.length > 1200) return false;
            if (queue.offer(frame)) return true;
            queue.poll();
            return queue.offer(frame);
        }

        boolean isReady() {
            synchronized (connectionLock) { return running.get() && ready; }
        }
        String poll() { return incoming.poll(); }

        void stop() {
            DatagramSocket current;
            synchronized (connectionLock) {
                generation.incrementAndGet();
                running.set(false);
                ready = false;
                current = socket;
                socket = null;
                outgoing.clear(); incoming.clear();
            }
            if (current != null) current.close();
        }

        private boolean isCurrent(int connectionGeneration) {
            return running.get() && generation.get() == connectionGeneration;
        }

        private void setReady(int connectionGeneration, boolean value) {
            synchronized (connectionLock) {
                if (running.get() && generation.get() == connectionGeneration) ready = value;
            }
        }

        private void run(String address, String role, String token, int port, int connectionGeneration,
                         ArrayBlockingQueue<String> sessionOutgoing,
                         ArrayBlockingQueue<String> sessionIncoming) {
            DatagramSocket current = null;
            try {
                URI uri = URI.create(address);
                if (uri.getHost() == null) return;
                current = new DatagramSocket();
                current.connect(new InetSocketAddress(InetAddress.getByName(uri.getHost()), port));
                current.setSoTimeout(15);
                synchronized (connectionLock) {
                    if (!isCurrent(connectionGeneration)) {
                        current.close();
                        return;
                    }
                    socket = current;
                }
                byte[] bind = ("DW3MPU1 BIND " + role + " " + token).getBytes(StandardCharsets.US_ASCII);
                byte[] confirm = ("DW3MPU1 CONFIRM " + role + " " + token).getBytes(StandardCharsets.US_ASCII);
                byte[] fallback = ("DW3MPU1 FALLBACK " + role + " " + token).getBytes(StandardCharsets.US_ASCII);
                byte[] receiveBuffer = new byte[1201];
                long lastBind = 0, lastAck = 0, lastConfirm = 0;
                boolean awaitingReady = false;
                while (isCurrent(connectionGeneration) && !current.isClosed()) {
                    long now = System.currentTimeMillis();
                    if (now - lastBind >= 1000) {
                        current.send(new DatagramPacket(bind, bind.length));
                        lastBind = now;
                    }
                    String frame = ready ? sessionOutgoing.poll() : null;
                    if (frame != null) {
                        byte[] bytes = frame.getBytes(StandardCharsets.UTF_8);
                        current.send(new DatagramPacket(bytes, bytes.length));
                    }
                    try {
                        DatagramPacket packet = new DatagramPacket(receiveBuffer, receiveBuffer.length);
                        current.receive(packet);
                        String text = new String(packet.getData(), packet.getOffset(), packet.getLength(), StandardCharsets.UTF_8);
                        if (text.equals("DW3MPU1 ACK")) {
                            current.send(new DatagramPacket(confirm, confirm.length));
                            lastConfirm = System.currentTimeMillis();
                            awaitingReady = true;
                        } else if (text.equals("DW3MPU1 READY")) {
                            setReady(connectionGeneration, true);
                            lastAck = System.currentTimeMillis();
                            awaitingReady = false;
                        } else if (packet.getLength() <= 1200) {
                            if (isCurrent(connectionGeneration) && !sessionIncoming.offer(text)) {
                                sessionIncoming.poll(); sessionIncoming.offer(text);
                            }
                        }
                    } catch (SocketTimeoutException ignored) {}
                    now = System.currentTimeMillis();
                    if (awaitingReady && now - lastConfirm > 1000) {
                        current.send(new DatagramPacket(fallback, fallback.length));
                        awaitingReady = false;
                        setReady(connectionGeneration, false);
                        lastBind = now;
                        sessionOutgoing.clear();
                    }
                    if (ready && now - lastAck > 3500) {
                        current.send(new DatagramPacket(fallback, fallback.length));
                        setReady(connectionGeneration, false);
                        lastBind = now;
                        sessionOutgoing.clear();
                    }
                }
            } catch (Throwable ignored) {
                // UDP failure leaves the WebSocket movement fallback available.
            } finally {
                synchronized (connectionLock) {
                    if (current != null && socket == current) socket = null;
                    if (generation.get() == connectionGeneration && running.compareAndSet(true, false))
                        ready = false;
                }
                if (current != null) current.close();
            }
        }
    }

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
    protected void onDestroy() {
        /* Close relay sockets when Android tears down the activity. Process kills
         * may skip this callback; server-side heartbeat detection handles those. */
        multiplayerStop();
        super.onDestroy();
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
                startActivityForResult(Intent.createChooser(i, "Select Digimon World 3 (.cue / .bin / .chd)"), REQ_PICK_DISC);
            } catch (Throwable t) {
                nativeOnDiscPicked(false);
            }
        });
    }

    public void exportLogsFile(String sourcePath, String displayName) {
        pendingLogExportPath = sourcePath;
        runOnUiThread(() -> {
            try {
                Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("application/zip");
                i.putExtra(Intent.EXTRA_TITLE, displayName);
                startActivityForResult(Intent.createChooser(i, "Save diagnostic logs ZIP"), REQ_EXPORT_LOGS);
            } catch (Throwable t) {
                pendingLogExportPath = null;
                nativeOnLogsExported(false);
            }
        });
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
        if (requestCode == REQ_EXPORT_LOGS) {
            final Uri destination = resultCode == Activity.RESULT_OK && data != null ? data.getData() : null;
            final String source = pendingLogExportPath;
            pendingLogExportPath = null;
            if (destination == null || source == null) {
                nativeOnLogsExported(false);
                return;
            }
            new Thread(() -> {
                boolean ok = false;
                try (InputStream in = new FileInputStream(source);
                     OutputStream out = getContentResolver().openOutputStream(destination, "w")) {
                    if (out != null) {
                        byte[] buf = new byte[1 << 16];
                        int n;
                        while ((n = in.read(buf)) >= 0) out.write(buf, 0, n);
                        out.flush();
                        ok = true;
                    }
                } catch (Throwable ignored) {}
                nativeOnLogsExported(ok);
            }, "dw3-export-logs").start();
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
