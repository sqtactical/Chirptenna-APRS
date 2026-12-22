// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Busca equipos en la red WiFi por mDNS (DNS-SD), para no tener que escribir la IP: Chirptenna
// ESP32 (_chirptenna._tcp), los iGates con TNC KISS (_kiss-tnc._tcp) y el tracker APRS LoRa+
// (_kiss._tcp). find({ms}): eventos «found» {name, type, host, port} y, al acabar, se resuelve.
// El permiso de red local (Android 17) lo pide antes la app con TcpSocket.localNetwork().
package io.github.sqtactical.chirptenna;

import android.content.Context;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import com.getcapacitor.JSObject;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

@CapacitorPlugin(name = "LanFind")
public class LanFindPlugin extends Plugin {

    private static final String[] TYPES = { "_chirptenna._tcp", "_kiss-tnc._tcp", "_kiss._tcp" };

    // Todo el estado se toca solo en el hilo principal
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final List<NsdManager.DiscoveryListener> active = new ArrayList<>();
    private final ArrayDeque<NsdServiceInfo> queue = new ArrayDeque<>();
    private NsdManager nsd;
    private WifiManager.MulticastLock lock;
    private PluginCall pending;
    private boolean resolving = false;
    private int gen = 0;  // sube al parar: lo que llegue de una búsqueda vieja no cuenta

    @PluginMethod
    public void find(PluginCall call) {
        final int ms = Math.max(1000, Math.min(20000, call.getInt("ms", 6000)));
        ui.post(() -> {
            finish();
            nsd = (NsdManager) getContext().getSystemService(Context.NSD_SERVICE);
            if (nsd == null) {
                call.reject("este móvil no sabe buscar en la red");
                return;
            }
            pending = call;
            final int g = gen;
            // Algunos móviles no oyen las respuestas mDNS sin esto
            try {
                WifiManager wm = (WifiManager) getContext().getApplicationContext().getSystemService(Context.WIFI_SERVICE);
                lock = wm.createMulticastLock("chirp-mdns");
                lock.setReferenceCounted(false);
                lock.acquire();
            } catch (Exception e) {
                lock = null;
            }
            for (String t : TYPES) {
                NsdManager.DiscoveryListener l = listener(g);
                try {
                    nsd.discoverServices(t, NsdManager.PROTOCOL_DNS_SD, l);
                    active.add(l);
                } catch (Exception e) {
                    // se sigue con los otros tipos
                }
            }
            ui.postDelayed(() -> { if (g == gen) finish(); }, ms);
        });
    }

    @PluginMethod
    public void stop(PluginCall call) {
        ui.post(() -> {
            finish();
            call.resolve();
        });
    }

    private void finish() {
        gen++;
        for (NsdManager.DiscoveryListener l : active) {
            try {
                nsd.stopServiceDiscovery(l);
            } catch (Exception e) {
                // no llegó a empezar
            }
        }
        active.clear();
        queue.clear();
        resolving = false;
        if (lock != null) {
            try {
                lock.release();
            } catch (Exception e) {
                // ya estaba suelto
            }
            lock = null;
        }
        if (pending != null) {
            pending.resolve();
            pending = null;
        }
    }

    private NsdManager.DiscoveryListener listener(int g) {
        return new NsdManager.DiscoveryListener() {
            @Override
            public void onServiceFound(NsdServiceInfo s) {
                ui.post(() -> {
                    if (g != gen) return;
                    queue.add(s);
                    next(g);
                });
            }

            @Override
            public void onServiceLost(NsdServiceInfo s) {}

            @Override
            public void onDiscoveryStarted(String type) {}

            @Override
            public void onDiscoveryStopped(String type) {}

            @Override
            public void onStartDiscoveryFailed(String type, int error) {
                ui.post(() -> active.remove(this));
            }

            @Override
            public void onStopDiscoveryFailed(String type, int error) {}
        };
    }

    // De una en una: hasta Android 13 dos resoluciones a la vez dan FAILURE_ALREADY_ACTIVE
    @SuppressWarnings("deprecation")
    private void next(int g) {
        if (resolving || queue.isEmpty()) return;
        resolving = true;
        try {
            nsd.resolveService(
                queue.poll(),
                new NsdManager.ResolveListener() {
                    @Override
                    public void onServiceResolved(NsdServiceInfo s) {
                        ui.post(() -> {
                            if (g != gen) return;
                            emit(s);
                            resolving = false;
                            next(g);
                        });
                    }

                    @Override
                    public void onResolveFailed(NsdServiceInfo s, int error) {
                        ui.post(() -> {
                            if (g != gen) return;
                            resolving = false;
                            next(g);
                        });
                    }
                }
            );
        } catch (Exception e) {
            resolving = false;
        }
    }

    @SuppressWarnings("deprecation")
    private void emit(NsdServiceInfo s) {
        List<InetAddress> all = Build.VERSION.SDK_INT >= 34
            ? s.getHostAddresses()
            : s.getHost() != null ? Collections.singletonList(s.getHost()) : Collections.<InetAddress>emptyList();
        for (InetAddress a : all) {
            if (!(a instanceof Inet4Address)) continue;
            JSObject d = new JSObject();
            d.put("name", s.getServiceName());
            // Según la versión de Android el tipo llega con puntos delante o detrás
            d.put("type", s.getServiceType() == null ? "" : s.getServiceType().replaceAll("^\\.+|\\.+$", ""));
            d.put("host", a.getHostAddress());
            d.put("port", s.getPort());
            notifyListeners("found", d);
            return;
        }
    }

    @Override
    protected void handleOnDestroy() {
        finish();
    }
}
