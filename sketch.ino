
#include <Wire.h>
#include <U8g2lib.h>
#include <Preferences.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <WebServer.h>
#include <math.h>
#include <stdio.h>

// =================================
// CONFIGURACION GENERAL
// =================================

#define SIMULACION_WOKWI 1

#if SIMULACION_WOKWI

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(
  U8G2_R0, U8X8_PIN_NONE
);

#else

U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(
  U8G2_R0, U8X8_PIN_NONE
);

#endif

const int pinSensor = 27;
const int pinCS = 26;
// MODULO 10: Indicadores y alarmas
const int pinLedVerde = 32;
const int pinLedRojo = 33;
const int pinBuzzer = 25;
const int pinBotonUnidades = 13;
int modoUnidades = 0;
// MODULO 10.2: Alarma de flujo bajo

double caudalReferencia = 0.0;

const double umbralAlarma = 0.40;
const double umbralRecuperacion = 0.60;

const unsigned long tiempoConfirmacionAlarma = 3000;

bool alarmaFlujo = false;
bool bajoPendiente = false;

unsigned long inicioFlujoBajo = 0;
// =================================
// VARIABLES DE MEDICION
// =================================

volatile unsigned long pulsos = 0;

unsigned long pulsosAnteriores = 0;
unsigned long tiempoAnterior = 0;

const unsigned long intervalo = 1000;

float frecuencia = 0.0;
double caudal = 0.0;
//modulo 9.1: filtro digital EMA
double caudalFiltrado = 0.0;
const double alfaFiltro = 0.3;
bool filtroInicializado = false;
double volumenTotal = 0.0;

double Kf = 450.0;
double KfPendiente = 0.0;

String comando = "";
bool descartarComando = false;

// =================================
// MEMORIA NVS
// =================================

Preferences memoria;

struct DatosGuardados {
  double volumen;
  double factor;
};

DatosGuardados respaldo = {0.0, 450.0};

bool memoriaLista = false;
bool hayRespaldo = false;

bool guardadoSolicitado = false;
bool reinicioSolicitado = false;
bool flujoPendiente = false;

unsigned long ultimoGuardado = 0;
unsigned long ultimoFlujo = 0;

const unsigned long intervaloGuardado = 60000;
const unsigned long esperaSinFlujo = 5000;

// =================================
// TARJETA MICROSD
// =================================

bool sdLista = false;

const unsigned long intervaloSD = 10000;

unsigned long ultimoRegistroSD = 0;

double volumenAnteriorSD = 0.0;

char archivoSD[20];

// =================================
// COMUNICACION WIFI
// =================================

WebServer servidor(80);

bool wifiLista = false;
bool servidorIniciado = false;

const char* nombreRed = "Caudalimetro";
const char* claveRed = "CambiarClave123";

// =================================
// PAGINA WEB
// =================================

const char paginaWeb[] PROGMEM = R"HTML(

<!DOCTYPE html>
<html lang="es">
<head>

<meta charset="UTF-8">
<meta name="viewport"
      content="width=device-width, initial-scale=1">

<title>Caudalimetro V0.8</title>

<style>

* {
  box-sizing: border-box;
}

body {
  background: #111d29;
  color: #ffffff;
  font-family: Arial, sans-serif;
  margin: 0;
  padding: 20px;
}

.contenedor {
  max-width: 750px;
  margin: auto;
}

h1 {
  margin-bottom: 5px;
  color: #7dd3fc;
}

.subtitulo {
  color: #94a3b8;
}

.panel {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 12px;
  margin-top: 20px;
}

.tarjeta {
  background: #1e2e3e;
  padding: 18px;
  border-radius: 12px;
  overflow-wrap: anywhere;
}

.etiqueta {
  color: #94a3b8;
  font-size: 13px;
}

.valor {
  font-size: clamp(20px, 5vw, 36px);
  font-weight: bold;
  margin: 10px 0;
}

.azul {
  color: #7dd3fc;
}

