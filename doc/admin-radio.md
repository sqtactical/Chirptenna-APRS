# Administración por radio

*English summary at the end.*

Un equipo Chirptenna (el **administrador**) puede consultar y ajustar otro (el **nodo**) con mensajes APRS normales.
Las órdenes van **en claro y firmadas**: cualquiera puede leer qué se ha pedido y quién, y nadie más puede pedirlo.
No se cifra nada, y este documento es público para que cualquiera pueda entender y comprobar lo que sale al aire.

Firmware 0.3.0 o posterior. El código está en `src/admin_link.*` (sesión y firma), `src/admin.cpp` (órdenes),
`src/crypto.*` y `src/vault*` (claves). `python tools/prueba_admin.py` lo prueba en el PC, con un atacante incluido.

## Antes de nada

- El nodo trae la administración **apagada**. No se puede encender con el PIN de fábrica (123456).
- Cada equipo crea su par de claves X25519. La privada no sale de él.
- Hacen falta las dos públicas: la del administrador en el nodo y la del nodo en el administrador. Solo se añaden por
  USB o Bluetooth, nunca por radio ni por WiFi. Caben 4 administradores y 12 nodos.
- La **huella** (12 letras) sirve para comparar claves de viva voz: los primeros 60 bits de SHA-256 de la clave pública,
  en base 32 con `0123456789ABCDEFGHJKMNPQRSTVWXYZ`.

## Los mensajes

Todos son mensajes APRS sin número (sin acuse), de 67 letras como mucho. A es el administrador y B el nodo.

| Paso | Mensaje | Firma |
|---|---|---|
| A → B | `ADM abrir sesion <nA> SIG <firma>` | 128 bits |
| B → A | `ADM sesion abierta <nB> SIG <firma>` | 128 bits |
| A → B | `ADM <n> <orden> SIG <firma>` | 64 bits |
| B → A | `ADM R<n> <respuesta> SIG <firma>` | 64 bits |

- `nA`: 8 bytes. Los 4 primeros son un contador (el más significativo delante) que el administrador guarda y que sube en
  cada apertura; los otros 4 son al azar. `nB`: 8 bytes al azar, de un solo uso.
- Números y firmas, en base64 para URL sin relleno: 11 letras para 8 bytes y 22 para 16.
- `<n>`: de 1 a 99, sin ceros delante. Empieza en 1 y va de uno en uno: el nodo solo acepta el siguiente. Después de 99
  hay que abrir otra sesión.
- Orden y respuesta: 43 letras como mucho, sin `|`, `~` ni `{`.
- Los textos «abrir sesion» y «sesion abierta» son parte del formato y no se traducen.

## La firma

HMAC-SHA256 recortado a los primeros bytes. Cada texto va con su byte 0 final.

```
secreto = X25519(privada propia, pública del otro)
K       = HMAC(secreto, "CHIRP-ADM2\0" "key\0" pública_A pública_B)
MAC(clave, qué, de, para, nA?, nB?, n?, texto?) =
          HMAC(clave, "CHIRP-ADM2\0" qué\0 de\0 para\0 [nA] [nB] [n (1 byte) texto\0])
Ks      = MAC(K, "session", A, B, nA, nB)
```

`de` y `para` son los indicativos con SSID, en mayúsculas. Las cadenas de cada mensaje (`qué`) están en
`src/admin_link.cpp`. Una clave pública que dé un secreto de todo ceros se rechaza.

Lo que esto impide:

- **Hacerse pasar por otro**: sin la clave privada no hay firma válida, aunque se use su indicativo.
- **Repetir lo grabado**: cada sesión depende de los dos números, y cada orden, de uno que no vuelve. El nodo guarda el
  último contador de cada administrador y no contesta a una apertura que lo repita o vaya por detrás, ni siquiera tras
  reiniciarse: repetir grabaciones no le hace transmitir ni deja fuera al administrador.
- **Aprovechar una sesión abierta**: cada orden lleva su firma. Tener la sesión abierta no sirve a nadie más.
- **Echar al administrador**: una petición de apertura no cierra la sesión en curso hasta que llega su primera orden bien firmada.

