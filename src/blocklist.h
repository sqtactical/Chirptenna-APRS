// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Lista negra del digi: indicativos que no se repiten. Se guarda como texto, «EA1ABC,EB2XYZ-7».
// «EA1ABC» vale para cualquier SSID; «EA1ABC-7», solo para ese (y «EA1ABC-0», para el que va sin
// SSID). Sin nada de hardware (se prueba en el PC con tools/prueba_lista.js).
#pragma once

struct BlockList {
  static const int MAX = 64;              // estaciones
  static const int SIZE = MAX * 10 + 1;   // «EA1ABC-15,» son 10 letras

  static char upper(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
  static bool sep(char c) { return c == ',' || c == ';' || c == ' ' || c == '\n' || c == '\r' || c == '\t'; }

  // ¿Está `call` en la lista (ya limpia, ver clean)?
  static bool has(const char* list, const char* call) {
    int i = 0;
    while (list[i]) {
      int j = 0;
      while (list[i] && list[i] != ',' && call[j] && list[i] == upper(call[j])) { i++; j++; }
      bool end = !list[i] || list[i] == ',';
      if (end && j && (!call[j] || call[j] == '-')) return true;
      if (!call[j] && list[i] == '-' && list[i + 1] == '0' && (!list[i + 2] || list[i + 2] == ',')) return true;
      while (list[i] && list[i] != ',') i++;
      if (list[i]) i++;
    }
    return false;
  }

  // Deja en `out` (de SIZE) lo que escriba la persona: en mayúsculas, separado por comas, sin
  // repetidos ni lo que no puede ser un indicativo, y como mucho MAX. Devuelve cuántos quedan.
  static int clean(const char* in, char* out) {
    int n = 0, len = 0, i = 0;
    out[0] = 0;
    while (in[i] && n < MAX) {
      while (in[i] && sep(in[i])) i++;
      char word[10];
      int w = 0, dashes = 0;
      bool bad = false;
      while (in[i] && !sep(in[i])) {
        char c = upper(in[i++]);
        if (c == '-') dashes++;
        else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) bad = true;
        if (w < 9) word[w++] = c;
        else bad = true;
      }
      word[w] = 0;
      if (bad || w < 3 || word[0] == '-' || word[w - 1] == '-' || dashes > 1 || has(out, word)) continue;
      if (len) out[len++] = ',';
      for (int k = 0; k < w; k++) out[len++] = word[k];
      out[len] = 0;
      n++;
    }
    return n;
  }
};