.verde {
  color: #86efac;
}

.estado {
  margin-top: 20px;
  background: #1e2e3e;
  padding: 15px;
  border-radius: 10px;
}

.boton {
  display: block;
  margin-top: 20px;
  padding: 15px;
  background: #2563eb;
  text-decoration: none;
  color: white;
  text-align: center;
  border-radius: 10px;
}

.pie {
  color: #94a3b8;
  text-align: center;
  margin-top: 20px;
  font-size: 12px;
}

</style>
</head>

<body>

<div class="contenedor">

  <h1>Caudalímetro</h1>

  <div class="subtitulo">
    Estación de monitoreo V0.8
  </div>

  <div class="panel">

    <div class="tarjeta">
      <div class="etiqueta">Caudal actual</div>
      <div class="valor azul" id="caudal">--</div>
      L/min
    </div>

    <div class="tarjeta">
      <div class="etiqueta">Volumen acumulado</div>
      <div class="valor verde" id="volumen">--</div>
      Litros
    </div>

    <div class="tarjeta">
      <div class="etiqueta">Frecuencia</div>
      <div class="valor" id="frecuencia">--</div>
      Hz
    </div>

    <div class="tarjeta">
      <div class="etiqueta">Calibración activa</div>
      <div class="valor" id="factor">--</div>
      pulsos/L
    </div>

  </div>

  <div class="estado">

    <div id="flujo">Esperando datos...</div>

    <br>

    <div id="sd">MicroSD: --</div>

  </div>

  <a class="boton" href="/descargar">
    Descargar historial CSV
  </a>

  <div class="pie" id="conexion">
    Conectando con ESP32...
  </div>

</div>

<script>

async function actualizar() {

  try {

    const respuesta = await fetch(
      "/datos",
      {cache: "no-store"}
    );

    if (!respuesta.ok) {
      throw new Error("Error HTTP");
    }

    const datos = await respuesta.json();

    document.getElementById("caudal").textContent =
      datos.caudal.toFixed(2);

    document.getElementById("volumen").textContent =
      datos.volumen.toFixed(2);

    document.getElementById("frecuencia").textContent =
      datos.frecuencia.toFixed(2);

    document.getElementById("factor").textContent =
      datos.factor.toFixed(2);

    document.getElementById("flujo").textContent =
      datos.flujo
        ? "Flujo detectado"
        : "Sin pulsos";

    document.getElementById("sd").textContent =
      datos.microSD
        ? "MicroSD disponible"
        : "MicroSD no disponible";

    document.getElementById("conexion").textContent =
      "Conectado al ESP32";

  } catch(error) {

    document.getElementById("conexion").textContent =
      "Conexion perdida. Datos sin actualizar.";

  }

  setTimeout(actualizar, 1000);
}

actualizar();

</script>

</body>
</html>

)HTML";

// =================================
// MODULO 1: ADQUISICION DE PULSOS
// =================================

void IRAM_ATTR contarPulso() {
  pulsos++;
}

// =================================
// MODULO 7.1: MEMORIA NVS
// =================================

void cargarDatos() {

  memoriaLista = memoria.begin(
    "caudalimetro", false
  );

  if (!memoriaLista) {
    Serial.println("ERROR: NVS no disponible.");
    return;
  }

  DatosGuardados datos;

  if (memoria.isKey("estado1") &&
      memoria.getBytesLength("estado1") == sizeof(datos) &&
      memoria.getBytes("estado1", &datos, sizeof(datos))
        == sizeof(datos) &&
      isfinite(datos.volumen) &&
      datos.volumen >= 0 &&
      isfinite(datos.factor) &&
      datos.factor > 0) {

    volumenTotal = datos.volumen;
    Kf = datos.factor;

    respaldo = datos;
    hayRespaldo = true;

    Serial.println("Datos recuperados de NVS.");

  } else {

    Serial.println("Sin respaldo valido.");

  }

  Serial.printf(
    "Volumen inicial: %.3f L\n",
    volumenTotal
  );

  Serial.printf(
    "Factor recuperado: %.4f pulsos/L\n",
    Kf
  );
}

