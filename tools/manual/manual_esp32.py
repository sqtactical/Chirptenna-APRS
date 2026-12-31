# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 sqtactical y colaboradores de Chirptenna APRS
"""Genera el manual ESP32 (manual/manual-esp32.tex y manual-esp32-en.tex) a partir del de nRF52.

Todo lo común (botón, pantalla, modos, SOS, monitor…) sale del manual nRF52, así que basta con
mantener ese: este script cambia la portada, la instalación y lo propio de ESP32 (WiFi, iGate,
KISS TCP y API) y añade sus pantallas. Si una frase de referencia del manual nRF52 cambia, el
script lo dice y se para: ajusta aquí el texto que busca.

    python tools/manual/manual_esp32.py
"""
import io
import os
import re
import sys

RAIZ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAN = os.path.join(RAIZ, "manual")

PLACAS = [  # (nombre del firmware, descripción ES, descripción EN)
    ("heltec\\_v1 / v2 / v2\\_1", "Heltec WiFi LoRa 32 V1, V2 y V2.1 (SX127x)", "Heltec WiFi LoRa 32 V1, V2 and V2.1 (SX127x)"),
    ("heltec\\_v3", "Heltec WiFi LoRa 32 V3 (SX1262)", "Heltec WiFi LoRa 32 V3 (SX1262)"),
    ("heltec\\_v4", "Heltec WiFi LoRa 32 V4 (SX1262 con amplificador)", "Heltec WiFi LoRa 32 V4 (SX1262 with amplifier)"),
    ("tlora\\_v1 / v1\\_3 / v2 / v2\\_1\\_16", "LilyGO T-LoRa y T3 V1–V2.1 (SX127x)", "LilyGO T-LoRa and T3 V1–V2.1 (SX127x)"),
    ("tlora\\_v2\\_1\\_18", "LilyGO T3 V2.1 1.8 (SX1280, 2,4 GHz)", "LilyGO T3 V2.1 1.8 (SX1280, 2.4 GHz)"),
    ("tlora\\_t3s3\\_v1", "LilyGO T3-S3 (SX1262, SX127x, SX1280 o LR1121)", "LilyGO T3-S3 (SX1262, SX127x, SX1280 or LR1121)"),
    ("tbeam / tbeam\\_v07", "LilyGO T-Beam v1.x y v0.7 (GPS)", "LilyGO T-Beam v1.x and v0.7 (GPS)"),
    ("tbeam\\_s3\\_core / t\\_beam\\_1w", "LilyGO T-Beam S3 Core y T-Beam 1W (GPS)", "LilyGO T-Beam S3 Core and T-Beam 1W (GPS)"),
    ("nano\\_g1 / nano\\_g1\\_explorer", "B\\&Q Nano G1 y Nano G1 Explorer", "B\\&Q Nano G1 and Nano G1 Explorer"),
    ("station\\_g1 / g2 / g3", "B\\&Q Station G1, G2 y G3", "B\\&Q Station G1, G2 and G3"),
    ("rak11200 / rak3312", "RAK WisBlock RAK11200 y RAK3312", "RAK WisBlock RAK11200 and RAK3312"),
    ("thinknode\\_m2", "Elecrow ThinkNode M2", "Elecrow ThinkNode M2"),
    ("heltec\\_wireless\\_paper", "Heltec Wireless Paper (SX1262, e-ink de 2,13'')", "Heltec Wireless Paper (SX1262, 2.13'' e-ink)"),
    ("heltec\\_wireless\\_tracker / \\_v2", "Heltec Wireless Tracker V1.1 y V2 (GPS, color de 0,96'')", "Heltec Wireless Tracker V1.1 and V2 (GPS, 0.96'' colour)"),
    ("heltec\\_vision\\_master\\_t190", "Heltec Vision Master T190 (color de 1,9'')", "Heltec Vision Master T190 (1.9'' colour)"),
    ("t-deck", "LilyGO T-Deck (teclado, bola y color de 2,8'')", "LilyGO T-Deck (keyboard, trackball, 2.8'' colour)"),
    ("tlora-pager", "LilyGO T-LoRa Pager (teclado, rueda y color de 2,33'')", "LilyGO T-LoRa Pager (keyboard, wheel, 2.33'' colour)"),
    ("eora\\_s3 / eora\\_hub", "CDEBYTE EoRa-S3 y EoRa Hub", "CDEBYTE EoRa-S3 and EoRa Hub"),
    ("icarus / dreamcatcher", "Icarus y Othernet Dreamcatcher", "Icarus and Othernet Dreamcatcher"),
    ("bpi\\_picow\\_s3 / link32\\_s3\\_v1", "Banana Pi PicoW-S3 y Link32 S3", "Banana Pi PicoW-S3 and Link32 S3"),
    ("nugget\\_s3\\_lora / seeed\\_xiao\\_s3", "Nugget S3 LoRa y Seeed XIAO ESP32-S3", "Nugget S3 LoRa and Seeed XIAO ESP32-S3"),
]


def tabla_placas(lang):
    i = 1 if lang == "es" else 2
    filas = "\n".join(f"{p[0]} & {p[i]} \\\\" for p in PLACAS)
    cab = ("Firmware (\\texttt{chirptenna-aprs-…})", "Placa") if lang == "es" else ("Firmware (\\texttt{chirptenna-aprs-…})", "Board")
    return ("\\begin{center}\n\\small\n\\begin{tabularx}{\\linewidth}{>{\\ttfamily\\footnotesize}p{6.2cm} L}\n"
            "\\toprule\n\\normalfont\\bfseries " + cab[0] + " & \\bfseries " + cab[1] + " \\\\\n\\midrule\n"
            + filas + "\n\\bottomrule\n\\end{tabularx}\n\\end{center}\n")


# ================================================================== castellano
ES = {}
ES["instalar"] = r"""\capitulo{Instalar el firmware}{FLASHEO}
\label{sec:flasheo}

\dice{flasheo}{Instalar el firmware se llama \emph{flashear}. En las ESP32 se hace desde la propia web,
con el navegador: eliges la placa, pulsas un botón y escoges el puerto. Sirve igual para la primera
vez que para actualizar.}

\subsection{Elige tu placa}
Son las placas comerciales de Meshtastic con ESP32 o ESP32-S3 y pantalla OLED, e-ink o a color, con \textbf{el mismo
pinout}: elige el mismo nombre que en Meshtastic.
@@PLACAS@@
Cada placa tiene el firmware en \textbf{español} y en \textbf{inglés}; en la web se elige con
\web{Idioma del equipo}. Los ficheros \texttt{.factory.bin} están también en las \emph{releases} de
GitHub.

Si hay una versión de prueba más nueva, debajo del idioma sale \web{Versión del firmware}: deja
\emph{Estable}, o elige \emph{Beta} para probar antes lo nuevo, sabiendo que puede tener fallos. Se
instala igual y conserva la configuración; para volver, elige \emph{Estable} e instala otra vez.

Las placas de \textbf{ESP32 original} (Heltec V1, V2 y V2.1; T-LoRa y T3 hasta la V2.1; T-Beam v0.7 y
v1.x; Nano G1, Station G1 y RAK11200) tienen también \textbf{Bluetooth clásico}. Las ESP32-S3 solo
tienen Bluetooth LE.

\begin{nota}
Las placas con \textbf{PMU} (los T-Beam) dan corriente a la radio y al GPS a través de ella: el
firmware la enciende sola. La \textbf{Heltec V4} lleva un amplificador detrás del chip, así que sale
más potencia de la que pones en la web: empieza bajo.
\end{nota}

\subsection{Instalar o actualizar desde la web}
\begin{center}\includegraphics[width=0.88\linewidth]{web/esp-web-flash}\end{center}
\begin{enumerate}
  \item Conecta la placa por USB con un cable \emph{de datos}. Si estaba conectada a la web, pulsa antes
        \boton{Desconectar}.
  \item En la pestaña \web{1 · Instalar}, elige tu placa y el idioma, y pulsa \boton{Instalar firmware}.
  \item El navegador te pide el puerto: elige el de la placa (\emph{USB JTAG/serial}, \emph{CP210x} o
        \emph{CH340}, según la placa) y pulsa \emph{Conectar}.
  \item Pulsa \emph{Install}. Si te ofrece \emph{Erase device}, \textbf{déjalo sin marcar} para
        conservar la configuración. La barra tarda alrededor de un minuto.
  \item Al acabar, la placa se reinicia sola. Ve a \web{2 · Configurar}.
\end{enumerate}

\begin{consejo}
Si el navegador no ve la placa, \textbf{mantén pulsado el botón BOOT} (en las Heltec se llama PRG)
mientras la enchufas, suelta y vuelve a pulsar \boton{Instalar firmware}. En Windows, las placas con
chip CP210x o CH340 pueden necesitar su controlador.
\end{consejo}

\begin{aviso}
\textbf{Erase device} borra la memoria entera, configuración incluida. Úsalo solo si el equipo no
arranca bien tras actualizar, y exporta antes la configuración (\boton{Exportar JSON}).
\end{aviso}

\subsection{Sin la web}
Con \texttt{esptool} se graba la imagen entera en la dirección 0:
\begin{center}\small\texttt{esptool.py write\_flash 0x0 chirptenna-aprs-<placa>.factory.bin}\end{center}

\subsection{¿Vienes de Meshtastic?}
Elige \textbf{la misma placa} que en Meshtastic: el pinout es idéntico. La configuración de Meshtastic
no se conserva; para volver, flashea Meshtastic con su propio instalador web.

"""

