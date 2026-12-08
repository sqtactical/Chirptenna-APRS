// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
//
// Idioma del firmware, elegido al compilar: español por defecto, inglés con -DCHIRP_LANG_EN.
// TR("texto", "text") se queda con uno de los dos literales, así que vale en cualquier sitio
// donde valga un literal (snprintf, listas const, concatenación de literales…).
#pragma once

#ifdef CHIRP_LANG_EN
#define CHIRP_LANG "en"
#define TR(es, en) en
#else
#define CHIRP_LANG "es"
#define TR(es, en) es
#endif
