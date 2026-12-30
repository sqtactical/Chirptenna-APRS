// SPDX-License-Identifier: AGPL-3.0-or-later
// Tema guardado, antes de pintar para que no parpadee
try { const t = localStorage.getItem('tema'); if (t) document.documentElement.dataset.theme = t; } catch { /* sin almacenamiento */ }