Lo que **no** impide: que alguien lea las órdenes, o que tape la frecuencia. Tampoco protege si te roban el equipo:
quítalo de los demás en cuanto lo sepas (`admin del`, o por USB o Bluetooth).

## Tiempos

- La sesión caduca a los 3 minutos sin órdenes, y la primera tiene que llegar en ese plazo. Solo hay una a la vez. El nodo
  contesta a 12 aperturas cada 10 minutos como mucho.
- Sin respuesta, el administrador repite el mismo mensaje cada 35 s, hasta 4 envíos. El nodo no ejecuta dos veces la
  misma orden: repite la respuesta, 3 veces como mucho.
- Quitar a un administrador vale al momento, también para la sesión que tenga abierta.

## Órdenes

| Orden | Qué hace |
|---|---|
| `status`, `heard`, `ping` | Estado, oídas en directo con su señal, y cómo ha llegado este mensaje |
| `get X` | Valor de `power`, `mode`, `radio`, `comment`, `interval`, `telem`, `digi`, `wide1`, `widen`, `hops`, `gps`, `igate` |
| `log [n]` | Las últimas 8 órdenes recibidas |
| `beacon` | Baliza ahora |
| `block add X`, `block del X`, `block list [pág.]` | Lista negra del digi |
| `set comment …`, `set interval S`, `set telem on/off` | Se guardan al momento |
| `set power D`, `set mode digi/tracker/tracker_digi`, `digi on/off`, `set wide1/widen/gps/igate on/off`, `set hops N` | **A prueba 10 minutos** |
| `set radio FREQ BW SF CR` | **A prueba 5 minutos**. El administrador cambia también, para seguirlo |
| `ok`, `cancel` | Guarda o deshace lo que está a prueba |
| `admin list`, `admin del X` | Administradores. Ni a uno mismo, ni al último, ni al primero de la lista (ese, solo por USB o Bluetooth) |
| `reboot`, `end` | Reinicia; cierra la sesión |

Lo que está a prueba no se guarda hasta el `ok`: si no llega, o si el equipo se reinicia, vuelve a lo de antes.

Por radio no se tocan nunca las claves, el PIN, la contraseña WiFi, el indicativo, los umbrales de batería ni el
firmware. Tampoco se puede poner «solo escucha» ni borrar la configuración.

## Preguntas sin sesión

Cualquiera puede preguntar, con un mensaje APRS normal. No abren sesión ni cambian nada, y se apagan en la web.

| Pregunta | Respuesta | Espera |
|---|---|---|
| `?APRSS` | Estado: modo, versión, batería, repetidos por hora y tiempo en marcha | 30 s, 20 por hora |
| `?APRSD` | Estaciones oídas en directo | la misma |
| `?PING?` | Si ha llegado directo o por qué digi, con la señal | 10 s, 60 por hora |

Solo se contestan las que llegan por radio.

## Ejemplo para comprobar otra implementación

```
privada de A  00 01 02 … 1f            pública  j0DFrbaPJWJK5bIU6nZ6bslNgp09e14a0bpvPiE4KF8
privada de B  40 41 42 … 5f            pública  eaYx7t4b-cmPEgMs3q3Q56B5OY_HhriMyEbsia-FpRo
K             e8be17ce0fbd9e1386570debe7d01078daa5098d3ccbe357a2e635ac7aa3640d
```

---

## English summary

Orders between two Chirptenna devices travel as plain APRS messages, **signed but never encrypted**: anyone can read
them, only a listed administrator can issue them. X25519 key agreement gives a shared secret; each session mixes in
a counter that never goes back and one-time random numbers, and every order carries an increasing number and a truncated HMAC-SHA256 (128 bits to
open the session, 64 bits per order). Settings that could cut the node off are applied on trial and revert by
themselves unless confirmed with `ok`. Keys, PIN, WiFi password, callsign and firmware can never be changed by
radio. The feature is off by default. The exact byte layout is in *La firma* above and in `src/admin_link.cpp`.