ES["red"] = r"""% ==================================================================
\capitulo{WiFi, iGate y red}{WIFI E IGATE}
\label{sec:red}

\dice{portatil}{Las ESP32 tienen WiFi. Con él el equipo puede hacer de \textbf{iGate}: el puente entre
la radio y \textbf{APRS-IS}, la red de internet que alimenta \texttt{aprs.fi}. Funciona a la vez que el
modo que tengas: un tracker, un digi o un equipo en solo escucha pueden ser también iGate.}

\subsection{El iGate va aparte}
El iGate \textbf{no es un quinto modo}: es una función aparte que se suma a lo que ya hace el equipo.
Activarlo o quitarlo no cambia el modo, ni el path, ni las balizas, ni lo que repite el digi; y cambiar
de modo no lo toca. Tampoco necesita GPS. Si se cae el WiFi o APRS-IS, el equipo sigue con lo suyo por
radio y el iGate se vuelve a conectar solo.
\begin{center}\small
\begin{tabularx}{\linewidth}{>{\bfseries}p{2.6cm} L L}
\toprule
Modo & Qué hace el equipo por radio & Qué añade el iGate \\ \midrule
Tracker & Sus balizas & Sube lo que oye y tus balizas; baja mensajes \\
Digipeater & Repite a los demás y su baliza & Sube lo que oye (una vez, aunque lo repita); baja mensajes \\
Tracker + Digi & Las dos cosas & Igual que los dos de arriba \\
Solo escucha & Nada: no transmite & Sube lo que oye y la baliza del iGate, solo por internet. No baja
  mensajes: para eso tendría que transmitir \\ \bottomrule
\end{tabularx}
\end{center}

\subsection{Configurarlo en la web}
\begin{center}\includegraphics[width=0.88\linewidth]{web/esp-web-config}\end{center}
Con una placa ESP32 conectada, la pestaña \web{2 · Configurar} enseña la tarjeta \web{WiFi e iGate}.
Arriba, una línea con el estado en vivo: la IP y el nombre en la red, la señal del WiFi, si el iGate
está validado y cuántos paquetes ha subido y bajado. Los cambios se aplican al guardar, sin reiniciar.

\begin{center}\small
\begin{tabularx}{\linewidth}{>{\bfseries\raggedright\arraybackslash}p{4.2cm} L}
\toprule
Campo & Qué es \\ \midrule
WiFi, Red y Contraseña & Tu red WiFi. Solo de \textbf{2,4 GHz}: las ESP32 no usan 5 GHz. La contraseña
  no vuelve a la web (sale como asteriscos); si no la tocas, se conserva. \\
iGate APRS-IS & Activa el iGate. Necesita el WiFi y un indicativo válido. \\
Passcode APRS-IS & Número que sale de tu indicativo (sin SSID) con cualquier generador de passcode
  APRS-IS. Con \texttt{-1} el iGate solo recibe: APRS-IS no acepta lo que suba. \\
Servidor & \texttt{rotate.aprs2.net} de fábrica, que te manda al servidor libre más cercano. El
  puerto (14580) está en el modo avanzado. \\
Filtro (avanzado) & Qué más te manda APRS-IS, por ejemplo \texttt{m/20}: todo lo de 20~km alrededor.
  No hace falta para los mensajes: APRS-IS ya te manda los de las estaciones que has subido tú. \\
Radio → Internet & Sube lo que oye por radio. \\
Internet → radio & Baja a radio los mensajes para estaciones oídas por radio en los últimos 30~min. \\
Baliza del iGate & Si el equipo está en \emph{solo escucha}, manda a APRS-IS (no por radio) su
  posición con el símbolo de iGate cada 20~min (10 como mínimo), para que salga en el mapa. En los
  modos que transmiten no hace falta: su propia baliza ya sube por el iGate. \\
Comentario del iGate & El texto de esa baliza. \\ \bottomrule
\end{tabularx}
\end{center}

\begin{aviso}
Para pasar mensajes de internet a la radio, el iGate \textbf{transmite}: necesita licencia e
indicativo, como cualquier otro modo. En solo escucha nunca transmite, ni siquiera eso.
\end{aviso}

\subsection{Qué sube y qué baja}
\begin{itemize}
  \item \textbf{Sube} cada paquete que oye por radio, una sola vez aunque le llegue repetido por varios
        digis (30~s), y marcado como oído por tu iGate (\texttt{qAR}). No sube los que ya vienen de
        internet (\texttt{TCPIP}) ni los que piden no subirse (\texttt{NOGATE}, \texttt{RFONLY}).
  \item \textbf{Sube también lo tuyo}: tus balizas, mensajes y SOS llegan a APRS-IS aunque no haya
        otro iGate cerca.
  \item \textbf{Baja} solo mensajes, y solo para estaciones que ha oído por radio en los últimos
        30~minutos y cuyo remitente no está al alcance de la radio. Salen en el formato
        \emph{third-party} de APRS, con 5~s como mínimo entre uno y otro, para no saturar el canal.
  \item Los mensajes \textbf{para ti} que lleguen por internet salen en la pantalla igual que los de
        radio, con su acuse.
\end{itemize}

\subsection{En la pantalla}
\begin{center}
\begin{tabular}{ccc}
\includegraphics[width=0.3\linewidth]{oled/esp-inicio-red} &
\includegraphics[width=0.3\linewidth]{oled/esp-inicio-conectando} &
\includegraphics[width=0.3\linewidth]{oled/esp-sistema-wifi} \\[-1mm]
{\small WiFi e iGate conectados} & {\small iGate conectando} & {\small página Sistema} \\
\end{tabular}
\end{center}
En la barra de arriba salen dos recuadros junto al del modo: el del \textbf{WiFi} (ondas) y el del
\textbf{iGate} (una \texttt{I}). \textbf{Relleno}: conectado (el iGate, además, validado en APRS-IS).
\textbf{Solo el contorno}: conectando. Si no salen, están desactivados. En la página \emph{Sistema}, la
tercera línea va alternando cada 3~s el Bluetooth, la IP del WiFi y el estado del iGate.

\subsection{Apps por la red: TNC KISS por TCP}
Con \web{TNC KISS por TCP} (desmarcado de fábrica), el equipo hace de módem por la red en el
\textbf{puerto 8001}, para dos programas a la vez: APRSdroid (\emph{Preferencias → Conexión}:
protocolo KISS, conexión TCP/IP), Xastir, YAAC, PinPoint APRS… Pon la IP que sale en la web o en la
página Sistema, o el nombre \texttt{chirptenna-xxxx.local} (las 4 últimas cifras son las del nombre
Bluetooth). Lo que mandan respeta las mismas reglas que el equipo: sin indicativo, en solo escucha o la batería baja no sale nada.

Este protocolo no tiene clave: cualquiera de tu red puede transmitir por él. Márcalo solo en una red de confianza.

\subsection{Mandar mensajes desde otras webs: la API}
Con \web{API HTTP} (marcado de fábrica), cualquier programa o web de tu red puede usar el equipo:
\begin{center}\small
\begin{tabularx}{\linewidth}{>{\ttfamily\footnotesize}p{5.6cm} L}
\toprule
\normalfont\bfseries Petición & \bfseries Qué hace \\ \midrule
GET /api/status & Estado del equipo, en el mismo JSON que la web \\
POST /api/msg \{"to","text"\} & Manda un mensaje APRS por radio (y por APRS-IS si el iGate está activo) \\
POST /api/raw \{"tnc2"\} & Manda un paquete en formato TNC2; el origen tiene que ser tu indicativo (con cualquier SSID) \\ \bottomrule
\end{tabularx}
\end{center}
Por ejemplo:
\begin{center}\small\texttt{curl -X POST http://192.168.1.50/api/msg -H 'X-API-Key: CLAVE' -d '\{"to":"EA1ABC-7","text":"hola"\}'}\end{center}
Admite peticiones desde otras webs (CORS), así que una página como un receptor SDR web puede añadir un
botón que mande mensajes por tu equipo.

\begin{peligro}
Cada petición lleva una clave en la cabecera \texttt{X-API-Key}: la \web{Clave de la WiFi y de la API}. La crea cada
equipo y sale en la web, en \emph{Seguridad}, conectando por USB o Bluetooth; puedes poner otra en modo avanzado. Quien
falla 5 veces seguidas espera un minuto. En tu red va sin cifrar. No abras el puerto 80 del equipo a internet.
\end{peligro}

\subsection{La app de Android por WiFi}
La app de Chirptenna para Android (en las \emph{releases} de GitHub) se conecta por Bluetooth o,
con las placas ESP32, \textbf{por WiFi}: el equipo y el móvil en la misma red, con \web{API HTTP}
marcado. En la app, \emph{Config → Conexión → WiFi}, pon la IP del equipo (la de la web o la página
Sistema) y su clave; si antes la conectas por Bluetooth, apunta las dos sola. Por WiFi no se administran otros nodos.
Va por el \textbf{puerto 81} (WebSocket, \texttt{ws://<ip>:81/}) con el mismo protocolo que la web, y
admite dos apps a la vez.

\subsection{El configurador web por WiFi}
En la web, el botón \textbf{Conectar WiFi} abre el configurador sin cable ni Bluetooth, para cambiar
ajustes, ver el monitor y mandar mensajes. Hace falta lo mismo que con la app: el equipo en la misma red
que el ordenador o el móvil y la \textbf{API HTTP} activada. Pon la IP del equipo (o su nombre
\texttt{.local}) y su clave (si antes lo conectas por USB o Bluetooth, la web la apunta sola). Chrome pide permiso para acceder a la \textbf{red local}:
acéptalo. El firmware no se instala por WiFi: para eso, USB.

"""