bool guardarDatos() {

  ultimoGuardado = millis();

  if (!memoriaLista) {
    Serial.println("ERROR: NVS no disponible.");
    return false;
  }

  if (hayRespaldo &&
      volumenTotal == respaldo.volumen &&
      Kf == respaldo.factor) {

    Serial.println("NVS: sin cambios.");
    return true;
  }

  DatosGuardados datos = {
    volumenTotal,
    Kf
  };

  size_t bytes = memoria.putBytes(
    "estado1",
    &datos,
    sizeof(datos)
  );

  if (bytes != sizeof(datos)) {
    Serial.println("ERROR al guardar NVS.");
    return false;
  }

  respaldo = datos;
  hayRespaldo = true;

  Serial.println("Datos guardados en NVS.");

  Serial.printf(
    "Volumen guardado: %.3f L\n",
    volumenTotal
  );

  Serial.printf(
    "Factor guardado: %.4f pulsos/L\n",
    Kf
  );

  return true;
}

// =================================
// MODULO 7.2: TARJETA MICROSD
// =================================

void iniciarSD() {

  SPI.begin(18, 19, 23, pinCS);

  if (!SD.begin(pinCS)) {
    Serial.println("ERROR: MicroSD no disponible.");
    return;
  }

  for (int i = 1; i <= 9999; i++) {

    snprintf(
      archivoSD,
      sizeof(archivoSD),
      "/log%04d.csv",
      i
    );

    if (!SD.exists(archivoSD)) {

      File archivo = SD.open(
        archivoSD,
        FILE_WRITE
      );

      if (!archivo) {
        Serial.println("ERROR al crear CSV.");
        return;
      }

      size_t escritos = archivo.println(
        "tiempo_s,caudal_promedio_L_min,"
        "volumen_intervalo_L,volumen_total_L"
      );

      archivo.close();

      if (escritos == 0) {
        Serial.println("ERROR en encabezado CSV.");
        return;
      }

      sdLista = true;

      Serial.println("MicroSD inicializada.");
      Serial.print("Archivo: ");
      Serial.println(archivoSD);

      return;
    }
  }

  Serial.println("ERROR: Sin nombres disponibles.");
}

void registrarSD(
  unsigned long tiempoActual,
  bool forzar = false
) {

  if (!sdLista) {
    return;
  }

  unsigned long deltaTms =
    tiempoActual - ultimoRegistroSD;

  if (deltaTms == 0) {
    return;
  }

  if (!forzar && deltaTms < intervaloSD) {
    return;
  }

  double deltaV =
    volumenTotal - volumenAnteriorSD;

  double deltaT =
    deltaTms / 1000.0;

  double caudalPromedio =
    60.0 * deltaV / deltaT;

  File archivo = SD.open(
    archivoSD,
    FILE_APPEND
  );

  if (!archivo) {
    Serial.println("ERROR al abrir CSV.");
    sdLista = false;
    return;
  }

  size_t escritos = archivo.printf(
    "%.3f,%.4f,%.4f,%.4f\n",
    tiempoActual / 1000.0,
    caudalPromedio,
    deltaV,
    volumenTotal
  );

  archivo.close();

  if (escritos == 0) {
    Serial.println("ERROR al escribir CSV.");
    sdLista = false;
    return;
  }

  ultimoRegistroSD = tiempoActual;
  volumenAnteriorSD = volumenTotal;

  Serial.println("Registro guardado en microSD.");
}
void registrarEvento(const char* evento) {

    if (!sdLista) {
        return;
    }

    File archivo = SD.open("/eventos.csv", FILE_APPEND);

    if (!archivo) {
        Serial.println("ERROR al abrir eventos.csv");
        sdLista = false;
        return;
    }

    if (archivo.size() == 0) {
        archivo.println(
            "sesion,tiempo_s,evento,caudal_L_min,volumen_total_L"
        );
    }

    size_t escritos = archivo.printf(
        "%s,%.3f,%s,%.4f,%.4f\n",
        archivoSD,
        millis() / 1000.0,
        evento,
        caudal,
        volumenTotal
    );

    archivo.close();

    if (escritos > 0) {
        Serial.print("Evento guardado: ");
        Serial.println(evento);
    } else {
        Serial.println("ERROR al guardar evento.");
        sdLista = false;
    }
}
void leerHistorial(const char* ruta) {

  if (!sdLista) {
    Serial.println("MicroSD no disponible.");
    return;
  }

  File archivo = SD.open(
    ruta,
    FILE_READ
  );

  if (!archivo) {
    Serial.println("ERROR al leer CSV.");
    return;
  }

  Serial.println();
  Serial.println("=== HISTORIAL CSV ===");
  Serial.println(ruta);

  int lineas = 0;
  int bytes = 0;

  while (archivo.available() &&
         lineas < 20 &&
         bytes < 2048) {

    char c = archivo.read();

    Serial.write(c);
    bytes++;

    if (c == '\n') {
      lineas++;
    }
  }

  archivo.close();

  Serial.println();
  Serial.println("=== FIN DE VISTA PREVIA ===");
}

