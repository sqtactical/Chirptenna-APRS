// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Una conexión TCP para la app (el WebView no abre sockets TCP): TNC KISS o TNC2 por WiFi,
// como los de los iGates de CA2RXU y APRS LoRa+ o el puerto 8001 de Chirptenna en ESP32.
// connect({host, port, timeout}), write({data: base64}), close(); eventos «data» {data: base64}
// y «close» cuando el otro lado corta. localNetwork() pide el permiso de red local (Android 17
// en adelante): sin él, ni este socket ni el WebSocket del WebView llegan a la LAN.
package io.github.sqtactical.chirptenna;

import android.os.Build;
import android.util.Base64;
import com.getcapacitor.JSObject;
import com.getcapacitor.PermissionState;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;
import com.getcapacitor.annotation.Permission;
import com.getcapacitor.annotation.PermissionCallback;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

@CapacitorPlugin(
    name = "TcpSocket",
    permissions = { @Permission(alias = "localNetwork", strings = { "android.permission.ACCESS_LOCAL_NETWORK" }) }
)
public class TcpSocketPlugin extends Plugin {

    private static final int ANDROID_17 = 37;

    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private Socket socket;
    private OutputStream out;
    private volatile int gen = 0;  // sube al cerrar: el hilo de lectura viejo ya no avisa

    // ¿Puede la app hablar con la red local? Antes de Android 17 siempre (va con INTERNET)
    @PluginMethod
    public void localNetwork(PluginCall call) {
        if (Build.VERSION.SDK_INT < ANDROID_17 || getPermissionState("localNetwork") == PermissionState.GRANTED) {
            granted(call, true);
            return;
        }
        requestPermissionForAlias("localNetwork", call, "localNetworkResult");
    }

    @PermissionCallback
    private void localNetworkResult(PluginCall call) {
        granted(call, getPermissionState("localNetwork") == PermissionState.GRANTED);
    }

    private void granted(PluginCall call, boolean ok) {
        JSObject r = new JSObject();
        r.put("granted", ok);
        call.resolve(r);
    }

    @PluginMethod
    public void connect(PluginCall call) {
        final String host = call.getString("host", "").trim();
        final int port = call.getInt("port", 8001);
        final int timeout = call.getInt("timeout", 8000);
        if (host.isEmpty()) {
            call.reject("falta la IP del equipo");
            return;
        }
        io.execute(() -> {
            gen++;
            closeQuiet();
            try {
                Socket s = new Socket();
                s.connect(new InetSocketAddress(host, port), timeout);
                s.setTcpNoDelay(true);
                s.setKeepAlive(true);
                synchronized (this) {
                    socket = s;
                    out = s.getOutputStream();
                }
                final int g = gen;
                new Thread(() -> readLoop(s, g), "chirp-tcp").start();
                call.resolve();
            } catch (Exception e) {
                closeQuiet();
                call.reject("sin respuesta de " + host + ":" + port + " (¿misma red WiFi, servidor TNC activado?)");
            }
        });
    }

    private void readLoop(Socket s, int g) {
        byte[] buf = new byte[4096];
        try {
            InputStream in = s.getInputStream();
            int n;
            while ((n = in.read(buf)) > 0) {
                if (g != gen) return;
                JSObject d = new JSObject();
                d.put("data", Base64.encodeToString(buf, 0, n, Base64.NO_WRAP));
                notifyListeners("data", d);
            }
        } catch (Exception ignored) {
            // cortada
        }
        if (g == gen) notifyListeners("close", new JSObject());
    }

    @PluginMethod
    public void write(PluginCall call) {
        final byte[] data = Base64.decode(call.getString("data", ""), Base64.DEFAULT);
        io.execute(() -> {
            try {
                OutputStream o;
                synchronized (this) {
                    o = out;
                }
                if (o == null) throw new IllegalStateException("sin conexión");
                o.write(data);
                o.flush();
                call.resolve();
            } catch (Exception e) {
                call.reject("no se pudo enviar: " + e.getMessage());
            }
        });
    }

    @PluginMethod
    public void close(PluginCall call) {
        gen++;
        io.execute(() -> {
            closeQuiet();
            call.resolve();
        });
    }

    private synchronized void closeQuiet() {
        try {
            if (socket != null) socket.close();
        } catch (Exception ignored) {
            // ya estaba cerrada
        }
        socket = null;
        out = null;
    }

    @Override
    protected void handleOnDestroy() {
        gen++;
        closeQuiet();
        io.shutdownNow();
    }
}
