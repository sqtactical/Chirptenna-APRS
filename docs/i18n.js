// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
//
// Idiomas de la web (como en Chirptenna VNA). El castellano es el texto fuente y la clave:
// T('Hola {0}', x) devuelve la traducción del catálogo o, si no la hay, el castellano con los
// {n} sustituidos. Los catálogos son idiomas/<código>.js y dejan el suyo en window.CHIRP_I18N.
//
// El HTML no hay que marcarlo entero: traducirDOM() traduce cada texto y los atributos
// placeholder / title / aria-label / alt cuyo texto (con los espacios normalizados) esté en el
// catálogo. Los párrafos con negritas o código dentro llevan data-t y se traducen enteros (la
// clave es su innerHTML). Se ejecuta antes que app.js, así que los botones ya traducidos son
// los que luego reciben sus eventos.
//
// Elegir idioma: ?lang=en > el guardado > el del navegador > castellano. Cambiarlo recarga.
'use strict';

const I18N = (() => {
  const IDIOMAS = [['es', 'Español'], ['en', 'English']];
  const CLAVE = 'chirptenna_aprs_idioma';
  const validos = IDIOMAS.map((i) => i[0]);

  function elegir() {
    const q = new URLSearchParams(location.search).get('lang');
    if (validos.includes(q)) return q;
    let g = null;
    try { g = localStorage.getItem(CLAVE); } catch { /* sin almacenamiento */ }
    if (validos.includes(g)) return g;
    const n = (navigator.language || 'es').slice(0, 2).toLowerCase();
    return validos.includes(n) ? n : 'es';
  }

  const lang = elegir();
  // En español la página no se traduce; su catálogo solo traduce respuestas del firmware en inglés
  const cat = (window.CHIRP_I18N && window.CHIRP_I18N[lang]) || {};
  const hay = (k) => Object.prototype.hasOwnProperty.call(cat, k);
  const norm = (s) => s.replace(/\s+/g, ' ').trim();

  function T(clave, ...a) {
    const s = (hay(clave) && cat[clave]) || clave;
    return a.length ? s.replace(/\{(\d+)\}/g, (m, i) => (a[+i] === undefined ? m : a[+i])) : s;
  }

  function traducirDOM(raiz = document.body) {
    if (lang === 'es') return;
    for (const el of raiz.querySelectorAll('[data-t]')) {
      const t = cat[norm(el.innerHTML)];
      if (t) el.innerHTML = t;
    }
    const w = document.createTreeWalker(raiz, NodeFilter.SHOW_TEXT, {
      acceptNode: (n) => (n.parentElement.closest('script, style, [data-t]') ? NodeFilter.FILTER_REJECT : NodeFilter.FILTER_ACCEPT),
    });
    for (let n = w.nextNode(); n; n = w.nextNode()) {
      const k = norm(n.nodeValue);
      if (!k || !cat[k]) continue;
      const pre = n.nodeValue.match(/^\s*/)[0], post = n.nodeValue.match(/\s*$/)[0];
      n.nodeValue = pre + cat[k] + post;
    }
    // Enlaces con versión en otro idioma (el manual): data-href-<idioma>
    for (const el of raiz.querySelectorAll(`[data-href-${lang}]`)) el.setAttribute('href', el.getAttribute(`data-href-${lang}`));
    for (const a of ['placeholder', 'title', 'aria-label', 'alt'])
      for (const el of raiz.querySelectorAll(`[${a}]`)) {
        const t = cat[norm(el.getAttribute(a))];
        if (t) el.setAttribute(a, t);
      }
  }

  function montarSelector(sel) {
    for (const [c, n] of IDIOMAS) sel.add(new Option(n, c));
    sel.value = lang;
    sel.onchange = () => {
      try { localStorage.setItem(CLAVE, sel.value); } catch { /* sin almacenamiento */ }
      const u = new URL(location.href);
      u.searchParams.delete('lang');
      // La app lleva la pestaña en el #: asignar location.href no recargaría
      history.replaceState(null, '', u);
      location.reload();
    };
  }

  document.documentElement.lang = lang;
  document.title = T(document.title);
  traducirDOM();
  const sel = document.getElementById('langSel');
  if (sel) montarSelector(sel);
  return { lang, T, traducirDOM };
})();
const T = I18N.T;