// =================================
// MODULO 8: GENERACION DE DATOS JSON
// =================================

String generarJSON() {

  char datos[320];

  snprintf(
    datos,
    sizeof(datos),

    "{"
    "\"caudal\":%.4f,"
    "\"volumen\":%.4f,"
    "\"frecuencia\":%.4f,"
    "\"factor\":%.4f,"
    "\"flujo\":%s,"
    "\"microSD\":%s"
    "}",

    caudal,
    volumenTotal,
    frecuencia,
    Kf,
    frecuencia > 0 ? "true" : "false",
    sdLista ? "true" : "false"
  );

  return String(datos);
}

// =================================
// MODULO 8: SERVIDOR WEB
// =================================

void iniciarServidor() {

  if (servidorIniciado) {
    return;
  }

  // Pagina principal
  servidor.on("/", HTTP_GET, []() {

    servidor.send_P(
      200,
      "text/html; charset=utf-8",
      paginaWeb
    );

  });

  // Datos de medicion
  servidor.on("/datos", HTTP_GET, []() {

    servidor.sendHeader(
      "Cache-Control",
      "no-store"
    );

    servidor.send(
      200,
      "application/json",
      generarJSON()
    );

  });

  // Descarga del historial actual
  servidor.on("/descargar", HTTP_GET, []() {

    if (!sdLista) {

      servidor.send(
        503,
        "text/plain",
        "MicroSD no disponible"
      );

      return;
    }

    File archivo = SD.open(
      archivoSD,
      FILE_READ
    );

    if (!archivo) {

      servidor.send(
        404,
        "text/plain",
        "Archivo no encontrado"
      );

      return;
    }

    String nombre = String(archivoSD + 1);

    servidor.sendHeader(
      "Content-Disposition",
      String("attachment; filename=\"") +
      nombre + "\""
    );

    servidor.streamFile(
      archivo,
      "text/csv"
    );

    archivo.close();

  });

  servidor.onNotFound([]() {

    servidor.send(
      404,
      "text/plain",
      "Ruta no encontrada"
    );

  });

  servidor.begin();

  servidorIniciado = true;

  Serial.println("Servidor HTTP iniciado.");

#if SIMULACION_WOKWI

  Serial.print("IP virtual: ");
  Serial.println(WiFi.localIP());

#else

  Serial.println("Direccion: http://192.168.4.1");

#endif
}

// =================================
// MODULO 8: CONEXION WIFI
// =================================

void iniciarWiFi() {

#if SIMULACION_WOKWI

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    "Wokwi-GUEST",
    "",
    6
  );

  Serial.println("Conectando a Wokwi-GUEST...");

