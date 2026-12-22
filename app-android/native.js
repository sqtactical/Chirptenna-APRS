// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Puente con los plugins nativos de Capacitor. La app web (docs/app) no usa módulos, así
// que build-www.mjs empaqueta esto con esbuild en www/native.js y lo deja en window.
import { BleClient } from '@capacitor-community/bluetooth-le';
import { ForegroundService } from '@capawesome-team/capacitor-android-foreground-service';
import { LocalNotifications } from '@capacitor/local-notifications';
import { App } from '@capacitor/app';
import { registerPlugin } from '@capacitor/core';

// Plugin propio (android/.../TcpSocketPlugin.java): TNC KISS o TNC2 por TCP
const TcpSocket = registerPlugin('TcpSocket');
// LanFindPlugin.java (buscar equipos por mDNS) y PhoneGpsPlugin.java (posición con la pantalla apagada)
const LanFind = registerPlugin('LanFind');
const PhoneGps = registerPlugin('PhoneGps');

window.ChirpNative = { BleClient, ForegroundService, LocalNotifications, App, TcpSocket, LanFind, PhoneGps };
