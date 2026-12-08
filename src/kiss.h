// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// KISS y AX.25 para hacer de TNC por Bluetooth LE (spec BLE-KISS de aprs-specs).
// La radio LoRa APRS lleva texto TNC2; las apps hablan AX.25 binario dentro de KISS.
#pragma once
#include <Arduino.h>
#include "aprs.h"

namespace Kiss {

// AX.25 UI <-> paquete. false si algún indicativo no cabe en AX.25 (6 letras + SSID 0..15)
// o hay más de 8 digis.
bool toAx25(const Aprs::Packet& p, uint8_t* out, size_t max, size_t& len);
bool fromAx25(const uint8_t* in, size_t len, Aprs::Packet& p);

// Envuelve una trama en KISS (FEND, puerto 0 + dato, escapes, FEND)
size_t encode(const uint8_t* data, size_t len, uint8_t* out, size_t max);

// Decodificador por bytes: devuelve true cuando hay una trama de datos completa en frame()
class Decoder {
 public:
  bool feed(uint8_t b);
  const uint8_t* frame() const { return buf_; }
  size_t length() const { return len_; }

 private:
  static const size_t MAX = 400;  // AX.25 máx. 329 bytes + comando
  uint8_t buf_[MAX];
  size_t len_ = 0, n_ = 0;
  bool esc_ = false, in_ = false, over_ = false;
};

}  // namespace Kiss