#else

  WiFi.mode(WIFI_AP);

  wifiLista = WiFi.softAP(
    nombreRed,
    claveRed
  );

  if (wifiLista) {

    Serial.println("Red WiFi creada.");
    Serial.print("SSID: ");
    Serial.println(nombreRed);

    iniciarServidor();

  } else {

    Serial.println("ERROR al iniciar WiFi.");

  }

#endif
}

void atenderWiFi() {

#if SIMULACION_WOKWI

  bool conectado =
    WiFi.status() == WL_CONNECTED;

  if (conectado && !wifiLista) {

    wifiLista = true;

    Serial.println("WiFi conectado.");

    iniciarServidor();

  } else if (!conectado && wifiLista) {

    wifiLista = false;

    Serial.println("WiFi desconectado.");

  }

#endif

  if (wifiLista && servidorIniciado) {
    servidor.handleClient();
  }
}

// =================================
// MODULO 5: CALIBRACION Y COMANDOS
// =================================

void procesarComando(String entrada) {

  entrada.trim();

  if (entrada == "K") {

    Serial.printf(
      "Factor actual: %.4f pulsos/L\n",
      Kf
    );

 } else if (entrada == "L") {

    leerHistorial(archivoSD);

} else if (entrada == "E") {

    leerHistorial("/eventos.csv");

} else if (entrada == "G") {
    guardadoSolicitado = true;

  } else if (entrada == "R") {

    reinicioSolicitado = true;
    guardadoSolicitado = true;

  } else if (entrada == "W") {

    Serial.println("=== DIAGNOSTICO WIFI ===");

    Serial.print("WiFi: ");
    Serial.println(
      wifiLista ? "Conectado" : "Desconectado"
    );

    Serial.print("Servidor HTTP: ");
    Serial.println(
      servidorIniciado ? "Iniciado" : "Detenido"
    );

    Serial.println("Datos JSON:");
    Serial.println(generarJSON());

    Serial.println("=== FIN DIAGNOSTICO ===");

  } else if (entrada.startsWith("CAL ")) {

    double pulsosCal;
    double volumenRef;
    char extra;

    int datos = sscanf(
      entrada.c_str(),
      "CAL %lf %lf %c",
      &pulsosCal,
      &volumenRef,
      &extra
    );

    if (datos == 2 &&
        isfinite(pulsosCal) &&
        isfinite(volumenRef) &&
        pulsosCal > 0 &&
        pulsosCal == floor(pulsosCal) &&
        volumenRef > 0) {

      double nuevoKf =
        pulsosCal / volumenRef;

      if (isfinite(nuevoKf) &&
          nuevoKf >= 1 &&
          nuevoKf <= 100000) {

        KfPendiente = nuevoKf;

        Serial.println("Calibracion aceptada.");

      } else {

        Serial.println("Factor invalido.");

      }

    } else {

      Serial.println(
        "Datos de calibracion invalidos."
      );

    }

  } else {

    Serial.println("Comando no reconocido.");

  }
}

void leerSerial() {

  while (Serial.available() > 0) {

    char caracter = Serial.read();

    if (caracter == '\n' || caracter == '\r') {

      if (!descartarComando &&
          comando.length() > 0) {

        procesarComando(comando);

      }

      comando = "";
      descartarComando = false;

    } else if (!descartarComando) {

      if (comando.length() < 80) {

        comando += caracter;

      } else {

        descartarComando = true;

        Serial.println("Comando demasiado largo.");

      }
    }
  }
}

// =================================
// MODULO 6: INTERFAZ OLED
// =================================
 