ES_REP = [
    ("% Manual de usuario de Chirptenna LoRa APRS.",
     "% Manual de usuario de Chirptenna LoRa APRS para ESP32. GENERADO por tools/manual/manual_esp32.py\n"
     "% a partir de manual.tex: no lo edites a mano."),
    ("{Manual de usuario · firmware 0.3.0}", "{Manual de usuario · ESP32 · firmware 0.3.0}"),
    ("Se vuelve a encender con el botón o con RESET.",
     "Se vuelve a encender con el botón o con RESET (las T-Beam, con PWR)."),
    ("{Tracker, digipeater y receptor APRS para placas nRF52840\\\\con el mismo pinout que Meshtastic}",
     "{Tracker, digipeater, receptor e iGate APRS para placas ESP32 y ESP32-S3\\\\con el mismo pinout que Meshtastic}"),
    ("{Firmware \\textbf{en fase de pruebas}: ya funciona en placas reales. Si algo falla, cuéntalo en\\\\",
     "{Versión ESP32 \\textbf{en desarrollo}: aún no se ha probado en todas las placas. Si algo falla, cuéntalo en\\\\"),
    ("pdftitle={Chirptenna LoRa APRS · Manual de usuario}", "pdftitle={Chirptenna LoRa APRS · Manual de usuario ESP32}"),
    ("""\\textbf{Chirptenna LoRa APRS} es un firmware para placas con el microcontrolador \\textbf{nRF52840}
(RAK4631, Pro Micro DIY, RAK3401…) y una radio LoRa.""",
     """\\textbf{Chirptenna LoRa APRS} es un firmware para placas con el microcontrolador \\textbf{ESP32} o
\\textbf{ESP32-S3} (Heltec, LilyGO T-Beam y T3, Station G1–G3, RAK…) y una radio LoRa."""),
    ("""Todo se configura desde una página web, con el navegador, por \\textbf{USB o Bluetooth}. No hay que
instalar nada en el ordenador.""",
     """Todo se configura desde una página web, con el navegador, por \\textbf{USB o Bluetooth}. No hay que
instalar nada en el ordenador. Además, con WiFi, cualquiera de los cuatro puede hacer de \\textbf{iGate}:
subir a internet lo que oye y bajar a la radio los mensajes (capítulo~\\ref{sec:red})."""),
    ("  \\item Una placa nRF52840 con radio LoRa (ver la tabla del capítulo~\\ref{sec:flasheo}).",
     "  \\item Una placa ESP32 con radio LoRa y pantalla (ver la tabla del capítulo~\\ref{sec:flasheo})."),
    ("""  \\item Opcional: GPS (para tracker), pantalla OLED I2C de 0,96'' o 1,3'', batería LiPo, sensor
        BME280, BMP280 o BME680 para meteo.""",
     """  \\item Opcional: GPS (para tracker; los T-Beam y otras lo llevan), batería LiPo, sensor BME280,
        BMP280 o BME680 para meteo, y una red WiFi de 2,4 GHz para el iGate."""),
    ("""Bluetooth clásico, y
estas placas solo tienen Bluetooth LE; con él usa el KISS por USB, o el APRSdroid de NA7Q, que sí habla
Bluetooth LE.""",
     """Bluetooth clásico, y
las ESP32-S3 solo tienen Bluetooth LE. En las de \\textbf{ESP32 original} sí funciona: el equipo es también
un TNC KISS por \\textbf{Bluetooth clásico} (más abajo). En las S3, usa el \\textbf{KISS por TCP} (por WiFi,
capítulo~\\ref{sec:red}), el KISS por USB o el APRSdroid de NA7Q, que sí habla Bluetooth LE."""),
    ("""\\href{https://play.google.com/store/apps/details?id=org.aprsdroid.app}{\\textbf{APRSdroid oficial}} & Solo USB & Por Bluetooth solo habla Bluetooth clásico, que estas placas no tienen. \\\\ \\bottomrule""",
     """\\href{https://play.google.com/store/apps/details?id=org.aprsdroid.app}{\\textbf{APRSdroid oficial}} & Bluetooth clásico, WiFi o USB & Bluetooth clásico solo en las ESP32 originales (no en las S3); por WiFi con el KISS por TCP. \\\\ \\bottomrule"""),
    ("""  \\item \\textbf{Bluetooth}: solo aparece cuando hay un móvil u ordenador conectado.""",
     """  \\item \\textbf{Bluetooth}: solo aparece cuando hay un móvil u ordenador conectado. Detrás pueden
        salir los recuadros del \\textbf{WiFi} y del \\textbf{iGate} (capítulo~\\ref{sec:red})."""),
    ("""  \\item Estado del \\textbf{Bluetooth}: apagado, visible o conectado.""",
     """  \\item Estado del \\textbf{Bluetooth}: apagado, visible o conectado. Con WiFi, esta línea alterna
        cada 3~s con la IP del WiFi y el estado del iGate."""),
    ("No aparece la unidad USB & Cable de datos, no de carga. Las dos pulsaciones de RESET, rápidas. Otro puerto USB. \\\\",
     "La web no ve la placa al instalar & Cable de datos, no de carga. Mantén BOOT (PRG) al enchufar. Controlador CP210x o CH340 en Windows. \\\\"),
    ("Se queda colgado tras actualizar & Instala por \\texttt{.uf2} (capítulo~\\ref{sec:flasheo}). La configuración se conserva. \\\\ \\bottomrule",
     "No arranca bien tras actualizar & Exporta la configuración y vuelve a instalar marcando \\emph{Erase device}. \\\\\n"
     "El recuadro del WiFi se queda en contorno & Red y contraseña; la red tiene que ser de 2,4 GHz. Acércalo al router. \\\\\n"
     "El iGate no se valida & Revisa el passcode: es del indicativo sin SSID. Con \\texttt{-1} solo recibe. \\\\\n"
     "El iGate no baja mensajes & Marca \\web{Internet → radio} y comprueba que no estás en solo escucha. Solo baja los de estaciones oídas por radio. \\\\ \\bottomrule"),
    ("""Este firmware está \\textbf{en fase de pruebas}: ya se ha probado en placas nRF52840 reales y funciona,
pero aún puede tener fallos.""",
     """La versión ESP32 está \\textbf{en desarrollo}: se compila para todas estas placas, pero aún no se ha
probado en todas."""),
    ("""Icono Bluetooth: hay algo conectado.
\\end{chuleta}""",
     """Icono Bluetooth: hay algo conectado.\\\\
Recuadro WiFi / \\texttt{I}: relleno, conectado; contorno, conectando.
\\end{chuleta}"""),
    ("""\\textbf{1.ª vez}: doble RESET → arrastrar el \\texttt{.uf2}.\\\\
\\textbf{Después}: web → \\web{Actualizar firmware}.\\\\
La configuración se conserva.""",
     """Web → \\web{Instalar firmware}, la 1.ª vez y las siguientes.\\\\
Sin \\emph{Erase device} se conserva la configuración.\\\\
No la ve: BOOT al enchufar."""),
    ("\\{\"cmd\":\"dfu\"\\} & Entra en el bootloader \\\\",
     "\\{\"cmd\":\"dfu\"\\} & Modo descarga (ESP32-S3) o reinicio, para instalar \\\\"),
    ("""  \\item Bibliotecas: RadioLib (MIT), U8g2 (BSD-2), TinyGPSPlus (LGPL-2.1), ArduinoJson (MIT) y
        las de Adafruit.""",
     """  \\item Bibliotecas: RadioLib (MIT), U8g2 (BSD-2), TinyGPSPlus (LGPL-2.1), ArduinoJson (MIT),
        NimBLE-Arduino (Apache-2.0), XPowersLib (MIT) y ESP Web Tools (Apache-2.0) en la web."""),
]
# GPS a otra velocidad: solo hay placas ESP32 así
ES_REP.extend([('\\web{Baudios GPS} (modo avanzado) es la velocidad a la que habla el GPS: 9600 en casi todos. Si tu módulo\nusa otra, ponla ahí y reinicia el equipo.',
  '\\web{Baudios GPS} (modo avanzado) es la velocidad a la que habla el GPS: 9600 en casi todos. Si a esa\nvelocidad no entiende nada, el equipo prueba solo la de tu placa: 115200 en los Heltec Wireless Tracker y\n38400 en el T-LoRa Pager. Con el firmware 0.2.7 o anterior hay que ponerla a mano y reiniciar.'),
  ('\\emph{Esperando GPS} todo el rato & Cielo despejado, lejos de edificios. La primera posición puede tardar varios minutos. \\\\',
  '\\emph{Esperando GPS} todo el rato & Cielo despejado, lejos de edificios. La primera posición puede tardar varios minutos. En un Wireless Tracker o un T-LoRa Pager con la 0.2.7 o anterior, actualiza o cambia \\web{Baudios GPS}. \\\\')])
