// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
#include "admin_link.h"
#include <stdio.h>
#include <string.h>
#include "crypto.h"

namespace AdmLink {

static const char VER[] = "CHIRP-ADM2";
static const size_t LONG_SIG = 16, SHORT_SIG = 8, NONCE = 8;
static const size_t LONG_C = Crypto::b64Len(LONG_SIG), SHORT_C = Crypto::b64Len(SHORT_SIG), NONCE_C = Crypto::b64Len(NONCE);
static const char OPEN[] = "ADM abrir sesion ", OPENED[] = "ADM sesion abierta ";

static char up(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static void copyCall(char* d, const char* s) {
  size_t i = 0;
  for (; s[i] && i < CALL_LEN - 1; ++i) d[i] = up(s[i]);
  d[i] = 0;
}
static bool sameCall(const char* a, const char* b) {
  while (*a && up(*a) == up(*b)) { ++a; ++b; }
  return up(*a) == up(*b);
}

bool isAdm(const char* t) { return !strncmp(t, "ADM ", 4); }

bool deriveKey(uint8_t k[32], const uint8_t priv[32], const uint8_t peer[32], const uint8_t adminPub[32],
               const uint8_t nodePub[32]) {
  uint8_t dh[32];
  bool ok = Crypto::x25519(dh, priv, peer);
  Crypto::Hmac m(dh, 32);
  m.add(VER, sizeof(VER));
  m.add("key", 4);
  m.add(adminPub, 32);
  m.add(nodePub, 32);
  m.end(k);
  Crypto::wipe(dh, sizeof(dh));
  if (!ok) Crypto::wipe(k, 32);
  return ok;
}

// Cada campo va con su 0 final: dos mensajes distintos nunca dan los mismos bytes
static void mac(uint8_t out[32], const uint8_t key[32], const char* what, const char* from, const char* to,
                const uint8_t* nA, const uint8_t* nB, int num, const char* text) {
  char f[CALL_LEN], t[CALL_LEN];
  copyCall(f, from);
  copyCall(t, to);
  Crypto::Hmac m(key, 32);
  m.add(VER, sizeof(VER));
  m.add(what, strlen(what) + 1);
  m.add(f, strlen(f) + 1);
  m.add(t, strlen(t) + 1);
  if (nA) m.add(nA, NONCE);
  if (nB) m.add(nB, NONCE);
  if (text) {
    uint8_t n = (uint8_t)num;
    m.add(&n, 1);
    m.add(text, strlen(text) + 1);
  }
  m.end(out);
}

static bool check(const uint8_t full[32], const char* sig, size_t bytes) {
  uint8_t got[LONG_SIG];
  return Crypto::b64Decode(sig, strlen(sig), got, bytes) && Crypto::equal(got, full, bytes);
}

// Separa «... SIG <firma>» por el último « SIG »
static bool splitSig(const char* text, char* body, const char*& sig) {
  size_t n = strlen(text);
  if (n > TEXT_MAX) return false;
  const char* p = nullptr;
  for (const char* q = text; (q = strstr(q, " SIG ")); ++q) p = q;
  if (!p) return false;
  memcpy(body, text, p - text);
  body[p - text] = 0;
  sig = p + 5;
  return true;
}

// «ADM 12 texto» o «ADM R12 texto». Sin ceros delante: cada número tiene una sola escritura
static bool splitNum(const char* body, bool reply, int& num, const char*& text) {
  const char* p = body + 4;
  if (reply && *p++ != 'R') return false;
  if (*p < '1' || *p > '9') return false;
  num = 0;
  for (; *p >= '0' && *p <= '9'; ++p)
    if ((num = num * 10 + (*p - '0')) > LAST_N) return false;
  if (*p != ' ' || !p[1]) return false;
  text = p + 1;
  return true;
}

// Solo letras que cualquier equipo APRS lleva sin tocarlas, y sin nada que confunda la firma
static void clean(char* s) {
  for (; *s; ++s)
    if (*s < 32 || *s > 126 || *s == '|' || *s == '~' || *s == '{') *s = ' ';
}

static void build(char out[TEXT_MAX + 1], const char* head, const uint8_t* full, size_t bytes) {
  char sig[32];
  Crypto::b64Encode(full, bytes, sig);
  snprintf(out, TEXT_MAX + 1, "%s SIG %s", head, sig);
}

static void sessionKey(uint8_t key[32], const uint8_t k[32], const char* admin, const char* node, const uint8_t* nA,
                       const uint8_t* nB) {
  mac(key, k, "session", admin, node, nA, nB, 0, nullptr);
}

// ------------------------------------------------------------------ nodo
// Los búferes van fuera de la pila (la del nRF52 es de 4 KB y al ejecutar una orden quedan debajo
// la configuración y el sistema de ficheros). Todo esto corre solo en el bucle principal.
void Node::begin(const Hooks& h) {
  h_ = h;
  close();
}

void Node::close() {
  Crypto::wipe(s_.key, 32);
  s_ = empty_;
  for (auto& p : p_) {
    Crypto::wipe(p.key, 32);
    p = empty_;
  }
}

bool Node::active(uint32_t now) const { return s_.used && now - s_.at < IDLE_MS; }

bool Node::onMessage(const char* from, const char* me, const char* text, uint32_t now) {
  if (!isAdm(text)) return false;
  static char body[TEXT_MAX + 1];
  const char* sig;
  if (!splitSig(text, body, sig)) return false;
  if (s_.used && now - s_.at >= IDLE_MS) {
    Crypto::wipe(s_.key, 32);
    s_ = empty_;
  }
  for (auto& p : p_)
    if (p.used && now - p.at >= PENDING_MS) {
      Crypto::wipe(p.key, 32);
      p = empty_;
    }

  if (!strncmp(body, OPEN, sizeof(OPEN) - 1)) return open(from, me, body + sizeof(OPEN) - 1, sig, now);
  int num;
  const char* order_;
  if (!splitNum(body, false, num, order_)) return false;
  if (s_.used && sameCall(s_.call, from) && order(s_, false, num, order_, sig, now)) return true;
  // La primera orden de una sesión nueva demuestra que quien la abrió está ahí ahora: solo
  // entonces sustituye a la activa
  if (num == 1)
    for (auto& p : p_)
      if (p.used && sameCall(p.call, from) && order(p, true, num, order_, sig, now)) return true;
  return false;
}

// La misma apertura u orden otra vez. Eco de un digi: nada. Reintento: la misma respuesta, tantas
// veces como puede pedirla quien manda y ni una más, o una grabación tendría al nodo transmitiendo
bool Node::again(Session& s, uint32_t now) {
  if (s.resends < SENDS - 1 && now - s.repliedAt >= ECHO_MS) {
    s.resends++;
    s.at = s.repliedAt = now;
    h_.send(h_.ctx, s.call, s.reply);
  }
  return true;
}

bool Node::open(const char* from, const char* me, const char* nonce, const char* sig, uint32_t now) {
  uint8_t nA[NONCE], k[32], full[32];
  if (!Crypto::b64Decode(nonce, strlen(nonce), nA, NONCE)) return false;
  if (!h_.keyFor(h_.ctx, from, k)) return false;
  mac(full, k, "open", from, me, nA, nullptr, 0, nullptr);
  bool ok = check(full, sig, LONG_SIG);
  if (ok) {
    for (auto& p : p_)
      if (p.used && sameCall(p.call, from) && Crypto::equal(p.nA, nA, NONCE)) {
        Crypto::wipe(k, 32);
        return again(p, now);
      }
    if (now - winAt_ >= 600000 || !winN_) {
      winAt_ = now;
      winN_ = 0;
    }
    // Grabada (cuenta ya usada): ni gasta el tope ni quita el sitio a nadie
    uint32_t count = (uint32_t)nA[0] << 24 | (uint32_t)nA[1] << 16 | (uint32_t)nA[2] << 8 | nA[3];
    ok = winN_ < OPENS_MAX && h_.fresh(h_.ctx, from, count);
  }
  if (!ok) {
    Crypto::wipe(k, 32);
    return false;
  }
  winN_++;

  Session* s = &p_[0];
  for (auto& p : p_) {
    if (!p.used) { s = &p; break; }
    if (now - p.at > now - s->at) s = &p;  // la más vieja
  }
  *s = empty_;
  s->used = true;
  copyCall(s->call, from);
  copyCall(s->me, me);
  memcpy(s->nA, nA, NONCE);
  h_.random(s->nB, NONCE);
  sessionKey(s->key, k, from, me, nA, s->nB);
  mac(full, k, "opened", me, from, nA, s->nB, 0, nullptr);
  Crypto::wipe(k, 32);
  char head[40], b[16];
  Crypto::b64Encode(s->nB, NONCE, b);
  snprintf(head, sizeof(head), "%s%s", OPENED, b);
  build(s->reply, head, full, LONG_SIG);
  s->at = s->repliedAt = now;
  h_.send(h_.ctx, from, s->reply);
  return true;
}

bool Node::order(Session& s, bool fresh, int num, const char* text, const char* sig, uint32_t now) {
  uint8_t full[32];
  mac(full, s.key, "order", s.call, s.me, nullptr, nullptr, num, text);
  if (!check(full, sig, SHORT_SIG)) return false;
  if (!h_.allowed(h_.ctx, s.call)) {
    Crypto::wipe(s.key, 32);
    s = empty_;
    return false;
  }
  if (num == s.last && !fresh) return again(s, now);  // repetida: no se ejecuta nada
  if (num != s.last + 1) return true;  // vieja o fuera de orden: buena firma, pero ya no vale
  if (fresh) {
    static Session t;
    t = s;
    Crypto::wipe(s.key, 32);
    s = empty_;
    Crypto::wipe(s_.key, 32);
    s_ = t;
    Crypto::wipe(t.key, 32);
  }
  s_.last = (uint8_t)num;  // se gasta antes de ejecutar
  s_.resends = 0;
  static char order_[TEXT_MAX + 1], r[ORDER_MAX + 1], head[TEXT_MAX + 1];
  r[0] = 0;
  strcpy(order_, text);
  h_.run(h_.ctx, s_.call, order_, r, sizeof(r));
  clean(r);
  if (!r[0]) strcpy(r, "OK");
  snprintf(head, sizeof(head), "ADM R%d %s", num, r);
  mac(full, s_.key, "reply", s_.me, s_.call, nullptr, nullptr, num, r);
  build(s_.reply, head, full, SHORT_SIG);
  s_.at = s_.repliedAt = now;
  h_.send(h_.ctx, s_.call, s_.reply);
  return true;
}

// ------------------------------------------------------------------ administrador
bool Client::open(const char* me, const char* node, const uint8_t k[32], uint32_t now) {
  close();
  copyCall(me_, me);
  copyCall(node_, node);
  memcpy(k_, k, 32);
  h_.random(nA_, NONCE);
  uint32_t count = h_.counter(h_.ctx);
  for (int i = 0; i < 4; ++i) nA_[i] = (uint8_t)(count >> (24 - 8 * i));
  uint8_t full[32];
  mac(full, k_, "open", me_, node_, nA_, nullptr, 0, nullptr);
  char head[40], a[16];
  Crypto::b64Encode(nA_, NONCE, a);
  snprintf(head, sizeof(head), "%s%s", OPEN, a);
  build(out_, head, full, LONG_SIG);
  st_ = State::Opening;
  tries_ = 1;
  sentAt_ = at_ = now;
  if (h_.send(h_.ctx, node_, out_)) return true;
  close();
  return false;
}

bool Client::order(const char* text, uint32_t now) {
  if (st_ != State::Open || pending_ || num_ >= LAST_N || !leftMs(now)) return false;
  size_t n = strlen(text);
  if (!n || n > ORDER_MAX) return false;
  char t[ORDER_MAX + 1], head[TEXT_MAX + 1];
  strcpy(t, text);
  clean(t);
  if (strcmp(t, text)) return false;
  // El número se gasta aunque no salga: nunca dos órdenes distintas con el mismo
  num_++;
  uint8_t full[32];
  mac(full, key_, "order", me_, node_, nullptr, nullptr, num_, t);
  snprintf(head, sizeof(head), "ADM %u %s", (unsigned)num_, t);
  build(out_, head, full, SHORT_SIG);
  pending_ = true;
  tries_ = 1;
  sentAt_ = now;
  if (!h_.send(h_.ctx, node_, out_)) tries_ = 0;  // no ha salido: se reintenta en tick()
  return true;
}

bool Client::onMessage(const char* from, const char* me, const char* text, uint32_t now) {
  if (st_ == State::Closed || !isAdm(text) || !sameCall(from, node_) || !sameCall(me, me_)) return false;
  char body[TEXT_MAX + 1];
  const char* sig;
  uint8_t full[32];
  if (!splitSig(text, body, sig)) return false;
  if (!strncmp(body, OPENED, sizeof(OPENED) - 1)) {
    const char* b = body + sizeof(OPENED) - 1;
    if (st_ != State::Opening || !Crypto::b64Decode(b, strlen(b), nB_, NONCE)) return false;
    mac(full, k_, "opened", node_, me_, nA_, nB_, 0, nullptr);
    if (!check(full, sig, LONG_SIG)) return false;
    sessionKey(key_, k_, me_, node_, nA_, nB_);
    Crypto::wipe(k_, 32);
    st_ = State::Open;
    num_ = 0;
    pending_ = false;
    at_ = now;
    h_.event(h_.ctx, Event::Opened, 0, "");
    return true;
  }
  int num;
  const char* r;
  if (st_ != State::Open || !pending_ || !splitNum(body, true, num, r) || num != num_) return false;
  mac(full, key_, "reply", node_, me_, nullptr, nullptr, num, r);
  if (!check(full, sig, SHORT_SIG)) return false;
  pending_ = false;
  at_ = now;
  char t[TEXT_MAX + 1];
  strcpy(t, r);
  h_.event(h_.ctx, Event::Reply, (uint8_t)num, t);
  return true;
}

uint32_t Client::leftMs(uint32_t now) const {
  uint32_t e = now - at_;
  return st_ == State::Open && e < IDLE_MS ? IDLE_MS - e : 0;
}

void Client::resend(uint32_t now) {
  sentAt_ = now;
  if (h_.send(h_.ctx, node_, out_)) tries_++;
}

void Client::tick(uint32_t now) {
  if (waiting()) {
    if (now - sentAt_ < RETRY_MS) return;
    if (tries_ < SENDS && now - at_ < IDLE_MS) {
      resend(now);
      return;
    }
    if (st_ == State::Opening) {
      close();
      h_.event(h_.ctx, Event::OpenFailed, 0, "");
      return;
    }
    // Puede que se ejecutara y se perdiese la respuesta. La siguiente orden lleva otro número,
    // y el nodo solo admite el que toca: si no llegó, hay que abrir otra sesión
    uint8_t n = num_;
    close();
    h_.event(h_.ctx, Event::Lost, n, "");
    return;
  }
  if (st_ == State::Open && !leftMs(now)) {
    close();
    h_.event(h_.ctx, Event::Expired, 0, "");
  }
}

void Client::close() {
  Crypto::wipe(k_, 32);
  Crypto::wipe(key_, 32);
  st_ = State::Closed;
  pending_ = false;
  num_ = tries_ = 0;
}

}  // namespace AdmLink
