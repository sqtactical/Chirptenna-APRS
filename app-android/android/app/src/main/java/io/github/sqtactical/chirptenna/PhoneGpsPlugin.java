// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Posición del móvil para la baliza automática, también con la pantalla apagada: el WebView
// deja de dar la suya en cuanto la app no está a la vista. start({every}) y stop(); eventos
// «pos» {lat, lon, speed (km/h), course (grados o -1), acc (m), t}. Sin la app a la vista solo
// llegan si el servicio en primer plano se arrancó con el tipo «location».
package io.github.sqtactical.chirptenna;

import android.Manifest;
import android.annotation.SuppressLint;
import android.content.Context;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Bundle;
import android.os.Looper;
import com.getcapacitor.JSObject;
import com.getcapacitor.PermissionState;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;
import com.getcapacitor.annotation.Permission;
import com.getcapacitor.annotation.PermissionCallback;
import java.util.List;

@CapacitorPlugin(
    name = "PhoneGps",
    permissions = {
        @Permission(alias = "location", strings = { Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION }),
        @Permission(alias = "coarse", strings = { Manifest.permission.ACCESS_COARSE_LOCATION })
    }
)
public class PhoneGpsPlugin extends Plugin {

    private static final long GPS_FRESH_MS = 60000;

    private LocationManager lm;
    private long lastGps = 0;

    private final LocationListener listener = new LocationListener() {
        @Override
        public void onLocationChanged(Location l) {
            final boolean gps = LocationManager.GPS_PROVIDER.equals(l.getProvider());
            if (gps) lastGps = System.currentTimeMillis();
            else if (System.currentTimeMillis() - lastGps < GPS_FRESH_MS) return;  // con GPS, la de las redes sobra
            JSObject d = new JSObject();
            d.put("lat", l.getLatitude());
            d.put("lon", l.getLongitude());
            d.put("speed", l.hasSpeed() ? l.getSpeed() * 3.6 : 0);
            d.put("course", l.hasBearing() ? l.getBearing() : -1);
            d.put("acc", l.hasAccuracy() ? l.getAccuracy() : -1);
            d.put("t", l.getTime());
            notifyListeners("pos", d);
        }

        // Hasta Android 10 el sistema llama a estos tres aunque no se usen
        @Override
        public void onStatusChanged(String provider, int status, Bundle extras) {}

        @Override
        public void onProviderEnabled(String provider) {}

        @Override
        public void onProviderDisabled(String provider) {}
    };

    // Con la ubicación aproximada (Android 12) también vale: menos precisa, pero la eligió el usuario
    private boolean allowed() {
        return getPermissionState("location") == PermissionState.GRANTED || getPermissionState("coarse") == PermissionState.GRANTED;
    }

    @PluginMethod
    public void permission(PluginCall call) {
        if (allowed()) reply(call);
        else requestPermissionForAlias("location", call, "asked");
    }

    @PluginMethod
    public void check(PluginCall call) {
        reply(call);
    }

    @PermissionCallback
    private void asked(PluginCall call) {
        reply(call);
    }

    private void reply(PluginCall call) {
        JSObject r = new JSObject();
        r.put("granted", allowed());
        call.resolve(r);
    }

    @SuppressLint("MissingPermission")
    @PluginMethod
    public void start(PluginCall call) {
        if (!allowed()) {
            call.reject("sin permiso de ubicación");
            return;
        }
        final long every = Math.max(1, call.getInt("every", 5)) * 1000L;
        lm = (LocationManager) getContext().getSystemService(Context.LOCATION_SERVICE);
        lm.removeUpdates(listener);
        lastGps = 0;
        int n = 0;
        List<String> have = lm.getAllProviders();
        for (String p : new String[] { LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER }) {
            if (!have.contains(p)) continue;
            try {
                lm.requestLocationUpdates(p, every, 0f, listener, Looper.getMainLooper());
                n++;
            } catch (SecurityException | IllegalArgumentException e) {
                // con la ubicación aproximada, el GPS puede no estar permitido
            }
        }
        if (n == 0) call.reject("el móvil no tiene ubicación");
        else call.resolve();
    }

    @PluginMethod
    public void stop(PluginCall call) {
        if (lm != null) lm.removeUpdates(listener);
        call.resolve();
    }

    @Override
    protected void handleOnDestroy() {
        if (lm != null) lm.removeUpdates(listener);
    }
}