ES_REP.append(("""\\begin{nota}
Este es el manual de las placas \\textbf{nRF52840}. Las placas \\textbf{ESP32} tienen el suyo
(\\texttt{manual-esp32.pdf}), porque además llevan WiFi e iGate.
\\end{nota}

""", ""))
ES_REP.append(("Por WiFi se conecta solo con placas ESP32 (lo explica su manual); estas placas van por Bluetooth.", "Con estas placas también se conecta \\textbf{por WiFi}: apartado «La app de Android por WiFi» del capítulo~\\ref{sec:red}."))
ES_REP.append(("La nuestra, con chat, mapa y aviso de SOS. No usa KISS", "La nuestra, con chat, mapa y aviso de SOS; también por WiFi. No usa KISS"))
ES_REP.append(("\\subsubsection*{Apps recomendadas}", '\\subsubsection*{Bluetooth clásico (ESP32 original)}\nEn las placas de ESP32 original, con \\web{TNC KISS por Bluetooth} marcado, el equipo es además un TNC\nKISS por \\textbf{Bluetooth clásico} (perfil SPP, el puerto serie por Bluetooth), con el mismo nombre\n\\emph{EA1ABC-7 Chirptenna}. Así funcionan el \\textbf{APRSdroid oficial} y casi cualquier app de APRS de Android:\n\\begin{enumerate}\n  \\item En el móvil, \\emph{Ajustes → Bluetooth}: empareja el \\emph{EA1ABC-7 Chirptenna} (con el equipo recién encendido o tras pulsar su botón; acepta el código que salga).\n  \\item En APRSdroid, \\emph{Preferencias → Conexión}: protocolo \\emph{KISS}, conexión \\emph{Bluetooth\n        SPP}, y elige el \\emph{EA1ABC-7 Chirptenna}.\n\\end{enumerate}\nBluetooth LE y clásico funcionan a la vez: la web por LE y la app por SPP, por ejemplo. Lo que manda la\napp respeta las mismas reglas que con BLE-KISS.\n\n' + "\\subsubsection*{Apps recomendadas}"))
ES_REP.append(("\\textbf{El APRSdroid oficial no sirve por Bluetooth}", "\\textbf{El APRSdroid oficial y el Bluetooth}"))
ES_REP.extend([('\\subsection{Pantalla e-ink (LilyGO T-Echo)}', '\\subsection{Pantalla e-ink (Heltec Wireless Paper)}'), ("La T-Echo lleva una pantalla de \\textbf{tinta electrónica} (e-ink) de 1,54''.", "La Heltec Wireless Paper lleva una pantalla de \\textbf{tinta electrónica} (e-ink) de 2,13''."), ('refresco tarda medio segundo y, cada 20, hace', 'refresco tarda medio segundo y, cada 10, hace'), ('\\includegraphics[width=0.42\\linewidth]{eink/te-inicio}\\hspace{0.04\\linewidth}%\n\\includegraphics[width=0.42\\linewidth]{eink/te-estaciones}', '\\includegraphics[width=0.47\\linewidth]{eink/wp-inicio}\\hspace{0.03\\linewidth}%\n\\includegraphics[width=0.47\\linewidth]{eink/wp-estaciones}\\\\[2mm]\n\\includegraphics[width=0.47\\linewidth]{eink/wp-mensajes}\\hspace{0.03\\linewidth}%\n\\includegraphics[width=0.47\\linewidth]{eink/wp-sistema}'), ('con GPS, la velocidad, la altitud y el rumbo, con\nbrújula;', 'con GPS, la velocidad y el rumbo;'), ('En \\textbf{Estaciones oídas}, las últimas con su distancia y la hora.', 'En \\textbf{Estaciones oídas}, las últimas con su distancia, dirección y hora. En \\textbf{Mensajes}, el\núltimo entero (pulsación larga para el lector). En \\textbf{Sistema}, batería, radio, Bluetooth, WiFi,\niGate y tiempo encendido. La barra lleva los recuadros de WiFi e iGate, como en la OLED.')])
ES["color"] = r"""
\subsection{Pantallas a color}
\label{sec:color}
Llevan pantalla a color (TFT) la Heltec \textbf{Wireless Tracker} (V1.1 y V2: 0,96'', 160x80), la
Heltec \textbf{Vision Master T190} (1,9'', 320x170), la LilyGO \textbf{T-Deck} (2,8'', 320x240) y la
LilyGO \textbf{T-LoRa Pager} (2,33'', 480x222). Funciona como la OLED: se apaga tras el tiempo de
\web{Apagar pantalla tras} y se enciende con el botón (o con cualquier tecla). \emph{Brillo}, en el
menú, regula la luz; en el T-Deck y el Pager solo se enciende o se apaga. Lo que cambia:
\begin{itemize}
  \item \textbf{Inicio, estaciones oídas, mensajes y sistema} tienen su propio diseño para cada tamaño.
        Las demás páginas, el menú y los avisos son los de la OLED, ampliados.
  \item \textbf{Colores}: la etiqueta del modo es verde en tracker, ámbar en digi, cian en tracker y
        digi, azul si no transmite y roja con la batería baja. Cada estación oída lleva un punto con su
        señal: verde por encima de $-$100~dBm, ámbar hasta $-$112~dBm y rojo por debajo. La batería va en
        verde, ámbar (por debajo del 40~\%) o rojo (por debajo del 15~\%); el WiFi y el iGate, en verde
        cuando están conectados, y el SOS, en rojo.
  \item \textbf{La hora del GPS}, como en la e-ink (sección~\ref{sec:eink}): \emph{Última baliza 14:32}
        y \emph{Siguiente 14:47}.
\end{itemize}
\begin{center}
\includegraphics[height=2.6cm]{color/wt-inicio}\hspace{0.03\linewidth}%
\includegraphics[height=2.6cm]{color/t190-inicio}\\[2mm]
\includegraphics[height=4.2cm]{color/tdeck-inicio}\hspace{0.03\linewidth}%
\includegraphics[height=4.2cm]{color/pager-inicio}
\end{center}

\subsubsection*{Mensajes desde el teclado (T-Deck y T-LoRa Pager)}
Con teclado, los mensajes APRS se escriben y se envían desde el propio equipo, sin móvil.
\begin{itemize}
  \item \textbf{Teclas}: \textbf{B} manda una baliza, \textbf{M} abre los mensajes e \textbf{Intro}
        abre el menú. La bola (T-Deck) o la rueda (Pager) pasa de página, y pulsarla es el botón de
        siempre (corta, larga y doble). En el menú, la bola o la rueda elige, \textbf{Intro} confirma y
        \textbf{Borrar} sale.
  \item \textbf{La página de mensajes es una conversación} con una estación: lo recibido a la izquierda
        y lo tuyo a la derecha, con su estado: \emph{enviando}, \emph{recibido} (llegó el acuse),
        \emph{rechazado} o \emph{sin acuse} (se acabaron los reintentos). Al verlos, los mensajes quedan
        leídos.
  \item \textbf{Escribir}: en esa página, empieza a escribir; el texto va al cuadro de abajo (hasta 67
        caracteres) e \textbf{Intro} lo envía. Si no hay estación, primero pide el indicativo
        (\emph{Para:}). \textbf{Borrar} con el cuadro vacío cambia de estación: escribe otro indicativo o
        recorre las conocidas con la bola o la rueda.
  \item \textbf{T-Deck}: la bola a izquierda y derecha cambia de conversación. \textbf{Pager}: las
        conversaciones van en una lista a la izquierda, y la barra espaciadora mantenida da los números y
        los símbolos.
  \item Al llegar un mensaje, cualquier tecla abre su conversación.
\end{itemize}
\begin{center}
\includegraphics[height=4.2cm]{color/tdeck-chat}\hspace{0.03\linewidth}%
\includegraphics[height=4.2cm]{color/pager-chat}
\end{center}
"""

