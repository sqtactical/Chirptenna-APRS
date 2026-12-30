// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Registro de claves en dos copias con CRC y número de serie. Se escribe una, se comprueba y solo
// entonces la otra: se vaya la corriente cuando se vaya, siempre queda una entera. Sin nada de
// hardware: tools/prueba_admin.py lo prueba cortando en cada byte.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct VaultData {
  static const uint8_t ADMINS = 4, NODES = 12;
  struct Peer {
    char call[10];
    uint8_t pub[32];
  };
  uint8_t priv[32];
  uint32_t pin;       // 0..999999
  uint8_t codeMode;   // 1 = un código distinto cada vez, en la pantalla; 0 = PIN fijo
  uint8_t remote;     // administración remota permitida
  uint8_t adminN, nodeN;
  Peer admins[ADMINS];  // pueden administrar este equipo
  Peer nodes[NODES];    // los administra este equipo
  // Contra las aperturas grabadas. Desde el registro 2 (en el 1 no estaban)
  uint32_t adminSeq[ADMINS];  // la última cuenta que ha usado cada administrador
  uint32_t openSeq;           // cuentas ya reservadas para las sesiones que abre este equipo
};

struct VaultCore {
  static const uint32_t MAGIC = 0x32564843;   // "CHV2"
  static const uint32_t MAGIC1 = 0x31564843;  // "CHV1": sin las cuentas del final
  static const size_t DATA1 = offsetof(VaultData, adminSeq);
  struct Record {
    uint32_t magic, seq, crc;
    VaultData d;
  };
  enum class Load : uint8_t { Empty, Ok, Damaged };

  static uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFF) {
    while (n--) {
      c ^= *p++;
      for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (c & 1 ? 0xEDB88320 : 0);
    }
    return c;
  }
  static const size_t RECORD1 = offsetof(Record, d) + DATA1;
  static uint32_t crcOf(const Record& r, size_t n = sizeof(VaultData)) {
    return ~crc32((const uint8_t*)&r.d, n, crc32((const uint8_t*)&r.seq, sizeof(r.seq)));
  }
  // ¿Lo escribimos nosotros? Con solo la marca, o solo el CRC, sí, y está dañado
  static bool ours(const Record& r) {
    return r.magic == MAGIC || r.magic == MAGIC1 || r.crc == crcOf(r) || r.crc == crcOf(r, DATA1);
  }
  // Un registro 1 entero se pasa al 2 en memoria: ni las claves ni el PIN se pierden al actualizar
  static void upgrade(Record& r) {
    if (r.magic != MAGIC1 || r.crc != crcOf(r, DATA1)) return;
    memset((uint8_t*)&r.d + DATA1, 0, sizeof(r.d) - DATA1);
    r.magic = MAGIC;
    r.crc = crcOf(r);
  }
  static bool valid(const Record& r) {
    return r.magic == MAGIC && r.crc == crcOf(r) && r.d.adminN <= VaultData::ADMINS && r.d.nodeN <= VaultData::NODES &&
           r.d.pin <= 999999;
  }

  // Io: bool read(int copia, Record&) -> false si esa copia no existe (nunca se escribió)
  //     bool write(int copia, const Record&)
  // Damaged: hubo claves y ninguna copia se lee. No se crean otras sin decirlo.
  template <class Io>
  static Load load(Io& io, Record& out) {
    static Record r;  // fuera de la pila
    bool any = false, okA = false, okB = false;
    if (io.read(0, r)) {
      any = true;
      upgrade(r);
      if ((okA = valid(r))) out = r;
    }
    uint32_t seqA = okA ? out.seq : 0;
    if (io.read(1, r)) {
      any = true;
      upgrade(r);
      if ((okB = valid(r)) && (!okA || (int32_t)(r.seq - seqA) > 0)) out = r;
      if (okB && okA && r.seq == seqA) return Load::Ok;  // iguales: nada que arreglar
    }
    if (!okA && !okB) return any ? Load::Damaged : Load::Empty;
    // Falta una copia o es más vieja: se rehace desde la buena
    int bad = !okA || seqA != out.seq ? 0 : 1;
    put(io, bad, out);
    return Load::Ok;
  }

  template <class Io>
  static bool save(Io& io, Record& r) {
    r.magic = MAGIC;
    r.seq++;
    r.crc = crcOf(r);
    // Si la primera no queda bien escrita, la otra ni se toca y vale lo de antes. Con la primera
    // bien ya está guardado: si falla la segunda, se rehace en el arranque siguiente
    if (!put(io, 0, r)) return false;
    put(io, 1, r);
    return true;
  }

 private:
  template <class Io>
  static bool put(Io& io, int copy, const Record& r) {
    static Record back;
    return io.write(copy, r) && io.read(copy, back) && !memcmp(&back, &r, sizeof(r));
  }
};