void actualizarPantalla() {

    char textoCaudal[24];
    char textoVolumen[24];

    double caudalMostrar = caudalFiltrado;
    double volumenMostrar = volumenTotal;

    const char* unidadCaudal = "L/min";
    const char* etiquetaVolumen = "TOTAL L";

    const char* formatoCaudal = "%.2f";
    const char* formatoVolumen = "%.2f";

    if (modoUnidades == 1) {

        // Metros cubicos
        caudalMostrar *= 0.06;
        volumenMostrar /= 1000.0;

        unidadCaudal = "m3/h";
        etiquetaVolumen = "TOT m3";

        formatoCaudal = "%.3f";
        formatoVolumen = "%.4f";

    } else if (modoUnidades == 2) {

        // Galones estadounidenses
        caudalMostrar /= 3.785411784;
        volumenMostrar /= 3.785411784;

        unidadCaudal = "GPM";
        etiquetaVolumen = "TOT gal";
    }

    snprintf(
        textoCaudal,
        sizeof(textoCaudal),
        formatoCaudal,
        caudalMostrar
    );

    snprintf(
        textoVolumen,
        sizeof(textoVolumen),
        formatoVolumen,
        volumenMostrar
    );

  oled.clearBuffer();

  oled.setFont(u8g2_font_5x7_tf);

  oled.drawStr(0, 7, "CAUDALIMETRO");
  oled.drawStr(106, 7, "V0.8");

  oled.drawHLine(0, 10, 128);

  // Caudal
  oled.setFont(u8g2_font_5x7_tf);
  oled.drawStr(0, 18, "CAUDAL");

  oled.setFont(u8g2_font_logisoso18_tf);

  if (oled.getStrWidth(textoCaudal) > 96) {
    oled.setFont(u8g2_font_6x10_tf);
  }

  oled.drawStr(0, 38, textoCaudal);

  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(
    128 - oled.getStrWidth(unidadCaudal),
    38,
    unidadCaudal
);

  oled.drawHLine(0, 42, 128);

  // Volumen
  oled.drawStr(0, 53, etiquetaVolumen);

  int anchoVolumen =
    oled.getStrWidth(textoVolumen);

  if (anchoVolumen > 80) {

    oled.setFont(u8g2_font_5x7_tf);

    anchoVolumen =
      oled.getStrWidth(textoVolumen);
  }

  oled.drawStr(
    128 - anchoVolumen,
    53,
    textoVolumen
  );

  // Estado
  oled.setFont(u8g2_font_5x7_tf);

  if (frecuencia > 0) {

    oled.drawDisc(3, 60, 2);
    oled.drawStr(10, 63, "FLUJO");

  } else {

    oled.drawCircle(3, 60, 2);
    oled.drawStr(10, 63, "SIN PULSOS");

  }

  // Indicador SD
  oled.drawStr(
    83, 63,
    sdLista ? "SD" : "SDX"
  );

  // Indicador WiFi
  oled.drawStr(
    113, 63,
    wifiLista ? "W" : "WX"
  );

  oled.sendBuffer();
}

// =================================
// CONFIGURACION INICIAL
// =================================

// MODULO 10.2: Control de alarma
void actualizarAlarmaFlujo(unsigned long tiempoActual) {

    // Actualizar referencia durante el flujo normal
    if (!alarmaFlujo && caudal > 0.0) {
        if (caudalFiltrado > caudalReferencia) {
            caudalReferencia = caudalFiltrado;
        }
    }

    if (alarmaFlujo) {

        // Recuperacion del suministro
        if (caudal > 0.0 &&
            caudal >= caudalReferencia * umbralRecuperacion) {

            alarmaFlujo = false;
            bajoPendiente = false;
            caudalReferencia = caudal;

            Serial.println("Flujo recuperado.");
            Serial.println("Flujo recuperado.");
        }

    } else if (flujoPendiente &&
               caudalReferencia >= 1.0 &&
               caudal > 0.0 &&
               caudal < caudalReferencia * umbralAlarma) {

        if (!bajoPendiente) {

            bajoPendiente = true;
            inicioFlujoBajo = tiempoActual;

        } else if (tiempoActual - inicioFlujoBajo
                   >= tiempoConfirmacionAlarma) {

            alarmaFlujo = true;
            bajoPendiente = false;

            Serial.println("ALARMA: Flujo bajo detectado.");
            Serial.println("ALARMA: Flujo bajo detectado.");
        }

    } else {

        bajoPendiente = false;
    }

    // Reiniciar referencia al terminar un flujo normal
    if (!flujoPendiente && !alarmaFlujo) {
        caudalReferencia = 0.0;
    }
}