ES_HIST = r"""Versión & Fecha & Cambios \\ \midrule
ESP32 0.2.0 beta 1 & diciembre 2026 & Primera versión para ESP32: placas ESP32 y ESP32-S3 con OLED,
  instalación desde la web, WiFi, iGate APRS-IS bidireccional, TNC KISS por TCP, API HTTP y, en el
  ESP32 original, KISS por Bluetooth clásico. \\
ESP32 0.2.1 & diciembre 2026 & Pantalla e-ink (Wireless Paper) y a color (Wireless Tracker, Vision
  Master T190, T-Deck y T-LoRa Pager); en el T-Deck y el Pager, mensajes escritos desde su teclado. \\
ESP32 0.2.2 & diciembre 2026 & El GPS se puede apagar en las T-Beam (1.x, S3 y 1W) y el T-LoRa Pager;
  la T-Beam con SX1276 arranca más rápido; la T-Beam 1.2 y la S3 cargan la batería sin sensor de
  temperatura; el registro USB dice cuánto tarda cada paso del arranque. \\
ESP32 0.2.3 & diciembre 2026 & Manteniendo el botón 5 s se apaga (deep sleep; las T-Beam, del todo:
  se encienden con PWR); el LED de las placas ESP32 (el azul de la T-Beam 1.1) ya no se queda
  siempre encendido y confirma las pulsaciones. \\
ESP32 0.2.4 & diciembre 2026 & T-Beam: el LED azul (el de carga del AXP) ya no se queda siempre
  encendido: solo luce mientras carga la batería. \\
ESP32 0.2.5 & diciembre 2026 & La app de Android se conecta también por WiFi (puerto 81, con la API
  HTTP y su clave). Capítulo nuevo sobre la app. \\
ESP32 0.2.6 & diciembre 2026 & Se reciben también los mensajes de equipos que no rellenan
  el destinatario con espacios (antes se perdían). El configurador
  web también se conecta por WiFi. \\
ESP32 0.2.7 & diciembre 2026 & Al guardar la configuración por USB ya no se puede perder una parte si el
  equipo está dibujando la pantalla o transmitiendo; caben también los textos más largos. En las S3
  con USB nativo, el equipo contesta siempre a la web por USB. \\
ESP32 0.2.8 & diciembre 2026 & Batería baja en uno o dos escalones: el digi apaga GPS y sensores, y con el
  segundo se duerme todo hasta que se recupera. Segunda copia de la configuración, por si hay un corte
  de corriente al guardar. El SOS enciende el GPS si estaba en ahorro. El GPS de los Wireless Tracker y del
  T-LoRa Pager funciona sin tocar nada: se detecta su velocidad. El nombre Bluetooth lleva el indicativo.
  Si está entrando un paquete, espera a que acabe antes de transmitir. \\
ESP32 0.3.0 & diciembre 2026 & Capítulo nuevo: PIN para el Bluetooth, clave propia para la WiFi, administración de un
  nodo por radio con órdenes firmadas y cambios a prueba, preguntas de estado, oídas y ping, y gráficas en la app.
  TNC KISS por TCP apagado de fábrica. Sin Internet, el iGate sigue oyendo mientras intenta conectar. Mejor
  conexión por Bluetooth. El 100~\% de humedad se envía bien. \\ \bottomrule"""

# ================================================================== English
# Lo propio de ESP32 en el capítulo de seguridad
ES_REP.extend([
    ("%% ESP32: AL PASAR\n", r"""
En las ESP32, \textbf{cada instalación desde la web borra los emparejamientos}: después de actualizar hay que olvidar el
equipo en el móvil y emparejarlo de nuevo. El PIN, las claves y la configuración se conservan.
"""),
    ("%% ESP32: CLAVE WIFI\n", r"""\subsection{La clave de la WiFi}
Por WiFi no se usa el PIN, sino la \textbf{Clave de la WiFi y de la API}. La crea cada equipo y es distinta en todos.
\begin{itemize}
  \item La app y la web \textbf{la apuntan solas} si antes conectas por Bluetooth (la web, también por USB).
  \item Para copiarla a mano, sale en \emph{Config → Seguridad} de la app y en la misma tarjeta de la web.
  \item Puedes poner otra en la web, en modo avanzado: \web{Clave de la API}. Si la dejas vacía, el equipo crea una nueva.
  \item Por WiFi, el PIN y las claves solo se pueden mirar, y no se administran otros nodos.
\end{itemize}
Si usabas la API con otro programa y no tenía clave, ahora hay que ponérsela.

"""),
    ("%% ESP32: IGATE\n", "iGate & En \\emph{Más ajustes} & A prueba, 10 min \\\\\n"),
    ("El nodo no contesta al abrir sesión &", """Por WiFi pide una clave & No es el PIN: es la clave de la WiFi. Conecta una vez por Bluetooth y se apunta sola. \\\\
Tras actualizar, el móvil no conecta & Olvida el equipo en los ajustes de Bluetooth del móvil: al instalar se borran los emparejamientos. \\\\
Una app no conecta por el puerto 8001 & Marca \\web{TNC KISS por TCP}: desde la 0.3.0 viene apagado. \\\\
El nodo no contesta al abrir sesión &"""),
])

EN = {}
EN["instalar"] = r"""\capitulo{Installing the firmware}{FLASHING}
\label{sec:flasheo}

\dice{flasheo}{Installing the firmware is called \emph{flashing}. On ESP32 boards it's done from the
web page itself, in the browser: pick the board, press a button and choose the port. It works the same
for the first install and for updates.}

\subsection{Pick your board}
These are Meshtastic's commercial ESP32 and ESP32-S3 boards with an OLED, e-ink or colour display, with \textbf{the same
pinout}: pick the same name as in Meshtastic.
@@PLACAS@@
Each board has the firmware in \textbf{Spanish} and \textbf{English}; on the web page you choose with
\web{Device language}. The \texttt{.factory.bin} files are also in the GitHub \emph{releases}.

If there is a newer test version, \web{Firmware version} appears below the language: leave
\emph{Stable}, or choose \emph{Beta} to try what's new early, knowing it may have bugs. It installs the
same way and keeps your settings; to go back, choose \emph{Stable} and install again.

\textbf{Original ESP32} boards (Heltec V1, V2 and V2.1; T-LoRa and T3 up to V2.1; T-Beam v0.7 and
v1.x; Nano G1, Station G1 and RAK11200) also have \textbf{classic Bluetooth}. ESP32-S3 boards only
have Bluetooth LE.

\begin{nota}
Boards with a \textbf{PMU} (the T-Beams) power the radio and GPS through it: the firmware turns it on
by itself. The \textbf{Heltec V4} has an amplifier after the chip, so more power comes out than you set
on the web page: start low.
\end{nota}

\subsection{Install or update from the web page}
\begin{center}\includegraphics[width=0.88\linewidth]{web-en/esp-web-flash}\end{center}
\begin{enumerate}
  \item Connect the board over USB with a \emph{data} cable. If it was connected to the web page, press
        \boton{Disconnect} first.
  \item On the \web{1 · Install} tab, pick your board and language, and press \boton{Install firmware}.
  \item The browser asks for the port: pick the board's (\emph{USB JTAG/serial}, \emph{CP210x} or
        \emph{CH340}, depending on the board) and press \emph{Connect}.
  \item Press \emph{Install}. If it offers \emph{Erase device}, \textbf{leave it unticked} to keep your
        settings. The bar takes about a minute.
  \item When it's done, the board restarts by itself. Go to \web{2 · Configure}.
\end{enumerate}

\begin{consejo}
If the browser doesn't see the board, \textbf{hold the BOOT button} (PRG on Heltec boards) while
plugging it in, release it and press \boton{Install firmware} again. On Windows, boards with a CP210x
or CH340 chip may need its driver.
\end{consejo}

\begin{aviso}
\textbf{Erase device} wipes the whole memory, settings included. Only use it if the device doesn't
start properly after updating, and export your settings first (\boton{Export JSON}).
\end{aviso}

\subsection{Without the web page}
With \texttt{esptool}, write the whole image at address 0:
\begin{center}\small\texttt{esptool.py write\_flash 0x0 chirptenna-aprs-<board>.factory.bin}\end{center}

\subsection{Coming from Meshtastic?}
Pick \textbf{the same board} as in Meshtastic: the pinout is identical. Meshtastic settings are not
kept; to go back, flash Meshtastic with its own web installer.

"""

