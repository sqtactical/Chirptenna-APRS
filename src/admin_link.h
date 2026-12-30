// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
// Administración por radio: la sesión firmada. Las órdenes van EN CLARO, con una firma detrás; no
// se cifra nada. Formato completo en doc/admin-radio.md.
//
//   administrador -> nodo   ADM abrir sesion <nA> SIG <firma de 128 bits>
//   nodo -> administrador   ADM sesion abierta <nB> SIG <firma de 128 bits>
//   administrador -> nodo   ADM 1 set power 10 SIG <firma de 64 bits>
//   nodo -> administrador   ADM R1 A PRUEBA 10 min power=10 SIG <firma de 64 bits>
//
// nA y nB son números de un solo uso (64 bits): nB, al azar; nA, una cuenta que siempre sube (32 bits)
// y 32 bits al azar. El nodo no hace caso de una cuenta ya usada: grabar aperturas no sirve ni para
// hacerle transmitir. La clave de la sesión sale de los dos y
// del secreto que comparten las dos claves X25519, así que nada de una sesión vale en otra.
// Los textos «abrir sesion» y «sesion abierta» son parte del formato: no se traducen.
//
// C++ sin nada de Arduino: se prueba en el PC, con un atacante, en tools/prueba_admin.py.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace AdmLink {

static const size_t CALL_LEN = 10;     // "EA1ABC-15" + 0
static const size_t TEXT_MAX = 67;     // texto de un mensaje APRS
static const size_t ORDER_MAX = 43;    // orden o respuesta: 67 - "ADM R99 " - " SIG " - firma
static const uint8_t LAST_N = 99;      // órdenes por sesión; después hay que abrir otra
static const uint32_t IDLE_MS = 180000;   // la sesión caduca sin órdenes válidas
static const uint32_t PENDING_MS = IDLE_MS;  // sesión contestada y aún sin su primera orden
// Una copia que llega antes es el eco de un digi, no un reintento
static const uint32_t ECHO_MS = 12000;
// Más que la ventana de duplicados de los digis (30 s): si no, no repetirían el reintento
static const uint32_t RETRY_MS = 35000;
static const uint8_t SENDS = 4;
static const uint8_t OPENS_MAX = 12;   // aperturas contestadas por cada 10 min

// ¿Es de la administración? (para que no salga como un mensaje normal)
bool isAdm(const char* text);

// Secreto común a partir del X25519 de las dos claves. Lleva dentro quién manda y quién obedece
bool deriveKey(uint8_t k[32], const uint8_t myPriv[32], const uint8_t peerPub[32], const uint8_t adminPub[32],
               const uint8_t nodePub[32]);

typedef void (*RandomFn)(uint8_t* out, size_t n);
typedef bool (*SendFn)(void* ctx, const char* to, const char* text);  // un mensaje APRS sin número

// ---------------------------------------------------------------- el que obedece
class Node {
 public:
  struct Hooks {
    void* ctx;
    RandomFn random;
    SendFn send;
    // Clave común con ese administrador; false si no lo es (o la administración está apagada)
    bool (*keyFor)(void* ctx, const char* call, uint8_t k[32]);
    // Ejecuta la orden y escribe la respuesta (hasta ORDER_MAX letras)
    void (*run)(void* ctx, const char* from, const char* order, char* reply, size_t n);
    // ¿Sigue siendo administrador? Se mira en cada orden: quitarlo corta también su sesión
    bool (*allowed)(void* ctx, const char* call);
    // ¿Es esa cuenta mayor que la última de ese administrador? Si lo es, la deja apuntada
    bool (*fresh)(void* ctx, const char* call, uint32_t count);
  };
  void begin(const Hooks& h);
  // Mensaje "ADM ..." para nosotros. true si era una firma válida
  bool onMessage(const char* from, const char* me, const char* text, uint32_t now);
  void close();
  bool active(uint32_t now) const;
  const char* peer() const { return s_.call; }

 private:
  struct Session {
    bool used = false;
    char call[CALL_LEN] = "", me[CALL_LEN] = "";
    uint8_t key[32];
    uint8_t nA[8], nB[8];
    uint8_t last = 0;             // último número gastado
    uint8_t resends = 0;          // veces que se ha repetido la última respuesta
    uint32_t at = 0, repliedAt = 0;
    char reply[TEXT_MAX + 1] = "";
  };
  bool open(const char* from, const char* me, const char* nonce, const char* sig, uint32_t now);
  bool order(Session& s, bool fresh, int num, const char* text, const char* sig, uint32_t now);
  bool again(Session& s, uint32_t now);
  Hooks h_{};
  const Session empty_{};
  Session s_;        // la activa
  Session p_[3];     // contestadas, a la espera de su primera orden: no molestan a la activa
  uint32_t winAt_ = 0;
  uint8_t winN_ = 0;
};

// ---------------------------------------------------------------- el que manda
class Client {
 public:
  enum class State : uint8_t { Closed, Opening, Open };
  enum class Event : uint8_t { Opened, OpenFailed, Reply, Lost, Expired };
  struct Hooks {
    void* ctx;
    RandomFn random;
    SendFn send;
    void (*event)(void* ctx, Event e, uint8_t num, const char* text);
    uint32_t (*counter)(void* ctx);  // siempre mayor que la anterior, también tras apagarse
  };
  void begin(const Hooks& h) { h_ = h; }
  bool open(const char* me, const char* node, const uint8_t k[32], uint32_t now);
  bool order(const char* text, uint32_t now);  // una cada vez
  bool onMessage(const char* from, const char* me, const char* text, uint32_t now);
  void tick(uint32_t now);
  void close();
  State state() const { return st_; }
  bool waiting() const { return st_ == State::Opening || pending_; }
  uint8_t tries() const { return tries_; }
  const char* node() const { return node_; }
  uint32_t leftMs(uint32_t now) const;

 private:
  void resend(uint32_t now);
  Hooks h_{};
  State st_ = State::Closed;
  char me_[CALL_LEN] = "", node_[CALL_LEN] = "";
  uint8_t k_[32], key_[32], nA_[8], nB_[8];
  uint8_t num_ = 0, tries_ = 0;
  bool pending_ = false;
  char out_[TEXT_MAX + 1] = "";
  uint32_t sentAt_ = 0, at_ = 0;
};

}  // namespace AdmLink