// MODULO 10.3: Indicador de alarma

void actualizarLedRojo() {

    static bool huboFlujo = false;
    static bool estadoAnterior = false;
    static bool sonidoAnterior = false;

    bool encenderRojo = false;
    bool sonar = false;

    if (flujoPendiente) {
        huboFlujo = true;
    }

    if (!flujoPendiente && huboFlujo) {

        // Suministro interrumpido
        encenderRojo = true;

    } else if (alarmaFlujo && flujoPendiente) {

        // Alarma visual y sonora sincronizada
        encenderRojo = (millis() / 500) % 2 == 0;
        sonar = encenderRojo;
    }

    // Control del LED
    if (encenderRojo != estadoAnterior) {

        digitalWrite(pinLedRojo,
                     encenderRojo ? HIGH : LOW);

        estadoAnterior = encenderRojo;
    }

    // Control del buzzer
    if (sonar != sonidoAnterior) {

        if (sonar) {
            tone(pinBuzzer, 1500);
        } else {
            noTone(pinBuzzer);
        }

        sonidoAnterior = sonar;
    }
}

// Lectura del boton sin bloqueos
void leerBotonUnidades() {

    static bool ultimaLectura = HIGH;
    static bool estadoEstable = HIGH;
    static unsigned long tiempoCambio = 0;

    bool lectura = digitalRead(pinBotonUnidades);

    unsigned long ahora = millis();

    if (lectura != ultimaLectura) {

        ultimaLectura = lectura;
        tiempoCambio = ahora;
    }

    if (ahora - tiempoCambio >= 40 &&
        lectura != estadoEstable) {

        estadoEstable = lectura;

        if (estadoEstable == LOW) {

            modoUnidades = (modoUnidades + 1) % 3;
            // Guardar unidad seleccionada en NVS
if (memoriaLista) {
    if (memoria.putUChar("unidad", modoUnidades) != 1) {
        Serial.println("Error al guardar la unidad.");
    }
}

            actualizarPantalla();
        }
    }
}


void setup() {

  Serial.begin(115200);

  Serial.println("Caudalimetro V0.8");

  cargarDatos();
  // Recuperar la unidad de medida seleccionada
if (memoriaLista) {
    uint8_t unidadGuardada = memoria.getUChar("unidad", 0);

    modoUnidades = unidadGuardada <= 2 ? unidadGuardada : 0;
}

  Wire.begin(21, 22);

  oled.setI2CAddress(0x3C * 2);
  oled.begin();

  iniciarSD();

  pinMode(pinSensor, INPUT);
pinMode(pinLedVerde, OUTPUT);
pinMode(pinLedRojo, OUTPUT);
pinMode(pinBuzzer, OUTPUT);
pinMode(pinBotonUnidades, INPUT_PULLUP);

digitalWrite(pinLedVerde, LOW);
digitalWrite(pinLedRojo, LOW);
digitalWrite(pinBuzzer, LOW);
  tiempoAnterior = millis();
  ultimoGuardado = tiempoAnterior;
  ultimoRegistroSD = tiempoAnterior;

  volumenAnteriorSD = volumenTotal;

  attachInterrupt(
    digitalPinToInterrupt(pinSensor),
    contarPulso,
    RISING
  );

  iniciarWiFi();

  actualizarPantalla();

  Serial.println("Sistema iniciado.");

  Serial.println(
    "Comandos: K | CAL pulsos litros | G | R | L | E | W"
  );
}

// =================================
// PROGRAMA PRINCIPAL
// =================================