EN["red"] = r"""% ==================================================================
\capitulo{WiFi, iGate and network}{WIFI AND IGATE}
\label{sec:red}

\dice{portatil}{ESP32 boards have WiFi. With it the device can be an \textbf{iGate}: the bridge between
the radio and \textbf{APRS-IS}, the internet network behind \texttt{aprs.fi}. It works alongside whatever
mode you use: a tracker, a digi or a listen-only device can be an iGate too.}

\subsection{The iGate is separate}
The iGate \textbf{isn't a fifth mode}: it's a separate function that adds to what the device already
does. Turning it on or off doesn't change the mode, the path, the beacons or what the digi repeats; and
changing mode doesn't touch it. It doesn't need a GPS either. If WiFi or APRS-IS drops, the device
carries on over the radio and the iGate reconnects by itself.
\begin{center}\small
\begin{tabularx}{\linewidth}{>{\bfseries}p{2.6cm} L L}
\toprule
Mode & What the device does over the radio & What the iGate adds \\ \midrule
Tracker & Its beacons & Uploads what it hears and your beacons; sends messages down \\
Digipeater & Repeats others, and its beacon & Uploads what it hears (once, even if it repeats it); sends messages down \\
Tracker + Digi & Both & Same as the two above \\
Listen only & Nothing: it doesn't transmit & Uploads what it hears and the iGate beacon, over the
  internet only. Doesn't send messages down: that would need transmitting \\ \bottomrule
\end{tabularx}
\end{center}

\subsection{Setting it up on the web page}
\begin{center}\includegraphics[width=0.88\linewidth]{web-en/esp-web-config}\end{center}
With an ESP32 board connected, the \web{2 · Configure} tab shows the \web{WiFi and iGate} card. At the
top, a line with the live status: IP and network name, WiFi signal, whether the iGate is verified and
how many packets it has uploaded and downloaded. Changes apply when you save, without a restart.

\begin{center}\small
\begin{tabularx}{\linewidth}{>{\bfseries\raggedright\arraybackslash}p{4.2cm} L}
\toprule
Field & What it is \\ \midrule
WiFi, Network and Password & Your WiFi network. \textbf{2.4 GHz} only: ESP32 boards don't use 5 GHz.
  The password doesn't come back to the web page (it shows as asterisks); if you don't touch it, it's kept. \\
APRS-IS iGate & Turns the iGate on. Needs WiFi and a valid callsign. \\
APRS-IS passcode & A number derived from your callsign (without SSID) with any APRS-IS passcode
  generator. With \texttt{-1} the iGate only receives: APRS-IS won't accept what it uploads. \\
Server & \texttt{rotate.aprs2.net} by default, which sends you to the nearest free server. The port
  (14580) is in advanced mode. \\
Filter (advanced) & What else APRS-IS sends you, for example \texttt{m/20}: everything within 20~km.
  It isn't needed for messages: APRS-IS already sends those for stations you have uploaded. \\
Radio → Internet & Uploads what it hears on the radio. \\
Internet → radio & Sends to the radio the messages for stations heard on the radio in the last 30~min. \\
iGate beacon & If the device is \emph{listen only}, it sends to APRS-IS (not over the radio) its
  position with the iGate symbol every 20~min (10 at least), so it shows on the map. In transmitting
  modes it isn't needed: its own beacon already goes up through the iGate. \\
iGate comment & The text of that beacon. \\ \bottomrule
\end{tabularx}
\end{center}

\begin{aviso}
To pass messages from the internet to the radio, the iGate \textbf{transmits}: it needs a licence and a
callsign, like any other mode. In listen only it never transmits, not even that.
\end{aviso}

\subsection{What goes up and what comes down}
\begin{itemize}
  \item \textbf{Up}: every packet it hears on the radio, once even if several digis repeat it (30~s),
        marked as heard by your iGate (\texttt{qAR}). It doesn't upload packets that already come from
        the internet (\texttt{TCPIP}) or that ask not to be (\texttt{NOGATE}, \texttt{RFONLY}).
  \item \textbf{Your own too}: your beacons, messages and SOS reach APRS-IS even with no other iGate
        nearby.
  \item \textbf{Down}: only messages, and only for stations heard on the radio in the last 30~minutes
        whose sender isn't within radio range. They go out in APRS \emph{third-party} format, at least
        5~s apart, so the channel isn't flooded.
  \item Messages \textbf{for you} arriving over the internet show on the display just like radio ones,
        with their ack.
\end{itemize}

\subsection{On the display}
\begin{center}
\begin{tabular}{ccc}
\includegraphics[width=0.3\linewidth]{oled-en/esp-inicio-red} &
\includegraphics[width=0.3\linewidth]{oled-en/esp-inicio-conectando} &
\includegraphics[width=0.3\linewidth]{oled-en/esp-sistema-wifi} \\[-1mm]
{\small WiFi and iGate connected} & {\small iGate connecting} & {\small System page} \\
\end{tabular}
\end{center}
Two boxes show on the top bar next to the mode one: \textbf{WiFi} (waves) and \textbf{iGate} (an
\texttt{I}). \textbf{Filled}: connected (the iGate also verified on APRS-IS). \textbf{Outline only}:
connecting. If they don't show, they're off. On the \emph{System} page, the third line cycles every
3~s through Bluetooth, the WiFi IP and the iGate status.

\subsection{Apps over the network: KISS TNC over TCP}
With \web{KISS TNC over TCP} (unticked by default), the device works as a modem over the network on
\textbf{port 8001}, for two programs at once: APRSdroid (\emph{Preferences → Connection}: KISS
protocol, TCP/IP connection), Xastir, YAAC, PinPoint APRS… Use the IP shown on the web page or on the
System page, or the name \texttt{chirptenna-xxxx.local} (the last 4 digits are those of the Bluetooth
name). What they send follows the device's rules: without a callsign, in listen only or with a low
battery, nothing goes out.

This protocol has no key: anyone on your network can transmit through it. Tick it only on a network you trust.

\subsection{Sending messages from other websites: the API}
With \web{HTTP API} (ticked by default), any program or website on your network can use the device:
\begin{center}\small
\begin{tabularx}{\linewidth}{>{\ttfamily\footnotesize}p{5.6cm} L}
\toprule
\normalfont\bfseries Request & \bfseries What it does \\ \midrule
GET /api/status & Device status, in the same JSON as the web page \\
POST /api/msg \{"to","text"\} & Sends an APRS message over the radio (and APRS-IS if the iGate is on) \\
POST /api/raw \{"tnc2"\} & Sends a TNC2-format packet; the source must be your callsign (any SSID) \\ \bottomrule
\end{tabularx}
\end{center}
For example:
\begin{center}\small\texttt{curl -X POST http://192.168.1.50/api/msg -H 'X-API-Key: KEY' -d '\{"to":"EA1ABC-7","text":"hello"\}'}\end{center}
It accepts requests from other websites (CORS), so a page such as a web SDR receiver can add a button
that sends messages through your device.

\begin{peligro}
Every request carries a key in the \texttt{X-API-Key} header: the \web{WiFi and API key}. Each device creates
its own and shows it on the web page, under \emph{Security}, over USB or Bluetooth; you can set another in advanced mode.
Whoever fails 5 times in a row waits a minute. It travels unencrypted on your network. Never open port 80 of the device
to the internet.
\end{peligro}

\subsection{The Android app over WiFi}
The Chirptenna Android app (in the GitHub \emph{releases}) connects over Bluetooth or, with ESP32
boards, \textbf{over WiFi}: device and phone on the same network, with \web{HTTP API} ticked. In the
app, \emph{Config → Connection → WiFi}, enter the device IP (shown on the web page or the System page)
and its key; if you connect over Bluetooth first, the app picks up both. Other nodes cannot be managed over WiFi. It uses
\textbf{port 81} (WebSocket, \texttt{ws://<ip>:81/}) with the same protocol as the web page, and allows
two apps at once.

\subsection{The web configurator over WiFi}
On the web page, the \textbf{Connect WiFi} button opens the configurator with no cable or Bluetooth, to
change settings, watch the monitor and send messages. It needs the same as the app: the device on the same
network as the computer or phone and the \textbf{HTTP API} turned on. Enter the device's IP (or its
\texttt{.local} name) and its key (if you connect over USB or Bluetooth first, the page stores it). Chrome asks for permission to access the
\textbf{local network}: accept it. Firmware can't be installed over WiFi: use USB for that.

"""