void loop() {

  leerSerial();

  atenderWiFi();
  actualizarLedRojo();
  leerBotonUnidades();
  unsigned long tiempoActual = millis();

  if (tiempoActual - tiempoAnterior >= intervalo) {

    unsigned long pulsosActuales = pulsos;

    unsigned long deltaN =
      pulsosActuales - pulsosAnteriores;

    double deltaT =
      (tiempoActual - tiempoAnterior) / 1000.0;

    // MODULO 2: Frecuencia
    frecuencia = deltaN / deltaT;

    // MODULO 3: Caudal
    caudal = 60.0 * frecuencia / Kf;
    // MODULO 9.1: Filtrado del caudal
if (!filtroInicializado) {
    caudalFiltrado = caudal;
    filtroInicializado = true;
} else {
    caudalFiltrado =
        alfaFiltro * caudal +
        (1.0 - alfaFiltro) * caudalFiltrado;
}

    // MODULO 4: Volumen
    double deltaV =
      (double)deltaN / Kf;

    volumenTotal += deltaV;

    pulsosAnteriores = pulsosActuales;
    tiempoAnterior = tiempoActual;

    if (deltaN > 0) {

      ultimoFlujo = tiempoActual;
      flujoPendiente = true;

    }

    // MODULO 6: Pantalla
    actualizarPantalla();

    // MODULO 7.2: MicroSD
    registrarSD(tiempoActual);

    // Monitor serial
    Serial.printf(
    "N total: %lu | Frecuencia: %.2f Hz"
    " | Caudal: %.3f L/min"
    " | Filtrado: %.3f L/min"
    " | Volumen: %.3f L\n",
    pulsosActuales,
    frecuencia,
    caudal,
    caudalFiltrado,
    volumenTotal
);
    // MODULO 5: Calibracion
    if (KfPendiente > 0.0) {

      Kf = KfPendiente;
      filtroInicializado = false;
      KfPendiente = 0.0;

      guardadoSolicitado = true;

      Serial.printf(
        "Nuevo Kf aplicado: %.4f\n",
        Kf
      );
    }

    // MODULO 7.1: Guardado NVS
    bool guardadoPeriodico =
      tiempoActual - ultimoGuardado
      >= intervaloGuardado;

    bool finDeFlujo =
      flujoPendiente &&
      tiempoActual - ultimoFlujo
      >= esperaSinFlujo;

    if (finDeFlujo) {

      flujoPendiente = false;
      caudalFiltrado = 0.0;
      filtroInicializado = false;
      actualizarPantalla();

      Serial.println("Fin de flujo detectado.");
      registrarEvento("FIN_DE_FLUJO");

      registrarSD(tiempoActual, true);

    }
    // MODULO 10.1: Indicador de presencia de flujo
digitalWrite(
    pinLedVerde,
    flujoPendiente ? HIGH : LOW
    );

     actualizarAlarmaFlujo(tiempoActual);
     
    if (guardadoPeriodico ||
        finDeFlujo ||
        guardadoSolicitado ||
        reinicioSolicitado) {

      bool exito = guardarDatos();

      guardadoSolicitado = false;

      if (reinicioSolicitado) {

        reinicioSolicitado = false;

        if (exito) {

          registrarSD(tiempoActual, true);

          Serial.println("Reiniciando ESP32...");

          Serial.flush();

          ESP.restart();

        } else {

          Serial.println("Reinicio cancelado.");

        }
      }
    }
    // MODULO 10.2: Alarma de flujo bajo

double caudalReferencia = 0.0;

const double umbralAlarma = 0.40;
const double umbralRecuperacion = 0.60;

const unsigned long tiempoConfirmacionAlarma = 3000;

bool alarmaFlujo = false;
bool bajoPendiente = false;

unsigned long inicioFlujoBajo = 0;

// MODULO 11: Selector de unidades
const int pinBotonUnidades = 13;
int modoUnidades = 0;


  }
}