EN_REP = [
    ("% Chirptenna LoRa APRS user manual, English edition (the Spanish one is manual.tex: keep both in step).",
     "% Chirptenna LoRa APRS user manual for ESP32, English edition. GENERATED by tools/manual/manual_esp32.py\n"
     "% from manual-en.tex: don't edit it by hand."),
    ("{User manual · firmware 0.3.0}", "{User manual · ESP32 · firmware 0.3.0}"),
    ("Press the button or RESET to turn it back on.",
     "Press the button or RESET to turn it back on (PWR on the T-Beams)."),
    ("{APRS tracker, digipeater and receiver for nRF52840 boards\\\\with the same pinout as Meshtastic}",
     "{APRS tracker, digipeater, receiver and iGate for ESP32 and ESP32-S3 boards\\\\with the same pinout as Meshtastic}"),
    ("{Firmware \\textbf{in testing}: it already works on real boards. If something fails, report it at\\\\",
     "{ESP32 version \\textbf{in development}: not yet tried on every board. If something fails, report it at\\\\"),
    ("pdftitle={Chirptenna LoRa APRS · User manual}", "pdftitle={Chirptenna LoRa APRS · ESP32 user manual}"),
    ("""\\textbf{Chirptenna LoRa APRS} is firmware for boards with the \\textbf{nRF52840} microcontroller
(RAK4631, Pro Micro DIY, RAK3401…) and a LoRa radio.""",
     """\\textbf{Chirptenna LoRa APRS} is firmware for boards with the \\textbf{ESP32} or \\textbf{ESP32-S3}
microcontroller (Heltec, LilyGO T-Beam and T3, Station G1–G3, RAK…) and a LoRa radio."""),
    ("""Everything is configured from a web page, in the browser, over \\textbf{USB or Bluetooth}. Nothing to
install on the computer.""",
     """Everything is configured from a web page, in the browser, over \\textbf{USB or Bluetooth}. Nothing to
install on the computer. And with WiFi, any of the four can also be an \\textbf{iGate}: uploading what it
hears to the internet and sending messages down to the radio (chapter~\\ref{sec:red})."""),
    ("  \\item An nRF52840 board with a LoRa radio (see the table in chapter~\\ref{sec:flasheo}).",
     "  \\item An ESP32 board with a LoRa radio and a display (see the table in chapter~\\ref{sec:flasheo})."),
    ("""  \\item Optional: GPS (for the tracker), a 0.96'' or 1.3'' I2C OLED display, a LiPo battery, a
        BME280, BMP280 or BME680 sensor for weather.""",
     """  \\item Optional: GPS (for the tracker; the T-Beams and others have one), a LiPo battery, a BME280,
        BMP280 or BME680 sensor for weather, and a 2.4 GHz WiFi network for the iGate."""),
    ("""Bluetooth, and these boards only have Bluetooth LE; with it, use KISS over USB, or NA7Q's APRSdroid,
which does speak Bluetooth LE.""",
     """Bluetooth, and ESP32-S3 boards only have Bluetooth LE. On \\textbf{original ESP32} boards it does work: the
device is also a KISS TNC over \\textbf{classic Bluetooth} (further down). On S3 boards, use \\textbf{KISS over TCP}
(over WiFi, chapter~\\ref{sec:red}), KISS over USB, or NA7Q's APRSdroid, which does speak Bluetooth LE."""),
    ("""\\href{https://play.google.com/store/apps/details?id=org.aprsdroid.app}{\\textbf{Official APRSdroid}} & USB only & Over Bluetooth it only talks classic Bluetooth, which these boards don't have. \\\\ \\bottomrule""",
     """\\href{https://play.google.com/store/apps/details?id=org.aprsdroid.app}{\\textbf{Official APRSdroid}} & Classic Bluetooth, WiFi or USB & Classic Bluetooth only on original ESP32 boards (not S3); over WiFi with KISS over TCP. \\\\ \\bottomrule"""),
    ("""  \\item \\textbf{Bluetooth}: only shows when a phone or computer is connected.""",
     """  \\item \\textbf{Bluetooth}: only shows when a phone or computer is connected. The \\textbf{WiFi} and
        \\textbf{iGate} boxes may show after it (chapter~\\ref{sec:red})."""),
    ("""  \\item \\textbf{Bluetooth} state: off, visible or connected.""",
     """  \\item \\textbf{Bluetooth} state: off, visible or connected. With WiFi, this line alternates every
        3~s with the WiFi IP and the iGate status."""),
    ("The USB drive doesn't appear & Data cable, not a charging one. The two RESET presses, quickly. Another USB port. \\\\",
     "The web page can't see the board when installing & Data cable, not a charging one. Hold BOOT (PRG) while plugging in. CP210x or CH340 driver on Windows. \\\\"),
    ("It hangs after updating & Install via \\texttt{.uf2} (chapter~\\ref{sec:flasheo}). Your settings are kept. \\\\ \\bottomrule",
     "It doesn't start properly after updating & Export your settings and install again ticking \\emph{Erase device}. \\\\\n"
     "The WiFi box stays as an outline & Network and password; the network must be 2.4 GHz. Move it closer to the router. \\\\\n"
     "The iGate doesn't get verified & Check the passcode: it's for the callsign without SSID. With \\texttt{-1} it only receives. \\\\\n"
     "The iGate doesn't send messages down & Tick \\web{Internet → radio} and check you're not in listen only. It only sends those for stations heard on the radio. \\\\ \\bottomrule"),
    ("""This firmware is \\textbf{in testing}: it has been tried on real nRF52840 boards and works, but it may
still have bugs.""",
     """The ESP32 version is \\textbf{in development}: it builds for all these boards, but it hasn't been tried
on all of them yet."""),
    ("""Bluetooth icon: something is connected.
\\end{chuleta}""",
     """Bluetooth icon: something is connected.\\\\
WiFi / \\texttt{I} box: filled, connected; outline, connecting.
\\end{chuleta}"""),
    ("""\\textbf{1st time}: double RESET → drag the \\texttt{.uf2}.\\\\""",
     """Web → \\web{Install firmware}, the 1st time and after.\\\\
Not detected: BOOT while plugging in.\\\\"""),
    ("\\{\"cmd\":\"dfu\"\\} & Enters the bootloader \\\\",
     "\\{\"cmd\":\"dfu\"\\} & Download mode (ESP32-S3) or restart, to install \\\\"),
    ("""  \\item Libraries: RadioLib (MIT), U8g2 (BSD-2), TinyGPSPlus (LGPL-2.1), ArduinoJson (MIT) and the
        Adafruit ones.""",
     """  \\item Libraries: RadioLib (MIT), U8g2 (BSD-2), TinyGPSPlus (LGPL-2.1), ArduinoJson (MIT),
        NimBLE-Arduino (Apache-2.0), XPowersLib (MIT) and ESP Web Tools (Apache-2.0) on the web page."""),
]
EN_REP.extend([('\\web{GPS baud rate} (advanced mode) is the speed the GPS talks at: 9600 on almost all of them. If your\nmodule uses another one, set it there and restart the device.',
  "\\web{GPS baud rate} (advanced mode) is the speed the GPS talks at: 9600 on almost all of them. If the\ndevice can't make sense of anything at that speed, it tries your board's own by itself: 115200 on the Heltec\nWireless Trackers and 38400 on the T-LoRa Pager. With firmware 0.2.7 or earlier, set it by hand and restart."),
  ('\\emph{Waiting for GPS} all the time & Clear sky, away from buildings. The first fix can take several minutes. \\\\',
  '\\emph{Waiting for GPS} all the time & Clear sky, away from buildings. The first fix can take several minutes. On a Wireless Tracker or T-LoRa Pager with 0.2.7 or earlier, update or change \\web{GPS baud rate}. \\\\')])
EN_REP.append(("""\\begin{nota}
This is the manual for \\textbf{nRF52840} boards. \\textbf{ESP32} boards have their own
(\\texttt{manual-esp32-en.pdf}), because they also have WiFi and an iGate.
\\end{nota}

""", ""))
EN_REP.append(("Over WiFi it only connects to ESP32 boards (see their manual); these boards use Bluetooth.", "With these boards it also connects \\textbf{over WiFi}: section \"The Android app over WiFi\" in chapter~\\ref{sec:red}."))
EN_REP.append(("Ours, with chat, map and SOS alert. Doesn't use KISS", "Ours, with chat, map and SOS alert; also over WiFi. Doesn't use KISS"))
EN_REP.append(("\\subsubsection*{Recommended apps}", "\\subsubsection*{Classic Bluetooth (original ESP32)}\nOn original ESP32 boards, with \\web{KISS TNC over Bluetooth} ticked, the device is also a KISS TNC over\n\\textbf{classic Bluetooth} (SPP profile, the serial port over Bluetooth), with the same name\n\\emph{EA1ABC-7 Chirptenna}. That's how the \\textbf{official APRSdroid} and almost any Android APRS app work:\n\\begin{enumerate}\n  \\item On the phone, \\emph{Settings → Bluetooth}: pair the \\emph{EA1ABC-7 Chirptenna} (with the device just turned on or after pressing its button; accept the code shown).\n  \\item In APRSdroid, \\emph{Preferences → Connection}: \\emph{KISS} protocol, \\emph{Bluetooth SPP}\n        connection, and pick the \\emph{EA1ABC-7 Chirptenna}.\n\\end{enumerate}\nBluetooth LE and classic work at the same time: the web page over LE and the app over SPP, for example.\nWhat the app sends follows the same rules as with BLE-KISS.\n\n" + "\\subsubsection*{Recommended apps}"))
EN_REP.append(("\\textbf{The official APRSdroid doesn't work over Bluetooth}", "\\textbf{The official APRSdroid and Bluetooth}"))
EN_REP.extend([('\\subsection{E-ink display (LilyGO T-Echo)}', '\\subsection{E-ink display (Heltec Wireless Paper)}'), ("The T-Echo has a 1.54'' \\textbf{electronic ink} (e-ink) display.", "The Heltec Wireless Paper has a 2.13'' \\textbf{electronic ink} (e-ink) display."), ('Each refresh takes half a second and, every 20, it does', 'Each refresh takes half a second and, every 10, it does'), ('\\includegraphics[width=0.42\\linewidth]{eink-en/te-inicio}\\hspace{0.04\\linewidth}%\n\\includegraphics[width=0.42\\linewidth]{eink-en/te-estaciones}', '\\includegraphics[width=0.47\\linewidth]{eink-en/wp-inicio}\\hspace{0.03\\linewidth}%\n\\includegraphics[width=0.47\\linewidth]{eink-en/wp-estaciones}\\\\[2mm]\n\\includegraphics[width=0.47\\linewidth]{eink-en/wp-mensajes}\\hspace{0.03\\linewidth}%\n\\includegraphics[width=0.47\\linewidth]{eink-en/wp-sistema}'), ('with GPS, speed, altitude and heading, with a\ncompass;', 'with GPS, speed and heading;'), ('On \\textbf{Stations heard}, the latest ones with their distance and the\ntime.', 'On \\textbf{Stations heard}, the latest ones with their distance, direction\nand time. On \\textbf{Messages}, the last one in full (long press for the reader). On \\textbf{System},\nbattery, radio, Bluetooth, WiFi, iGate and uptime. The bar has the WiFi and iGate boxes, as on the OLED.')])
EN["color"] = r"""
\subsection{Colour displays}
\label{sec:color}
The Heltec \textbf{Wireless Tracker} (V1.1 and V2: 0.96'', 160x80), the Heltec \textbf{Vision Master
T190} (1.9'', 320x170), the LilyGO \textbf{T-Deck} (2.8'', 320x240) and the LilyGO \textbf{T-LoRa Pager}
(2.33'', 480x222) have a colour display (TFT). It works like the OLED: it switches off after the
\web{Turn display off after} time and the button (or any key) turns it on. \emph{Brightness}, in the
menu, sets the backlight; on the T-Deck and the Pager it only switches on or off. What changes:
\begin{itemize}
  \item \textbf{Home, stations heard, messages and system} have their own layout for each size. The
        other pages, the menu and the pop-ups are the OLED ones, enlarged.
  \item \textbf{Colours}: the mode label is green in tracker, amber in digi, cyan in tracker and digi,
        blue when it doesn't transmit and red with a low battery. Each station heard has a dot with its
        signal: green above $-$100~dBm, amber down to $-$112~dBm and red below. The battery is green,
        amber (below 40~\%) or red (below 15~\%); WiFi and iGate are green when connected, and SOS shows
        in red.
  \item \textbf{GPS time}, as on the e-ink (section~\ref{sec:eink}): \emph{Last beacon 14:32} and
        \emph{Next 14:47}.
\end{itemize}
\begin{center}
\includegraphics[height=2.6cm]{color-en/wt-inicio}\hspace{0.03\linewidth}%
\includegraphics[height=2.6cm]{color-en/t190-inicio}\\[2mm]
\includegraphics[height=4.2cm]{color-en/tdeck-inicio}\hspace{0.03\linewidth}%
\includegraphics[height=4.2cm]{color-en/pager-inicio}
\end{center}

\subsubsection*{Messages from the keyboard (T-Deck and T-LoRa Pager)}
With a keyboard, APRS messages are typed and sent from the device itself, without a phone.
\begin{itemize}
  \item \textbf{Keys}: \textbf{B} sends a beacon, \textbf{M} opens the messages and \textbf{Enter}
        opens the menu. The trackball (T-Deck) or the wheel (Pager) changes page, and pressing it is the
        usual button (short, long and double). In the menu, the ball or the wheel picks, \textbf{Enter}
        confirms and \textbf{Backspace} leaves.
  \item \textbf{The messages page is a conversation} with one station: what you received on the left
        and yours on the right, with its state: \emph{sending}, \emph{received} (the ack arrived),
        \emph{rejected} or \emph{no ack} (the retries ran out). Once you see them, messages are marked
        read.
  \item \textbf{Typing}: on that page, just start typing; the text goes to the box at the bottom (up to
        67 characters) and \textbf{Enter} sends it. With no station yet, it first asks for the callsign
        (\emph{To:}). \textbf{Backspace} on an empty box changes station: type another callsign or go
        through the known ones with the ball or the wheel.
  \item \textbf{T-Deck}: the ball left and right changes conversation. \textbf{Pager}: the conversations
        are in a list on the left, and holding the space bar gives the numbers and symbols.
  \item When a message arrives, any key opens its conversation.
\end{itemize}
\begin{center}
\includegraphics[height=4.2cm]{color-en/tdeck-chat}\hspace{0.03\linewidth}%
\includegraphics[height=4.2cm]{color-en/pager-chat}
\end{center}
"""

EN_REP.extend([
    ("%% ESP32: AL PASAR\n", r"""
On ESP32 boards, \textbf{every install from the web page erases the pairings}: after updating, forget the device on the
phone and pair it again. The PIN, the keys and the settings are kept.
"""),
    ("%% ESP32: CLAVE WIFI\n", r"""\subsection{The WiFi key}
WiFi doesn't use the PIN but the \textbf{WiFi and API key}. Each device creates its own, different on every one.
\begin{itemize}
  \item The app and the web page \textbf{store it by themselves} if you connect over Bluetooth first (the web page, also
        over USB).
  \item To copy it by hand, it shows in the app's \emph{Config → Security} and in the same card on the web page.
  \item You can set another on the web page, in advanced mode: \web{API key}. If you leave it empty, the device creates a
        new one.
  \item Over WiFi, the PIN and keys can only be looked at, and other nodes can't be managed.
\end{itemize}
If you used the API from another program without a key, it now needs one.

"""),
    ("%% ESP32: IGATE\n", "iGate & Under \\emph{More settings} & On trial, 10 min \\\\\n"),
    ("The node doesn't answer when opening a session &", """Over WiFi it asks for a key & It isn't the PIN: it's the WiFi key. Connect once over Bluetooth and it is stored by itself. \\\\
After updating, the phone doesn't connect & Forget the device in the phone's Bluetooth settings: installing erases the pairings. \\\\
An app doesn't connect to port 8001 & Tick \\web{KISS TNC over TCP}: it is off by default since 0.3.0. \\\\
The node doesn't answer when opening a session &"""),
])
EN_HIST = r"""Version & Date & Changes \\ \midrule
ESP32 0.2.0 beta 1 & December 2026 & First ESP32 version: ESP32 and ESP32-S3 boards with OLED, install
  from the web page, WiFi, two-way APRS-IS iGate, KISS TNC over TCP, HTTP API and, on original ESP32,
  KISS over classic Bluetooth. \\
ESP32 0.2.1 & December 2026 & E-ink (Wireless Paper) and colour displays (Wireless Tracker, Vision
  Master T190, T-Deck and T-LoRa Pager); on the T-Deck and the Pager, messages typed on their keyboard. \\
ESP32 0.2.2 & December 2026 & The GPS can be switched off on the T-Beams (1.x, S3 and 1W) and the
  T-LoRa Pager; faster boot on T-Beams with SX1276; T-Beam 1.2 and S3 charge the battery without a
  temperature sensor; the USB log shows how long each boot step takes. \\
ESP32 0.2.3 & December 2026 & Holding the button 5 s powers it off (deep sleep; the T-Beams fully:
  PWR turns them on); the LED on ESP32 boards (the blue one on the T-Beam 1.1) no longer stays on
  all the time and confirms button presses. \\
ESP32 0.2.4 & December 2026 & T-Beam: the blue LED (the AXP charge LED) no longer stays on all the
  time: it only lights while the battery is charging. \\
ESP32 0.2.5 & December 2026 & The Android app can also connect over WiFi (port 81, with the HTTP API
  and its key). New chapter about the app. \\
ESP32 0.2.6 & December 2026 & Messages from devices that don't pad the addressee with
  spaces are now received too (they used to be lost). The web
  configurator can also connect over WiFi. \\
ESP32 0.2.7 & December 2026 & Saving the settings over USB can no longer lose part of them while the
  device is drawing the screen or transmitting; the longest texts now fit too. On S3 boards with
  native USB, the device always answers the web page over USB. \\
ESP32 0.2.8 & December 2026 & Low battery in one or two steps: a digi turns off GPS and sensors, and with
  the second everything sleeps until it recovers. Second copy of the settings, in case the power fails
  while saving. SOS turns on the GPS if it was in power saving. The GPS on the Wireless Trackers and the
  T-LoRa Pager works out of the box: its speed is detected. The Bluetooth name shows the callsign.
  If a packet is coming in, it waits for it to end before transmitting. \\
ESP32 0.3.0 & December 2026 & New chapter: PIN for Bluetooth, a separate key for WiFi, managing a node by radio with signed
  orders and changes on trial, status, heard and ping questions, and charts in the app. KISS TNC over TCP off by
  default. Without internet, the iGate keeps listening while it tries to connect. Better Bluetooth connection.
  100~\% humidity is sent correctly. \\ \bottomrule"""


def generar(origen, destino, lang, txt, reps, hist):
    s = io.open(os.path.join(MAN, origen), encoding="utf-8").read().replace("\r\n", "\n")

    def cambia(a, b):
        nonlocal s
        n = s.count(a)
        if n != 1:
            sys.exit(f"{origen}: el texto de referencia aparece {n} veces (esperaba 1):\n{a[:120]}")
        s = s.replace(a, b)

    for a, b in reps:
        cambia(a, b)
    # la pantalla a color de la T114 (nRF52) se cambia por las de las placas ESP32
    m = re.search(r"\n\\subsection\{(Pantalla a color|Colour display) \(Heltec T114\)\}.*?(?=\n% =+\n\\capitulo)", s, re.S)
    if not m:
        sys.exit(f"{origen}: no encuentro la sección de la T114")
    s = s[:m.start()] + txt["color"] + s[m.end():]
    # capítulo de instalación entero
    ini = re.search(r"\\capitulo\{(Instalar el firmware|Installing the firmware)\}", s)
    fin = re.search(r"% =+\n\\capitulo\{(Primera configuración|First configuration)\}", s)
    if not ini or not fin:
        sys.exit(f"{origen}: no encuentro el capítulo de instalación")
    s = s[:ini.start()] + txt["instalar"].replace("@@PLACAS@@", tabla_placas(lang)) + s[fin.start():]
    # capítulo de red, antes del del botón
    m = re.search(r"% =+\n\\capitulo\{(El botón|The button)\}", s)
    s = s[:m.start()] + txt["red"] + s[m.start():]
    # historial propio
    m = re.search(r"(Versión|Version) & (Fecha|Date) & (Cambios|Changes) \\\\ \\midrule\n.*?\\bottomrule", s, re.S)
    s = s[:m.start()] + hist + s[m.end():]
    io.open(os.path.join(MAN, destino), "w", encoding="utf-8", newline="\n").write(s)
    print("generado", destino)


if __name__ == "__main__":
    generar("manual.tex", "manual-esp32.tex", "es", ES, ES_REP, ES_HIST)
    generar("manual-en.tex", "manual-esp32-en.tex", "en", EN, EN_REP, EN_HIST)
