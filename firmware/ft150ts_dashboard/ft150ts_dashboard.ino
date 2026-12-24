/*
  ================================================================
   DASHBOARD FT150TS  -  firmware completo en un solo archivo
   ESP32-S3 DevKitC-1  +  LCD 20x4 I2C
   Versión 1.2 (con app Android e iPhone por Bluetooth)
  ================================================================
   Placa en Arduino IDE: "ESP32S3 Dev Module"  (core esp32 3.2.1; NO 3.3)
   Flash Size:           16MB · PSRAM: "OPI PSRAM" (N16R8)
   Partition Scheme:     "16M Flash (3MB APP/9.9MB FATFS)"  (desde v1.6)
                         Dos copias del firmware de 3 MB: así la app lo puede actualizar por Bluetooth (OTA).
                         (Antes "Huge APP", que no tiene segunda copia. Cambiar de esquema borra lo guardado en la
                          tarjeta la primera vez: odómetro, calibraciones.)
   USB CDC On Boot:      Enabled (para ver el Serial por el USB nativo)

   Librerías (Library Manager):
     LiquidCrystal I2C   (Frank de Brabander)
     TinyGPSPlus         (Mikal Hart)
     RTClib              (Adafruit)  -> instala también Adafruit BusIO
     OneWire             (Paul Stoffregen)
     DallasTemperature   (Miles Burton)
     Adafruit NeoPixel   (Adafruit)

   Todo valor marcado con   // <-- X   es de ejemplo: cámbialo por
   el real de tu moto o de tus piezas cuando lo tengas.

   Controles:
     ARRIBA / ABAJO = cambiar de pantalla
     OK corto       = seleccionar dentro de la pantalla
     OK largo (1s)  = ejecutar / cambiar lo seleccionado
                      (en pantallas sin acción, regresa a la principal)
   Consola Serial (115200): escribe "ayuda".

   IPHONE (sin instalar nada en el iPhone):
     iPhone > Ajustes > Bluetooth > "FT150TS" > Vincular, y acepta
     "Compartir notificaciones del sistema". Desde ahí la moto recibe
     tus notificaciones (ANCS), la canción que suena y la controla (AMS)
     y toma la hora del iPhone (CTS). Puede estar conectado al mismo
     tiempo que la app de Android.
     Pantalla "IPHONE": OK = play/pausa, OK largo = siguiente canción.
     Llamada entrante: OK = contestar, OK largo = colgar/rechazar.

   MAPA DE CONEXIONES: PLACA BASE B v2.3 (pcb/diseno.py, guía pcb/ARMADO.md) con la ESP32-S3 N16R8 ancha
   GPIO1  <- batería 12V por divisor 100k/22k (+100nF)          GPIO2  <- flotador de la gasolina (J10)
   GPIO4  <- celda 3.7 V por divisor 100k/100k                  GPIO43 -> carga de la celda (alto = 5 V al TP4056)
   GPIO5  <- INT del MPU6050 en el conector J11 "LDR" (alarma de movimiento; la luz la manda el teléfono)
   GPIO6/7/15 <- botones ARRIBA / ABAJO / OK (a GND, J14)
   GPIO8/9 <> I2C: LCD (J13, a 5 V por 2N7000), RTC DS3231, MPU6050 0x69 y la placa E (J12)
   GPIO10-13 <> SD (J15)        GPIO14 <> DS18B20 (J9)        GPIO16 <- RPM (bobina, PC817, J4)
   GPIO17 <- Hall (J7)          GPIO48 <- quickshifter (J8)    GPIO39 -> tira WS2812B (J17)
   Entradas aisladas (PC817; el pin lee LOW cuando el cable tiene voltaje):
   GPIO21 <- LLAVE (J5)   GPIO18 <- ENT1 neutral (J6)   GPIO3 <- ENT2 freno   GPIO46 <- ENT3 direccionales
   GPIO40 -> relevador 1 (bloqueo anti-robo)   GPIO38 -> relevador 2   GPIO45 -> relevador 3   (alto = prendido)
   GPIO44 -> salida aislada (J19)              GPIO47 -> corte de chispa (PC817 + IRF840, J18)
   GPIO41 <- TX del GPS   GPIO42 -> RX del GPS (J16)
  ================================================================
*/

// ================================================================
// 0) INTERRUPTORES GENERALES
// ================================================================
#define MODO_SIMULADOR 0   // 1 = Velxio / Wokwi   0 = placa real en la moto (la copia para el simulador está en firmware/simulador_wokwi)
// En modo simulador: sin íconos personalizados (el simulador no los dibuja),
// sin WiFi, sin Bluetooth, sin dormir, y arranca directo en modo demo.

#if MODO_SIMULADOR
  #define USAR_WIFI       0
  #define USAR_BLE        0
  #define USAR_DORMIR     0
  #define USAR_ICONOS     0
  #define DEMO_AL_INICIAR 1
#else
  #define USAR_WIFI       1
  #define USAR_BLE        1
  #define USAR_DORMIR     1
  #define USAR_ICONOS     1
  #define DEMO_AL_INICIAR 0
#endif

#define USAR_IGNICION 1    // 1 = hay cable de ignición (llave) conectado al ESP32
#define USAR_LLAVERO  USAR_WIFI   // llavero TamaXOF por ESP-NOW (llavero/): llave sin contraseña y botón de paro
#define USAR_PLACA_E  1    // 1 = busca la placa E (PCF8574 0x20) sola cada 5 s: si no está, no pasa nada y la app no
                           //     la muestra. 0 = ni la busca (el bus I2C queda solo para LCD, reloj y MPU)

// Corte de chispa (limitador de RPM, launch control y quickshifter). Pon 1 SOLO cuando ya
// tengas armado el corte de chispa (placa base v2.1: PC817 + IRF840; ver firmware/HARDWARE-CORTE-CHISPA.md)
// y hayas puesto el pin en PIN_CORTE_CHISPA. Con 0 no se compila nada que toque la chispa.
// Aun con 1, cada función arranca apagada y se prende desde la app.
#define USAR_CORTE_CHISPA 0

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Preferences.h>
#include <LiquidCrystal_I2C.h>
#include <TinyGPSPlus.h>
#include <RTClib.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_NeoPixel.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#if USAR_WIFI
  #include <WiFi.h>
  #include <WebServer.h>
  #include <HTTPClient.h>
  #include <NetworkClientSecure.h>
  #include <ESPmDNS.h>             // encontrar la S3 del cuarto (cuarto.local) para el bot compartido
  #include "certificados.h"        // raíces de api.telegram.org (bot de Telegram)
#endif
#include <Update.h>                // actualizar el firmware desde la app (OTA)
#include <esp_ota_ops.h>
#if USAR_BLE
  #include <BLEDevice.h>
  #include <BLEServer.h>
  #include <BLEUtils.h>
  #include <BLE2902.h>
  #include <BLEClient.h>
  #include <BLESecurity.h>
#endif

#if USAR_LLAVERO
  #include "tamaxof_moto.h"        // copia de llavero/moto (la pone llavero/generar_secreto.py junto con la clave)
#endif

#define FW_VERSION "v1.9"

// ================================================================
// 1) TAMAÑOS Y TIPOS
//    (van hasta arriba para que el Arduino IDE los reconozca al
//     generar los prototipos automáticos de las funciones)
// ================================================================
const uint8_t NUM_MARCHAS = 5;
const uint8_t NUM_MANT    = 5;
const uint8_t NUM_RUTAS   = 8;
const uint8_t NUM_LEDS    = 8;
const uint8_t BINS_RPM    = 26;   // bloques de 500 rpm (0 - 13000)
const uint8_t NUM_EVT_RAM = 6;

enum Evento : uint8_t { EV_NINGUNO, EV_ARRIBA, EV_ABAJO, EV_OK, EV_OK_LARGO };

enum Vista : uint8_t {
  V_PRINCIPAL, V_IPHONE, V_VIAJE, V_COMPARAR, V_MANT, V_BATERIAS, V_DIAG, V_PISTA, V_AJUSTES, V_TOTAL
};

// Conexiones Bluetooth: la app de Android y/o el iPhone al mismo tiempo
const uint8_t MAX_CONEX = 3;
struct ConexionBle {
  bool     usada = false;
  uint16_t id = 0;          // conn_id de Bluedroid
  uint8_t  bda[6] = {0};    // dirección del teléfono
  uint8_t  tipoDir = 0;     // pública / aleatoria
  uint32_t desde = 0;       // millis() al conectarse
  bool     esApp = false;   // ya escribió en nuestros comandos (es la app Android)
  bool     esIphone = false;
  bool     revisada = false;
  bool     cifrada = false; // el enlace ya está cifrado (iPhone vinculado que se reconecta)
};

// Paquetes del iPhone que llegan por Bluetooth (se procesan fuera del hilo de BT)
struct PaqueteIos {
  uint8_t origen;     // 1 ANCS aviso, 2 ANCS datos, 3 AMS entidad, 4 AMS comandos, 10 orden local
  uint8_t len;
  uint8_t datos[200];
};

struct EstadoIphone {
  bool  conectado = false;     // vinculado y suscrito
  bool  ancs = false, ams = false;
  // música (AMS)
  char  titulo[64] = "", artista[56] = "", album[48] = "", app[20] = "";
  bool  sonando = false;
  float velocidad = 0, transcurrido = 0, duracion = 0, volumen = -1;
  uint32_t msInfo = 0;         // millis() en que llegó 'transcurrido'
  // llamada entrante (ANCS)
  bool  llamada = false;
  uint32_t llamadaUid = 0, llamadaMs = 0;
  char  llamadaDe[40] = "";
  bool  llamadaAcciones = false; // el iPhone permite contestar/colgar desde aquí
};

// Prototipos de lo nuevo (por si el IDE no los genera solo)
void aAscii(const char* src, char* dst, size_t n);
void cortarUtf8(char* dst, size_t n, const char* src);
bool iosMusica(uint8_t comando);
bool iosLlamada(uint8_t accion);
void iosOlvidar();
void filaTexto(uint8_t r, const char* txt);
void bleEvento(const char* json);        // aviso corto a la app por Bluetooth (sección 29b)
void bachesRevisar();                    // IA de baches (21f)
void semanaSumarViaje(float km, float litros, float vmax);
// Ojo: si una función tiene su prototipo escrito a mano, el IDE ya no lo genera solo; por eso van aquí arriba
void irADormir(bool porTimer);
String palabra(const String& s, int n);
bool tgListo();
float iaAceiteFraccion();               // IA del motor (21i)
int iaEmbraguePuntos(String& consejo);

enum Icono : uint8_t { ICO_BAT = 1, ICO_GAS, ICO_TEMP, ICO_ALERTA, ICO_BT, ICO_LLAVE, ICO_GPS };

enum TipoEvento : uint8_t {
  EVT_CAIDA, EVT_FRENADA, EVT_ACELERON, EVT_ARRANQUE, EVT_CORTE,
  EVT_SOBRE_RPM, EVT_BAT_BAJA, EVT_GAS_CRITICA, EVT_TEMP_ALTA, EVT_NO_CARGA, EVT_MOVIDA, EVT_VIBRA, EVT_TOTAL
};

struct DatosMoto {
  float vMoto   = NAN;   // V batería de la moto
  float vLipo   = NAN;   // V batería 18650 del sistema
  int   gasPct  = -1;    // 0-100
  float gasMv   = NAN;   // lectura cruda del sensor (para calibrar)
  float vel     = NAN;   // km/h elegida (Hall o GPS)
  float velHall = NAN;
  float velGps  = NAN;
  int   rpm     = -1;
  int   marcha  = -1;    // -1 desconocida, 0 neutral, 1..5
  bool  neutral = false;
  float tempC   = NAN;
  float incl    = NAN;   // grados respecto a la moto parada derecha
  float aFwd    = 0;     // g hacia adelante (+ acelera, - frena)
  bool  gpsFix  = false;
  double lat = 0, lon = 0;
  int   sats    = 0;
  int   luz     = -1;    // 0-100
  bool  ignicion = false;
  bool  freno = false;         // luz de freno prendida (ENT2)
  bool  direccional = false;   // alguna direccional parpadeando (ENT3)
  bool  dirOlvidada = false;   // la direccional lleva rato prendida rodando
  bool  vibraAlerta = false;   // la IA de vibraciones vio algo raro
};

struct Boton {
  uint8_t  pin;
  bool     estable, ultima;
  uint32_t tCambio, tPresion;
  bool     largoEmitido;
};

struct Glifo { char c; uint8_t ancho; uint8_t f[4]; };

struct Mant {
  char     nombre[10];
  uint16_t intKm;
  uint16_t intDias;
  float    kmUltimo;
  uint32_t epochUltimo;
};

struct Ruta {
  float    latI, lonI, latF, lonF;
  uint16_t veces;
  float    minProm, litProm;
};

struct Resumen {
  float    km;
  float    litros;
  uint32_t segMov;
  float    velMax;
  uint16_t viajes;
};

struct Viaje {
  bool     activo;
  uint32_t epochInicio;
  float    km;
  uint32_t msMov, msParado;
  float    velMax;
  float    gasRef, gasMin, litrosAcum;
  bool     tieneInicioGps;
  double   latI, lonI;
};

struct EventoReg { uint32_t epoch; uint8_t tipo; float valor; };

// Un componente del "estado de la moto" (21f): 0-100 y qué hacer
struct ItemSalud { const char* nombre; int puntos; String consejo; };

// Todo lo que se guarda en la memoria interna (sobrevive apagones)
struct Persistente {
  uint32_t magic;
  uint8_t  perfil;          // 0 ECO, 1 SPORT
  uint8_t  fuenteVel;       // 0 AUTO, 1 HALL, 2 GPS
  bool     autoBrillo;
  bool     wifiOn;
  bool     corteActivo;     // corte de motor (anti robo) persistente
  float    gasMvVacio, gasMvLleno;
  float    batFactor;
  float    ratioMarcha[NUM_MARCHAS];
  float    imuRef[3];
  float    odometro;
  uint32_t arranques;
  float    kmPorLitro;
  float    shiftAprendido[NUM_MARCHAS];
  Mant     mant[NUM_MANT];
  Ruta     rutas[NUM_RUTAS];
  Resumen  hoy, ayer, prom;
  uint32_t diaHoy;
  float    vReposo[7];
  uint32_t diaReposo;
  uint8_t  idxReposo;
  float    descMotoBase, descLipoBase;
  float    vMotoDormir, vLipoDormir;
  uint32_t epochDormir;
  uint32_t diaBackup;
  float    pistaMejor;
};

// Para que la consola funcione igual desde Serial o desde la página web
class TextoPrint : public Print {
 public:
  String s;
  size_t write(uint8_t c) override { s += (char)c; return 1; }
};

// ================================================================
// 2) CONFIGURACIÓN
// ================================================================

// ---------- Pines: placa base B v2.3 ----------
const uint8_t PIN_ADC_BATERIA  = 1;    // divisor 100k/22k de la batería 12V
const uint8_t PIN_ADC_GASOLINA = 2;    // sensor de flotador (divisor)
const uint8_t PIN_ADC_LIPO     = 4;    // divisor 100k/100k de la celda
const uint8_t PIN_ADC_LUZ      = 5;    // conector J11: LDR (si no está la INT del MPU, ver PIN_MPU_INT)
// INT del MPU6050 (alarma de movimiento): al conector J11 "LDR" (GPIO5, ya trae 10k a tierra). Es de los pocos
// pines que pueden despertar a la tarjeta dormida (0-21) que quedan en la placa B. Con esto la LDR no se usa: el
// brillo automático toma la luz del sensor del teléfono (la app la manda). -1 = J11 con la LDR, sin alarma.
const int8_t  PIN_MPU_INT      = 5;
const uint8_t PIN_ENT2         = 3;    // entrada aislada 2 (J6): ver FUNCION_ENT2
const uint8_t PIN_ENT3         = 46;   // entrada aislada 3 (J6): ver FUNCION_ENT3
const uint8_t PIN_RELE2        = 38;   // relevador 2 (J72), alto = prendido
const uint8_t PIN_RELE3        = 45;   // relevador 3 (J73), alto = prendido. Al arrancar debe estar en bajo: el
                                       // LED del PC817 a tierra lo asegura (si no, la flash no arranca)
const uint8_t PIN_SALIDA       = 44;   // salida aislada de colector abierto (J19, hasta 50 mA)
const uint8_t PIN_CARGA        = 43;   // alto = 5 V de la moto al TP4056 (carga la celda)
const uint8_t PIN_BTN_ARRIBA   = 6;
const uint8_t PIN_BTN_ABAJO    = 7;
const uint8_t PIN_BTN_OK       = 15;
const uint8_t PIN_I2C_SDA      = 8;    // LCD + RTC DS3231 + MPU6050
const uint8_t PIN_I2C_SCL      = 9;
const uint8_t PIN_SD_CS        = 10;
const uint8_t PIN_SD_MOSI      = 11;
const uint8_t PIN_SD_SCK       = 12;
const uint8_t PIN_SD_MISO      = 13;
const uint8_t PIN_DS18B20      = 14;   // temperatura motor (pull-up 4.7k a 3.3V)
const uint8_t PIN_RPM          = 16;   // salida del optoacoplador de la bobina
const uint8_t PIN_HALL         = 17;   // sensor Hall de velocidad
const uint8_t PIN_NEUTRAL      = 18;   // ENT1: cable del foco de neutral (optoacoplador)
const uint8_t PIN_IGNICION     = 21;   // llave ON (optoacoplador)
const uint8_t PIN_LEDS         = 39;   // tira WS2812B (shift light)
const uint8_t PIN_RELE         = 40;   // relevador 1: bloqueo anti-robo (corte de motor)
const uint8_t PIN_GPS_RX       = 41;   // aquí llega el TX del GPS
const uint8_t PIN_GPS_TX       = 42;   // va al RX del GPS
const int8_t  PIN_BACKLIGHT_PWM = -1;  // 47 si quitas el jumper del backpack y usas transistor
const int8_t  PIN_PERIF_EN      = -1;  // 3 si pones un MOSFET que apague GPS y LEDs al dormir

// Corte de chispa (solo con USAR_CORTE_CHISPA 1). -1 = no instalado.
const int8_t  PIN_CORTE_CHISPA  = 47;  // placa B: PC817 + IRF840 al cable de paro (solo se usa con USAR_CORTE_CHISPA 1)
const int8_t  PIN_QS_SENSOR     = 48;  // placa B: J8 (ojo: en la copia N16R8 el GPIO48 también lleva el LED RGB)
const bool CHISPA_ACTIVO_ALTO   = true;  // true = HIGH prende el IRF840 = cable de paro a tierra = sin chispa
const bool QS_ACTIVO_BAJO       = true;  // el sensor de la palanca manda a tierra al pisar

const bool RELE_ACTIVO_ALTO     = true;  // true = HIGH energiza el relevador
const bool IGNICION_ACTIVA_BAJO = true;  // con optoacoplador: LOW = llave ON
// Placa B: el cable del foco de neutral tiene voltaje FUERA de neutral (prende el LED del PC817 = LOW) y en neutral
// se va a tierra (LED apagado, el pin lee HIGH)
const bool NEUTRAL_ACTIVO_BAJO  = false;

// Qué está conectado en las entradas aisladas libres (J6). Solo hay dos, así que las DOS direccionales van juntas a
// ENT3, cada una con su diodo 1N4007 (raya hacia ENT3): para avisar "dejaste la direccional" no importa el lado.
enum FuncionEntrada : uint8_t { ENT_LIBRE, ENT_FRENO, ENT_DIRECCIONAL, ENT_LUZ_ALTA };
const FuncionEntrada FUNCION_ENT2 = ENT_FRENO;         // cable de la luz de freno (12 V al frenar)
const FuncionEntrada FUNCION_ENT3 = ENT_DIRECCIONAL;   // las dos direccionales con diodo (parpadean)

// ---------- Direcciones I2C ----------
const uint8_t LCD_DIR   = 0x27;        // <-- X si no prende prueba 0x3F
const uint8_t MPU_DIR   = 0x69;        // MPU6050 con AD0 a 3.3V (0x68 lo usa el DS3231)
const uint8_t LCD_COLS  = 20;
const uint8_t LCD_FILAS = 4;

// ---------- Datos de la moto ----------
const float   TANQUE_LITROS        = 14.0f;    // <-- X capacidad del tanque
const float   CIRCUNF_RUEDA_MM     = 1880.0f;  // <-- X mide la llanta con el imán
const uint8_t IMANES_RUEDA         = 1;        // imanes en la rueda
const float   PULSOS_POR_REV       = 1.0f;     // <-- X chispas por vuelta del CDI
const int     RPM_ROJO             = 9000;     // <-- X zona roja
const int     RPM_MAX_BARRA        = 10000;
const int     RPM_MOTOR_ENCENDIDO  = 600;
const int     RALENTI_MIN          = 1300;     // <-- X
const int     RALENTI_MAX          = 1700;     // <-- X
const float   TEMP_MAX_C           = 110.0f;   // <-- X depende de dónde pegues el sensor
const float   RATIO_MARCHA_DEF[NUM_MARCHAS] = {160, 100, 74, 60, 51}; // <-- X rpm por km/h, calibra con "cal marcha N"
const float   KMPL_DEF             = 35.0f;    // <-- X rendimiento inicial km/l
const int     ZONA_HORARIA         = -7;       // UTC-7 (ajustar según zona horaria)
const float   PISTA_OBJETIVO_KMH   = 60.0f;    // 0 a 60 km/h
const float   VEL_BLOQUEO_MENU     = 5.0f;     // arriba de esto no se ejecutan acciones
const float   VEL_MAX_CORTE        = 3.0f;     // el corte solo se activa casi parado
const bool    CORTE_POR_CAIDA      = false;    // true = cortar motor si detecta caída

// ---------- Shift light ----------
const float SHIFT_MIN = 5000, SHIFT_MAX = 8500, SHIFT_DEF = 7000; // <-- X
const float PERFIL_FACTOR[2] = {0.75f, 1.0f};  // ECO cambia antes, SPORT al punto óptimo
const float PID_KP = 0.8f, PID_KI = 0.05f, PID_KD = 0.1f;

// ---------- Baterías ----------
const float BAT_R1 = 100000.0f, BAT_R2 = 22000.0f;   // placa base v1: 22k (aguanta 16 V); el cableado viejo usaba 27k
const float LIPO_R1 = 100000.0f, LIPO_R2 = 100000.0f;
const float LIPO_FACTOR = 1.0f;               // <-- X ajusta contra multímetro
const float BAT_BAJA_V = 12.0f;
const float BAT_REPOSO_BUENA = 12.6f, BAT_REPOSO_DEBIL = 12.2f;
const float CARGA_MIN_V = 13.2f, CARGA_MAX_V = 15.0f;
const float ARRANQUE_DEBIL_V = 9.6f;
const float LIPO_MIN_V = 3.3f, LIPO_MAX_V = 4.2f;

// ---------- Gasolina ----------
const float GAS_MV_VACIO_DEF = 500.0f;        // <-- X calibra con "cal gas vacio"
const float GAS_MV_LLENO_DEF = 2800.0f;       // <-- X calibra con "cal gas lleno"
const float GAS_MV_FALLA_BAJO = 80.0f, GAS_MV_FALLA_ALTO = 3200.0f;
const int   GAS_CRITICA_PCT = 10;
const float AUTONOMIA_AVISO_KM = 25.0f;

// ---------- IMU ----------
const uint8_t EJE_ADELANTE = 0;              // <-- X 0=X 1=Y 2=Z según cómo montes el MPU
const float   SIGNO_ADELANTE = 1.0f;         // <-- X -1 si sale al revés
const float   CAIDA_GRADOS = 60.0f;
const uint32_t CAIDA_MS = 2000;
const float   FRENADA_G = 0.5f, ACELERON_G = 0.4f;

// ---------- Tiempos ----------
const uint32_t BTN_ANTIREBOTE_MS   = 30;
const uint32_t BTN_LARGO_MS        = 1000;
const uint32_t SPLASH_PASO_MS      = 250;
const uint32_t SPLASH_FINAL_MS     = 1500;
const uint32_t REFRESCO_LCD_MS     = 250;
const uint32_t TICK_MS             = 100;
const uint32_t FIN_VIAJE_MS        = 120000;   // llave apagada 2 min = fin de viaje
const uint32_t TIEMPO_A_DORMIR_MS  = 300000;   // 5 min sin llave ni botones
const uint32_t DESPERTAR_CADA_S    = 3600;     // revisa baterías cada hora dormido (con Telegram: lo que elijas, 15 min de fábrica)
const float    BAT_GUARDA_V        = 11.8f;    // protector: abajo de esto (en reposo) despierta poco y no prende el WiFi
const uint32_t DORMIR_GUARDA_S     = 4UL * 3600;
const uint32_t LOG_BAT_MS          = 600000;
const uint32_t NOTIF_MS            = 10000;
const uint32_t DIR_OLVIDADA_MS     = 20000;    // rodando con la direccional prendida más de esto = se te olvidó
const float    DIR_VEL_MIN         = 15.0f;    // abajo de esto no cuenta (esperando para dar vuelta)
const uint32_t AVISO_MS            = 2000;

// ---------- Red ----------
const char* AP_SSID     = "FT150TS-Dash";
const char* AP_PASS     = "12345678";          // <-- X déjala así y cada tarjeta genera su propia clave al azar
                                               //     (verla: comando "wifi clave" por USB o Bluetooth vinculado),
                                               //     o pon aquí tu clave (8 a 15 caracteres)
const char* STA_SSID    = "X";                 // <-- X WiFi de tu casa (para respaldo)
const char* STA_PASS    = "X";                 // <-- X
const char* BACKUP_URL  = "X";                 // <-- X ej. http://tuservidor/subir
#define BLE_NOMBRE   "FT150TS"
#define BLE_SERVICIO "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_NOTIF    "6e400002-b5a3-f393-e0a9-e50e24dcca9e"   // app -> ESP32: texto de notificación
#define BLE_TELEM    "6e400003-b5a3-f393-e0a9-e50e24dcca9e"   // ESP32 -> app: datos en JSON
#define BLE_CMD      "6e400004-b5a3-f393-e0a9-e50e24dcca9e"   // app -> ESP32: comando de consola
#define BLE_RESP     "6e400005-b5a3-f393-e0a9-e50e24dcca9e"   // ESP32 -> app: respuesta del comando
#define BLE_OTA      "6e400006-b5a3-f393-e0a9-e50e24dcca9e"   // app -> ESP32: pedazos del firmware nuevo (OTA)

const uint32_t MAGIC_NVS = 0xF150A001;
const float RADIO_RUTA_M = 300.0f;

// ================================================================
// 3) OBJETOS Y VARIABLES GLOBALES
// ================================================================
LiquidCrystal_I2C lcd(LCD_DIR, LCD_COLS, LCD_FILAS);
TinyGPSPlus gps;
HardwareSerial GPSSerial(1);
RTC_DS3231 rtc;
OneWire oneWire(PIN_DS18B20);
DallasTemperature dsTemp(&oneWire);
Adafruit_NeoPixel leds(NUM_LEDS, PIN_LEDS, NEO_GRB + NEO_KHZ800);
Preferences prefs;
#if USAR_WIFI
WebServer server(80);
#endif

Persistente P;
DatosMoto   datos;
Viaje       g_viaje;

bool g_modoDemo = false;
bool g_rtcOk = false, g_imuOk = false, g_sdOk = false, g_tempOk = false, g_lcdOk = false;
bool g_nvsSucio = false;
uint32_t g_ultimoGuardado = 0;

// ADC filtrado
float g_mvBat = NAN, g_mvGas = NAN, g_mvLipo = NAN, g_mvLuz = NAN;
uint32_t g_ultimoAdc = 0;

// RPM y velocidad (interrupciones)
volatile uint32_t g_rpmUltUs = 0, g_rpmPerUs = 0;
volatile uint32_t g_hallUltUs = 0, g_hallPerUs = 0;
volatile bool     g_hallVisto = false;
float g_rpmFilt = 0;
// Diagnóstico de encendido (lo llena isrRpm, solo con números enteros: en una
// interrupción no se usa el FPU)
volatile uint32_t g_pulsos = 0;           // chispas contadas desde que arrancó
volatile uint32_t g_chispaFaltas = 0;     // pulso que llegó al doble de lo esperado = chispa que faltó
volatile uint32_t g_irrSuma = 0, g_irrN = 0;  // variación entre pulsos seguidos (por mil)
volatile bool     g_cortandoChispa = false;   // mientras se corta a propósito no se cuentan faltas

// GPS
uint32_t g_gpsChars = 0, g_gpsUltChar = 0;
bool g_gpsRtcSync = false;
// GPS del teléfono (lo manda la app por Bluetooth si no hay módulo GPS con señal)
double g_gpsExtLat = 0, g_gpsExtLon = 0;
float  g_gpsExtVel = NAN;
uint32_t g_gpsExtHasta = 0;
bool g_gpsExterno = false;

// IMU
float g_acc[3] = {0, 0, 1}, g_accLento[3] = {0, 0, 1};
uint32_t g_ultImu = 0, g_inclDesde = 0, g_frenDesde = 0, g_aceDesde = 0, g_rectoDesde = 0;
bool g_caida = false, g_corteCaida = false;

// Temperatura
bool g_tempPendiente = false;
uint32_t g_tempT0 = 0, g_tempUlt = 0;
float g_tempHist[7]; uint8_t g_tempIdx = 0; uint8_t g_tempN = 0; uint32_t g_tempHistUlt = 0;

// Botones
Boton g_btn[3] = {
  {PIN_BTN_ARRIBA, HIGH, HIGH, 0, 0, false},
  {PIN_BTN_ABAJO,  HIGH, HIGH, 0, 0, false},
  {PIN_BTN_OK,     HIGH, HIGH, 0, 0, false},
};

// Pantalla
char  g_cache[LCD_FILAS][LCD_COLS + 1];
Vista g_vista = V_PRINCIPAL;
uint8_t g_selMant = 0, g_selAjuste = 0, g_pagDiag = 0;
char  g_aviso[24] = "";
uint32_t g_avisoHasta = 0;
uint32_t g_ultLcd = 0;

// Estado motor y viaje
bool g_motorEnc = false;
uint32_t g_rpmAltoDesde = 0, g_rpmBajoDesde = 0;
uint32_t g_ultIgnOn = 0, g_ultActividad = 0, g_inicioViajeMs = 0;
float g_vMinArranque = 99;
uint32_t g_vMinArranqueT = 0;
bool g_arranqueDebil = false;
float g_velPrev = 0, g_accelKmhs = 0;
uint32_t g_ultTick = 0;

// Ralentí
float g_ralenti = 0; uint32_t g_ralentiDesde = 0; bool g_ralentiMedido = false;

// Alternador
uint32_t g_cargaMalaDesde = 0; uint8_t g_estadoCarga = 0; // 0 ? 1 ok 2 no carga 3 sobrecarga

// Shift light / aprendizaje
float g_accBin[NUM_MARCHAS][BINS_RPM];
uint8_t g_accCnt[NUM_MARCHAS][BINS_RPM];
float g_shiftActual[NUM_MARCHAS], g_pidInt[NUM_MARCHAS], g_pidErrPrev[NUM_MARCHAS];
uint32_t g_ultLeds = 0;

// Pista
bool g_pistaActiva = false, g_pistaCorriendo = false;
uint32_t g_pistaT0 = 0;
float g_pistaUltimo = 0, g_pistaVmax = 0, g_pistaGmax = 0; int g_pistaRpmMax = 0;

// Eventos
EventoReg g_evt[NUM_EVT_RAM]; uint8_t g_evtIdx = 0;
uint32_t g_evtUltimo[EVT_TOTAL];

// Notificaciones
char g_notif[21] = "";
uint32_t g_notifHasta = 0;
volatile bool g_bleConectado = false;
volatile bool g_notifNueva = false;
char g_notifBuf[21] = "";

// iPhone
EstadoIphone g_iphone;

// Baterías
uint32_t g_ultLogBat = 0;
bool g_alertaDescMoto = false, g_alertaDescLipo = false;

// Red
uint32_t g_ultBackupIntento = 0;
bool g_wifiIniciado = false;

// Placa B: entradas aisladas, relevadores 2 y 3, salida aislada y carga de la celda (sección 21c)
uint32_t g_dirUltPulso = 0, g_dirRodandoMs = 0;  // último parpadeo de la direccional · tiempo rodando con ella prendida
bool g_frenoAntes = false;
uint32_t g_frenadas = 0;                         // veces que se pisó el freno desde que prendió la tarjeta
uint32_t g_frenoUltimo = 0;                      // última vez que se vio la luz de freno
bool g_rele2 = false, g_rele3 = false, g_salida = false;
bool g_modoSeguro = false;        // guardián (21h): 3 reinicios por falla seguidos
uint32_t g_rele2Hasta = 0, g_rele3Hasta = 0, g_salidaHasta = 0;  // apagado automático (0 = sin tiempo)
bool g_cargando = false;
// Luz que manda el teléfono (sin LDR): 0-100, -1 = nada reciente
int g_luzApp = -1;
uint32_t g_luzAppMs = 0;

// Firmware nuevo desde la app (OTA, ver 28b): se está recibiendo
volatile bool g_otaActivo = false, g_otaError = false;
volatile uint32_t g_otaRecibido = 0, g_otaTotal = 0, g_otaUltimo = 0;

// Simulaciones de demo
uint32_t g_simCaidaHasta = 0, g_simFrenadaHasta = 0;

// Íconos 5x8
uint8_t BMP_BAT[8]    = {0b01110, 0b11111, 0b10001, 0b10001, 0b11111, 0b11111, 0b11111, 0b11111};
uint8_t BMP_GAS[8]    = {0b00100, 0b00100, 0b01110, 0b01110, 0b11111, 0b11111, 0b01110, 0b00000};
uint8_t BMP_TEMP[8]   = {0b00100, 0b01010, 0b01010, 0b01010, 0b01110, 0b11111, 0b11111, 0b01110};
uint8_t BMP_ALERTA[8] = {0b00100, 0b00100, 0b01010, 0b01010, 0b10001, 0b10101, 0b11111, 0b00000};
uint8_t BMP_BT[8]     = {0b00100, 0b10110, 0b01101, 0b00110, 0b01101, 0b10110, 0b00100, 0b00000};
uint8_t BMP_LLAVE[8]  = {0b10001, 0b10001, 0b11111, 0b01110, 0b00100, 0b00100, 0b00100, 0b00100};
uint8_t BMP_GPS[8]    = {0b01110, 0b10001, 0b10101, 0b10001, 0b01010, 0b00100, 0b00000, 0b00000};

// Fuente grande del splash: solo bloques llenos (0xFF), así se ve
// igual en el simulador y en el LCD real. 4 renglones de alto.
Glifo FUENTE[] = {
  {'F', 3, {0b111, 0b100, 0b110, 0b100}},
  {'T', 3, {0b111, 0b010, 0b010, 0b010}},
  {'1', 2, {0b11,  0b01,  0b01,  0b01}},
  {'5', 3, {0b111, 0b110, 0b001, 0b111}},
  {'0', 3, {0b111, 0b101, 0b101, 0b111}},
};
const char* TEXTO_SPLASH = "FT150";

const char* NOMBRE_EVT[EVT_TOTAL] = {
  "caida", "frenada", "aceleron", "arranque", "corte",
  "sobre_rpm", "bat_baja", "gas_critica", "temp_alta", "no_carga", "movida", "vibra_rara"
};
const char* NOMBRE_VISTA[V_TOTAL] = {
  "principal", "iphone", "viaje", "comparar", "mantenimiento", "baterias", "diagnostico", "pista", "ajustes"
};

// ================================================================
// 4) UTILIDADES
// ================================================================
char ico(Icono i) {
#if USAR_ICONOS
  return (char)i;
#else
  switch (i) {
    case ICO_BAT:    return 'B';
    case ICO_GAS:    return 'G';
    case ICO_TEMP:   return 'T';
    case ICO_ALERTA: return '!';
    case ICO_BT:     return 'N';
    case ICO_LLAVE:  return 'M';
    case ICO_GPS:    return 'S';
  }
  return '?';
#endif
}

float ema(float previo, float nuevo, float alfa) {
  return isnan(previo) ? nuevo : previo + alfa * (nuevo - previo);
}

float distanciaM(double la1, double lo1, double la2, double lo2) {
  const double R = 6371000.0;
  double dLa = radians(la2 - la1), dLo = radians(lo2 - lo1);
  double a = sin(dLa / 2) * sin(dLa / 2) + cos(radians(la1)) * cos(radians(la2)) * sin(dLo / 2) * sin(dLo / 2);
  return (float)(R * 2 * atan2(sqrt(a), sqrt(1 - a)));
}

DateTime ahora() {
  if (g_rtcOk) return rtc.now();
  return DateTime(2026, 1, 1, 0, 0, 0) + TimeSpan((int32_t)(millis() / 1000));
}

uint32_t ymd(const DateTime& d) {
  return d.year() * 10000UL + d.month() * 100UL + d.day();
}

uint32_t ahoraEpoch() { return ahora().unixtime(); }

void aviso(const char* txt) {
  strncpy(g_aviso, txt, sizeof(g_aviso) - 1);
  g_aviso[sizeof(g_aviso) - 1] = '\0';
  g_avisoHasta = millis() + AVISO_MS;
}

// ================================================================
// 5) MEMORIA PERSISTENTE (NVS)
// ================================================================
void nvsDefaults() {
  memset(&P, 0, sizeof(P));
  P.magic = MAGIC_NVS;
  P.perfil = 0;
  P.fuenteVel = 0;
  P.autoBrillo = true;
  P.wifiOn = true;
  P.corteActivo = false;
  P.gasMvVacio = GAS_MV_VACIO_DEF;
  P.gasMvLleno = GAS_MV_LLENO_DEF;
  P.batFactor = 1.0f;
  for (uint8_t i = 0; i < NUM_MARCHAS; i++) {
    P.ratioMarcha[i] = RATIO_MARCHA_DEF[i];
    P.shiftAprendido[i] = SHIFT_DEF;
  }
  P.imuRef[0] = 0; P.imuRef[1] = 0; P.imuRef[2] = 1;
  P.kmPorLitro = KMPL_DEF;
  // Mantenimiento: nombre, cada cuántos km, cada cuántos días   <-- X
  const char* nombres[NUM_MANT] = {"Cadena", "Aceite", "Filtro", "Bujia", "Frenos"};
  const uint16_t km[NUM_MANT]    = {500, 2000, 4000, 6000, 4000};
  const uint16_t dias[NUM_MANT]  = {30, 90, 180, 365, 180};
  for (uint8_t i = 0; i < NUM_MANT; i++) {
    strncpy(P.mant[i].nombre, nombres[i], sizeof(P.mant[i].nombre) - 1);
    P.mant[i].intKm = km[i];
    P.mant[i].intDias = dias[i];
    P.mant[i].kmUltimo = 0;
    P.mant[i].epochUltimo = 0;
  }
}

void nvsCargar() {
  prefs.begin("ft150", false);
  size_t n = prefs.getBytesLength("p");
  bool ok = false;
  if (n == sizeof(Persistente)) {
    prefs.getBytes("p", &P, sizeof(P));
    ok = (P.magic == MAGIC_NVS);
  }
  if (!ok) {
    nvsDefaults();
    prefs.putBytes("p", &P, sizeof(P));
  }
}

void nvsGuardar() {
  if (g_modoDemo) return;   // el demo nunca ensucia tus datos reales
  prefs.putBytes("p", &P, sizeof(P));
  g_nvsSucio = false;
  g_ultimoGuardado = millis();
}

// ================================================================
// 6) TARJETA SD (bitácoras CSV)
// ================================================================
void sdBegin() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  g_sdOk = SD.begin(PIN_SD_CS);
}

void sdAgregar(const char* archivo, const char* encabezado, const char* linea) {
  if (!g_sdOk || g_modoDemo) return;
  bool nuevo = !SD.exists(archivo);
  File f = SD.open(archivo, FILE_APPEND);
  if (!f) { g_sdOk = false; return; }
  if (nuevo) f.println(encabezado);
  f.println(linea);
  f.close();
}

void fechaTexto(char* b, size_t n, const DateTime& d) {
  snprintf(b, n, "%04d-%02d-%02d %02d:%02d:%02d", d.year(), d.month(), d.day(), d.hour(), d.minute(), d.second());
}

void registrarEvento(TipoEvento t, float valor) {
  uint32_t ms = millis();
  // Eventos instantáneos: máx 1 cada 10 s. Estados que duran (gasolina
  // crítica, motor caliente...): máx 1 cada 10 min para no llenar la SD.
  bool estado = (t == EVT_GAS_CRITICA || t == EVT_TEMP_ALTA || t == EVT_BAT_BAJA || t == EVT_SOBRE_RPM || t == EVT_NO_CARGA ||
                 t == EVT_VIBRA);
  uint32_t espera = estado ? 600000UL : 10000UL;
  if (g_evtUltimo[t] != 0 && ms - g_evtUltimo[t] < espera) return;
  g_evtUltimo[t] = ms;
  g_evt[g_evtIdx].epoch = ahoraEpoch();
  g_evt[g_evtIdx].tipo = t;
  g_evt[g_evtIdx].valor = valor;
  g_evtIdx = (g_evtIdx + 1) % NUM_EVT_RAM;

  char f[24], l[120];
  fechaTexto(f, sizeof f, ahora());
  snprintf(l, sizeof l, "%s,%s,%.2f,%.6f,%.6f", f, NOMBRE_EVT[t], valor, datos.lat, datos.lon);
  sdAgregar("/eventos.csv", "fecha,tipo,valor,lat,lon", l);
  Serial.printf("[evento] %s %.2f\n", NOMBRE_EVT[t], valor);
}

void logBaterias() {
  char f[24], l[96];
  fechaTexto(f, sizeof f, ahora());
  uint8_t estado = g_motorEnc ? 2 : (datos.ignicion ? 1 : 0);
  snprintf(l, sizeof l, "%s,%.2f,%.2f,%d,%.1f", f, datos.vMoto, datos.vLipo, estado, datos.tempC);
  sdAgregar("/bateria.csv", "fecha,v_moto,v_lipo,estado(0off 1llave 2motor),temp", l);
}

// ================================================================
// 7) SENSORES ANALÓGICOS
// ================================================================
float leerMv(uint8_t pin, uint8_t n) {
  uint32_t s = 0;
  for (uint8_t i = 0; i < n; i++) s += analogReadMilliVolts(pin);
  return s / (float)n;
}

void adcBegin() {
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_ADC_BATERIA, ADC_11db);
  analogSetPinAttenuation(PIN_ADC_GASOLINA, ADC_11db);
  analogSetPinAttenuation(PIN_ADC_LIPO, ADC_11db);
  if (!hayLdr()) return;
  analogSetPinAttenuation(PIN_ADC_LUZ, ADC_11db);
}

/** ¿J11 tiene la LDR? (con la INT del MPU ahí, ese pin NO se lee como analógico: se desconfiguraría la alarma) */
bool hayLdr() { return PIN_MPU_INT != (int8_t)PIN_ADC_LUZ; }

void adcActualizar() {
  uint32_t ms = millis();
  if (ms - g_ultimoAdc < 20) return;
  g_ultimoAdc = ms;
  g_mvBat  = ema(g_mvBat,  leerMv(PIN_ADC_BATERIA, 8), 0.05f);
  g_mvGas  = ema(g_mvGas,  leerMv(PIN_ADC_GASOLINA, 8), 0.01f);
  g_mvLipo = ema(g_mvLipo, leerMv(PIN_ADC_LIPO, 4), 0.05f);
  if (hayLdr()) g_mvLuz = ema(g_mvLuz, leerMv(PIN_ADC_LUZ, 4), 0.05f);
}

float voltajeMoto() {
  if (isnan(g_mvBat)) return NAN;
  return g_mvBat / 1000.0f * (BAT_R1 + BAT_R2) / BAT_R2 * P.batFactor;
}

float voltajeLipo() {
  if (isnan(g_mvLipo)) return NAN;
  return g_mvLipo / 1000.0f * (LIPO_R1 + LIPO_R2) / LIPO_R2 * LIPO_FACTOR;
}

int porcentajeGas() {
  if (isnan(g_mvGas) || g_mvGas < GAS_MV_FALLA_BAJO || g_mvGas > GAS_MV_FALLA_ALTO) return -1;
  float rango = P.gasMvLleno - P.gasMvVacio;
  if (fabs(rango) < 50) return -1;
  float pct = (g_mvGas - P.gasMvVacio) * 100.0f / rango;
  return (int)constrain(pct + 0.5f, 0.0f, 100.0f);
}

int porcentajeLuz() {
  // Sin LDR: la que mandó el teléfono en el último minuto (la app la manda cada 10 s)
  if (!hayLdr()) return (g_luzApp >= 0 && millis() - g_luzAppMs < 60000) ? g_luzApp : -1;
  if (isnan(g_mvLuz)) return -1;
  return (int)constrain(g_mvLuz * 100.0f / 3300.0f, 0.0f, 100.0f);
}

int porcentajeLipo(float v) {
  if (isnan(v)) return -1;
  return (int)constrain((v - LIPO_MIN_V) * 100.0f / (LIPO_MAX_V - LIPO_MIN_V), 0.0f, 100.0f);
}

// ================================================================
// 8) RPM Y VELOCIDAD (interrupciones)
// ================================================================
void IRAM_ATTR isrRpm() {
  uint32_t t = micros();
  uint32_t d = t - g_rpmUltUs;
  if (d < 4000) return;          // filtro de rebote / ruido (> 15000 rpm)
  uint32_t ant = g_rpmPerUs;
  g_pulsos++;
  // Entre 1500 y 9000 rpm (periodos de 6.6 a 40 ms) y sin corte propio
  if (!g_cortandoChispa && ant >= 6600 && ant <= 40000 && d < 100000) {
    if (d * 10 > ant * 17 && d * 10 < ant * 23) g_chispaFaltas++;
    else if (d * 10 < ant * 13 && d * 10 > ant * 7) {
      uint32_t dif = d > ant ? d - ant : ant - d;
      g_irrSuma += dif * 1000 / ant;
      g_irrN++;
    }
  }
  g_rpmPerUs = d;
  g_rpmUltUs = t;
}

void IRAM_ATTR isrHall() {
  uint32_t t = micros();
  uint32_t d = t - g_hallUltUs;
  if (d < 15000) return;         // filtro (> ~450 km/h)
  g_hallPerUs = d;
  g_hallUltUs = t;
  g_hallVisto = true;
}

int rpmInstantanea() {
  noInterrupts();
  uint32_t per = g_rpmPerUs, ult = g_rpmUltUs;
  interrupts();
  if (per == 0 || micros() - ult > 300000) return 0;
  return (int)(60000000.0f / (per * PULSOS_POR_REV));
}

float velocidadHall() {
  if (!g_hallVisto) return NAN;  // sin sensor instalado
  noInterrupts();
  uint32_t per = g_hallPerUs, ult = g_hallUltUs;
  interrupts();
  if (per == 0 || micros() - ult > 2500000) return 0;
  float metros = CIRCUNF_RUEDA_MM / 1000.0f / IMANES_RUEDA;
  return metros / (per / 1000000.0f) * 3.6f;
}

// ================================================================
// 9) GPS
// ================================================================
void gpsActualizar() {
  while (GPSSerial.available()) {
    gps.encode(GPSSerial.read());
    g_gpsUltChar = millis();
  }
  if (g_modoDemo) return;
  datos.gpsFix = gps.location.isValid() && gps.location.age() < 3000;
  if (datos.gpsFix) {
    datos.lat = gps.location.lat();
    datos.lon = gps.location.lng();
  }
  datos.sats = gps.satellites.isValid() ? gps.satellites.value() : 0;
  datos.velGps = (gps.speed.isValid() && gps.speed.age() < 3000) ? gps.speed.kmph() : NAN;

  // Sincroniza el reloj con la hora del GPS una vez por encendido
  if (!g_gpsRtcSync && g_rtcOk && datos.gpsFix && gps.date.isValid() && gps.time.isValid() && gps.date.year() > 2024) {
    DateTime utc(gps.date.year(), gps.date.month(), gps.date.day(), gps.time.hour(), gps.time.minute(), gps.time.second());
    rtc.adjust(utc + TimeSpan(ZONA_HORARIA * 3600L));
    g_gpsRtcSync = true;
  }

  // Sin señal del módulo: usa la ubicación que manda el teléfono
  g_gpsExterno = false;
  if (!datos.gpsFix && millis() < g_gpsExtHasta) {
    datos.gpsFix = true;
    datos.lat = g_gpsExtLat;
    datos.lon = g_gpsExtLon;
    datos.velGps = g_gpsExtVel;
    g_gpsExterno = true;
  }
}

bool gpsFuncionando() { return g_gpsUltChar != 0 && millis() - g_gpsUltChar < 5000; }

bool gpsVelBuena() {
  if (!datos.gpsFix || isnan(datos.velGps)) return false;
  if (g_modoDemo || g_gpsExterno) return true;
  return gps.hdop.isValid() && gps.hdop.hdop() < 2.5;
}

float elegirVelocidad() {
  bool g = gpsVelBuena();
  float h = datos.velHall;
  switch (P.fuenteVel) {
    case 1: return isnan(h) ? NAN : h;
    case 2: return g ? datos.velGps : h;
    default:
      if (g && datos.velGps > 5) return datos.velGps;
      if (!isnan(h)) return h;
      if (g) return datos.velGps;
      return NAN;
  }
}

// ================================================================
// 10) ACELERÓMETRO MPU6050 (sin librería)
// ================================================================
bool imuEscribir(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_DIR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool imuBegin() {
  Wire.beginTransmission(MPU_DIR);
  Wire.write(0x75);                       // WHO_AM_I
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)MPU_DIR, (uint8_t)1) != 1) return false;
  Wire.read();
  imuEscribir(0x6B, 0x00);                // despertar
  imuEscribir(0x1C, 0x08);                // ±4 g
  imuEscribir(0x1A, 0x03);                // filtro pasa bajas ~44 Hz
  imuEscribir(0x19, 9);                   // 100 muestras por segundo (las usa la IA de vibraciones por la FIFO)
  imuEscribir(0x37, 0x20);                // pin INT: activo en alto y se queda prendido hasta leer INT_STATUS
  imuEscribir(0x38, 0x00);                // sin interrupciones (la alarma las prende al estacionarse)
  imuLeer(0x3A);
  return true;
}

uint8_t imuLeer(uint8_t reg) {
  Wire.beginTransmission(MPU_DIR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom((uint8_t)MPU_DIR, (uint8_t)1) != 1) return 0;
  return Wire.read();
}

void imuActualizar() {
  if (!g_imuOk || g_modoDemo) return;
  uint32_t ms = millis();
  if (ms - g_ultImu < 20) return;
  g_ultImu = ms;
  Wire.beginTransmission(MPU_DIR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)MPU_DIR, (uint8_t)6) != 6) return;
  for (uint8_t i = 0; i < 3; i++) {
    int16_t raw = (Wire.read() << 8) | Wire.read();
    float g = raw / 8192.0f;
    g_acc[i] = g_acc[i] + 0.3f * (g - g_acc[i]);
    g_accLento[i] = g_accLento[i] + 0.05f * (g - g_accLento[i]);
  }
  // Inclinación = ángulo entre la gravedad actual y la de referencia (moto derecha)
  float dot = 0, n1 = 0, n2 = 0;
  for (uint8_t i = 0; i < 3; i++) {
    dot += g_accLento[i] * P.imuRef[i];
    n1 += g_accLento[i] * g_accLento[i];
    n2 += P.imuRef[i] * P.imuRef[i];
  }
  if (n1 > 0.01f && n2 > 0.01f) {
    float c = constrain(dot / sqrt(n1 * n2), -1.0f, 1.0f);
    datos.incl = degrees(acos(c));
  }
  datos.aFwd = (g_acc[EJE_ADELANTE] - P.imuRef[EJE_ADELANTE]) * SIGNO_ADELANTE;
  bachesRevisar();
}

void imuCalibrar() {
  for (uint8_t i = 0; i < 3; i++) P.imuRef[i] = g_accLento[i];
  nvsGuardar();
}

void revisarCaidasYFrenadas() {
  uint32_t ms = millis();
  float v = isnan(datos.vel) ? 0 : datos.vel;

  // Caída: muy inclinada, casi sin velocidad, durante CAIDA_MS
  if (!isnan(datos.incl) && datos.incl > CAIDA_GRADOS && v < 5) {
    if (g_inclDesde == 0) g_inclDesde = ms;
    if (!g_caida && ms - g_inclDesde > CAIDA_MS) {
      g_caida = true;
      registrarEvento(EVT_CAIDA, datos.incl);
      if (CORTE_POR_CAIDA) { g_corteCaida = true; registrarEvento(EVT_CORTE, 1); }
    }
    g_rectoDesde = 0;
  } else {
    g_inclDesde = 0;
    if (g_caida && !isnan(datos.incl) && datos.incl < 30) {
      if (g_rectoDesde == 0) g_rectoDesde = ms;
      if (ms - g_rectoDesde > 3000) g_caida = false;   // ya se levantó
    }
  }

  // Frenada brusca / acelerón
  // Con sensor de freno: solo cuenta si de verdad frenaste (un bache también da un jalón hacia atrás)
  bool frenoReal = !hayFreno() || millis() - g_frenoUltimo < 1500;
  if (datos.aFwd < -FRENADA_G && v > 15 && frenoReal) {
    if (g_frenDesde == 0) g_frenDesde = ms;
    if (ms - g_frenDesde > 250) registrarEvento(EVT_FRENADA, datos.aFwd);
  } else g_frenDesde = 0;

  if (datos.aFwd > ACELERON_G) {
    if (g_aceDesde == 0) g_aceDesde = ms;
    if (ms - g_aceDesde > 250) registrarEvento(EVT_ACELERON, datos.aFwd);
  } else g_aceDesde = 0;
}

// ================================================================
// 11) TEMPERATURA DEL MOTOR (DS18B20, sin bloquear)
// ================================================================
void tempBegin() {
  dsTemp.begin();
  g_tempOk = dsTemp.getDeviceCount() > 0;
  dsTemp.setWaitForConversion(false);
}

void tempActualizar() {
  if (!g_tempOk || g_modoDemo) return;
  uint32_t ms = millis();
  if (!g_tempPendiente && ms - g_tempUlt > 1000) {
    dsTemp.requestTemperatures();
    g_tempPendiente = true;
    g_tempT0 = ms;
  } else if (g_tempPendiente && ms - g_tempT0 > 800) {
    float c = dsTemp.getTempCByIndex(0);
    if (c > -50 && c < 200 && c != 85.0f) datos.tempC = c;
    g_tempPendiente = false;
    g_tempUlt = ms;
  }
}

void tempHistorial() {
  if (isnan(datos.tempC) || millis() - g_tempHistUlt < 10000) return;
  g_tempHistUlt = millis();
  g_tempHist[g_tempIdx] = datos.tempC;
  g_tempIdx = (g_tempIdx + 1) % 7;
  if (g_tempN < 7) g_tempN++;
}

// °C por minuto según los últimos 60 s
float tempPendiente() {
  if (g_tempN < 7) return 0;
  float viejo = g_tempHist[g_tempIdx];                      // el más antiguo
  float nuevo = g_tempHist[(g_tempIdx + 6) % 7];
  return nuevo - viejo;
}

// ================================================================
// 12) MARCHA E IGNICIÓN
// ================================================================
bool leerNeutral() {
  int v = digitalRead(PIN_NEUTRAL);
  return NEUTRAL_ACTIVO_BAJO ? v == LOW : v == HIGH;
}

bool leerIgnicion() {
#if USAR_IGNICION
  int v = digitalRead(PIN_IGNICION);
  return IGNICION_ACTIVA_BAJO ? v == LOW : v == HIGH;
#else
  return g_motorEnc;
#endif
}

int calcularMarcha(float v, int rpm, bool neutral) {
  if (neutral) return 0;
  if (isnan(v) || v < 3 || rpm < RPM_MOTOR_ENCENDIDO) return -1;
  float r = rpm / v;
  int mejor = -1;
  float mejorErr = 1e9;
  for (uint8_t i = 0; i < NUM_MARCHAS; i++) {
    float e = fabs(r - P.ratioMarcha[i]) / P.ratioMarcha[i];
    if (e < mejorErr) { mejorErr = e; mejor = i; }
  }
  return mejorErr < 0.15f ? mejor + 1 : -1;
}

// ================================================================
// 13) BOTONES
// ================================================================
void botonesBegin() {
  for (uint8_t i = 0; i < 3; i++) pinMode(g_btn[i].pin, INPUT_PULLUP);
}

Evento botonesLeer() {
  uint32_t ms = millis();
  for (uint8_t i = 0; i < 3; i++) {
    Boton& b = g_btn[i];
    bool lectura = digitalRead(b.pin);
    if (lectura != b.ultima) { b.ultima = lectura; b.tCambio = ms; }
    if (ms - b.tCambio >= BTN_ANTIREBOTE_MS && lectura != b.estable) {
      b.estable = lectura;
      if (b.estable == LOW) {
        b.tPresion = ms;
        b.largoEmitido = false;
        if (i == 0) return EV_ARRIBA;
        if (i == 1) return EV_ABAJO;
      } else if (i == 2 && !b.largoEmitido) {
        return EV_OK;
      }
    }
    if (i == 2 && b.estable == LOW && !b.largoEmitido && ms - b.tPresion >= BTN_LARGO_MS) {
      b.largoEmitido = true;
      return EV_OK_LARGO;
    }
  }
  return EV_NINGUNO;
}

// ================================================================
// 14) PANTALLA: base, íconos y splash
// ================================================================
void cargarIconos() {
#if USAR_ICONOS
  lcd.createChar(ICO_BAT, BMP_BAT);
  lcd.createChar(ICO_GAS, BMP_GAS);
  lcd.createChar(ICO_TEMP, BMP_TEMP);
  lcd.createChar(ICO_ALERTA, BMP_ALERTA);
  lcd.createChar(ICO_BT, BMP_BT);
  lcd.createChar(ICO_LLAVE, BMP_LLAVE);
  lcd.createChar(ICO_GPS, BMP_GPS);
#endif
}

void limpiarCache() { memset(g_cache, 0, sizeof(g_cache)); }

void escribirFila(uint8_t r, char* buf) {
  size_t n = strlen(buf);
  for (; n < LCD_COLS; n++) buf[n] = ' ';
  buf[LCD_COLS] = '\0';
  if (memcmp(g_cache[r], buf, LCD_COLS) == 0) return;
  memcpy(g_cache[r], buf, LCD_COLS);
  lcd.setCursor(0, r);
  for (uint8_t i = 0; i < LCD_COLS; i++) lcd.write((uint8_t)buf[i]);
}

void pantallaBegin() {
  Wire.beginTransmission(LCD_DIR);
  g_lcdOk = (Wire.endTransmission() == 0);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  if (PIN_BACKLIGHT_PWM >= 0) ledcAttach(PIN_BACKLIGHT_PWM, 5000, 8);
}

const Glifo* buscarGlifo(char c) {
  for (uint8_t k = 0; k < sizeof(FUENTE) / sizeof(FUENTE[0]); k++)
    if (FUENTE[k].c == c) return &FUENTE[k];
  return nullptr;
}

void pantallaSplash() {
  lcd.clear();
  uint8_t x = 0;
  for (uint8_t i = 0; TEXTO_SPLASH[i]; i++) {
    const Glifo* g = buscarGlifo(TEXTO_SPLASH[i]);
    if (!g) continue;
    for (uint8_t fila = 0; fila < 4; fila++) {
      for (uint8_t col = 0; col < g->ancho; col++) {
        bool on = (g->f[fila] >> (g->ancho - 1 - col)) & 1;
        lcd.setCursor(x + col, fila);
        lcd.write(on ? (uint8_t)0xFF : (uint8_t)' ');
      }
    }
    x += g->ancho + 1;
    delay(SPLASH_PASO_MS);
  }
  lcd.setCursor(LCD_COLS - 2, 3);
  lcd.print("TS");
  delay(SPLASH_FINAL_MS);
  lcd.clear();
  cargarIconos();
  limpiarCache();
}

void pantallaIrA(Vista v) {
  g_vista = v;
  lcd.clear();
  limpiarCache();
  g_ultLcd = 0;
}

void brilloActualizar() {
  datos.luz = porcentajeLuz();
  if (PIN_BACKLIGHT_PWM < 0) return;
  int duty = 255;
  if (P.autoBrillo && datos.luz >= 0) duty = map(datos.luz, 0, 100, 40, 255);
  ledcWrite(PIN_BACKLIGHT_PWM, duty);
}

// ================================================================
// 15) MANTENIMIENTO
// ================================================================
float mantKmDesde(uint8_t i) { return P.odometro - P.mant[i].kmUltimo; }

int mantDiasDesde(uint8_t i) {
  if (P.mant[i].epochUltimo == 0 || !g_rtcOk) return -1;
  uint32_t a = ahoraEpoch();
  if (a < P.mant[i].epochUltimo) return 0;
  return (a - P.mant[i].epochUltimo) / 86400UL;
}

bool mantVencido(uint8_t i) {
  if (mantKmDesde(i) >= P.mant[i].intKm) return true;
  int d = mantDiasDesde(i);
  return d >= 0 && d >= P.mant[i].intDias;
}

int mantPrimeroVencido() {
  for (uint8_t i = 0; i < NUM_MANT; i++) if (mantVencido(i)) return i;
  return -1;
}

void mantRegistrar(uint8_t i) {
  P.mant[i].kmUltimo = P.odometro;
  P.mant[i].epochUltimo = g_rtcOk ? ahoraEpoch() : 0;
  nvsGuardar();
}

// ================================================================
// 16) VIAJES, RESUMEN DIARIO Y RUTAS
// ================================================================
void revisarCambioDia() {
  uint32_t d = ymd(ahora());
  if (!g_rtcOk) return;
  if (P.diaHoy == 0) { P.diaHoy = d; g_nvsSucio = true; return; }
  if (d == P.diaHoy) return;
  if (P.hoy.km > 0.5f) {
    if (P.prom.km < 0.01f) P.prom = P.hoy;
    else {
      P.prom.km = P.prom.km * 0.8f + P.hoy.km * 0.2f;
      P.prom.litros = P.prom.litros * 0.8f + P.hoy.litros * 0.2f;
      P.prom.segMov = (uint32_t)(P.prom.segMov * 0.8f + P.hoy.segMov * 0.2f);
      P.prom.velMax = P.prom.velMax * 0.8f + P.hoy.velMax * 0.2f;
    }
  }
  P.ayer = P.hoy;
  memset(&P.hoy, 0, sizeof(P.hoy));
  P.diaHoy = d;
  nvsGuardar();
}

void viajeIniciar() {
  memset(&g_viaje, 0, sizeof(g_viaje));
  g_viaje.activo = true;
  g_viaje.epochInicio = ahoraEpoch();
  g_viaje.gasRef = datos.gasPct >= 0 ? datos.gasPct : -1;
  g_viaje.gasMin = g_viaje.gasRef;
  g_inicioViajeMs = millis();
}

float viajeLitros() {
  float l = g_viaje.litrosAcum;
  if (g_viaje.gasRef >= 0 && g_viaje.gasMin >= 0)
    l += (g_viaje.gasRef - g_viaje.gasMin) / 100.0f * TANQUE_LITROS;
  return max(l, 0.0f);
}

int rutaBuscarDesde(double la, double lo) {
  int mejor = -1;
  for (uint8_t i = 0; i < NUM_RUTAS; i++) {
    Ruta& r = P.rutas[i];
    if (r.veces < 2) continue;
    if (distanciaM(la, lo, r.latI, r.lonI) > RADIO_RUTA_M) continue;
    if (mejor < 0 || r.veces > P.rutas[mejor].veces) mejor = i;
  }
  return mejor;
}

void rutaRegistrar(double laI, double loI, double laF, double loF, float minutos, float litros) {
  for (uint8_t i = 0; i < NUM_RUTAS; i++) {
    Ruta& r = P.rutas[i];
    if (r.veces == 0) continue;
    if (distanciaM(laI, loI, r.latI, r.lonI) < RADIO_RUTA_M && distanciaM(laF, loF, r.latF, r.lonF) < RADIO_RUTA_M) {
      r.minProm = (r.minProm * r.veces + minutos) / (r.veces + 1);
      r.litProm = (r.litProm * r.veces + litros) / (r.veces + 1);
      if (r.veces < 60000) r.veces++;
      return;
    }
  }
  int lugar = 0;  // vacío, o el menos usado
  for (uint8_t i = 0; i < NUM_RUTAS; i++) {
    if (P.rutas[i].veces == 0) { lugar = i; break; }
    if (P.rutas[i].veces < P.rutas[lugar].veces) lugar = i;
  }
  Ruta& r = P.rutas[lugar];
  r.latI = laI; r.lonI = loI; r.latF = laF; r.lonF = loF;
  r.veces = 1; r.minProm = minutos; r.litProm = litros;
}

void viajeTerminar() {
  if (!g_viaje.activo) return;
  g_viaje.activo = false;
  float litros = viajeLitros();
  float minMov = g_viaje.msMov / 60000.0f;
  float kmpl = (litros > 0.1f) ? g_viaje.km / litros : 0;

  if (g_modoDemo) return;
  if (g_viaje.km < 0.2f) return;   // movimientos de estacionamiento no cuentan

  revisarCambioDia();
  P.hoy.km += g_viaje.km;
  P.hoy.litros += litros;
  P.hoy.segMov += g_viaje.msMov / 1000;
  P.hoy.velMax = max(P.hoy.velMax, g_viaje.velMax);
  P.hoy.viajes++;
  semanaSumarViaje(g_viaje.km, litros, g_viaje.velMax);
  if (g_viaje.km > 5 && litros > 0.1f && kmpl > 5 && kmpl < 120)
    P.kmPorLitro = P.kmPorLitro * 0.8f + kmpl * 0.2f;

  ubicGuardar();                   // última ubicación conocida (Telegram /ubicacion)
  if (g_viaje.tieneInicioGps && datos.gpsFix)
    rutaRegistrar(g_viaje.latI, g_viaje.lonI, datos.lat, datos.lon,
                  (g_viaje.msMov + g_viaje.msParado) / 60000.0f, litros);

  char fi[24], ff[24], l[200];
  fechaTexto(fi, sizeof fi, DateTime(g_viaje.epochInicio));
  fechaTexto(ff, sizeof ff, ahora());
  snprintf(l, sizeof l, "%s,%s,%.2f,%.1f,%.1f,%.0f,%.2f,%.1f,%.6f,%.6f,%.6f,%.6f",
           fi, ff, g_viaje.km, minMov, g_viaje.msParado / 60000.0f, g_viaje.velMax, litros, kmpl,
           g_viaje.latI, g_viaje.lonI, datos.lat, datos.lon);
  sdAgregar("/viajes.csv", "inicio,fin,km,min_mov,min_parado,vmax,litros,km_l,lat_i,lon_i,lat_f,lon_f", l);

  for (uint8_t i = 0; i < NUM_MARCHAS; i++) P.shiftAprendido[i] = g_shiftActual[i] / PERFIL_FACTOR[P.perfil];
  nvsGuardar();
}

void viajeActualizar(uint32_t dt) {
  float v = isnan(datos.vel) ? 0 : datos.vel;
  float dkm = v * dt / 3600000.0f;
  if (v > 1) { P.odometro += dkm; g_nvsSucio = true; }

  bool ign = datos.ignicion;
  if (ign) g_ultIgnOn = millis();

  if (!g_viaje.activo && ign && v > 3) viajeIniciar();
  if (!g_viaje.activo) return;

  if (!g_pistaActiva) g_viaje.km += dkm;
  if (v > 3) g_viaje.msMov += dt; else g_viaje.msParado += dt;
  g_viaje.velMax = max(g_viaje.velMax, v);

  // Gasolina: detecta recargas para no contarlas como consumo negativo
  if (datos.gasPct >= 0) {
    if (g_viaje.gasRef < 0) { g_viaje.gasRef = datos.gasPct; g_viaje.gasMin = datos.gasPct; }
    if (datos.gasPct < g_viaje.gasMin) g_viaje.gasMin = datos.gasPct;
    if (datos.gasPct > g_viaje.gasMin + 15) {
      // Cargaste gasolina: avisa a la app cuánto y tu rendimiento aprendido
      char ev[64];
      snprintf(ev, sizeof ev, "{\"k\":\"g\",\"l\":%.1f,\"kl\":%.1f}", (datos.gasPct - g_viaje.gasMin) / 100.0f * TANQUE_LITROS, P.kmPorLitro);
      bleEvento(ev);
      g_viaje.litrosAcum += (g_viaje.gasRef - g_viaje.gasMin) / 100.0f * TANQUE_LITROS;
      g_viaje.gasRef = datos.gasPct;
      g_viaje.gasMin = datos.gasPct;
    }
  }

  if (!g_viaje.tieneInicioGps && datos.gpsFix && millis() - g_inicioViajeMs < 180000) {
    g_viaje.tieneInicioGps = true;
    g_viaje.latI = datos.lat;
    g_viaje.lonI = datos.lon;
  }

  if (!ign && millis() - g_ultIgnOn > FIN_VIAJE_MS) viajeTerminar();
}

float autonomiaKm() {
  if (datos.gasPct < 0) return NAN;
  return datos.gasPct / 100.0f * TANQUE_LITROS * P.kmPorLitro;
}

// ================================================================
// 17) MOTOR: arranques, ralentí, alternador
// ================================================================
void motorActualizar() {
  uint32_t ms = millis();
  int rpm = datos.rpm < 0 ? 0 : datos.rpm;

  // Caída de voltaje mientras se da marcha (antes de que prenda)
  if (!g_motorEnc && datos.ignicion && !isnan(datos.vMoto)) {
    if (ms - g_vMinArranqueT > 5000) g_vMinArranque = 99;
    if (datos.vMoto < g_vMinArranque) { g_vMinArranque = datos.vMoto; g_vMinArranqueT = ms; }
  }

  if (rpm > RPM_MOTOR_ENCENDIDO) {
    g_rpmBajoDesde = 0;
    if (g_rpmAltoDesde == 0) g_rpmAltoDesde = ms;
    if (!g_motorEnc && ms - g_rpmAltoDesde > 1000) {
      g_motorEnc = true;
      if (!g_modoDemo) { P.arranques++; g_nvsSucio = true; }
      float dip = (g_vMinArranque < 90) ? g_vMinArranque : NAN;
      registrarEvento(EVT_ARRANQUE, isnan(dip) ? 0 : dip);
      g_arranqueDebil = !isnan(dip) && dip < ARRANQUE_DEBIL_V;
      avanzadoArranque(dip);
      g_vMinArranque = 99;
    }
  } else {
    g_rpmAltoDesde = 0;
    if (g_rpmBajoDesde == 0) g_rpmBajoDesde = ms;
    if (g_motorEnc && ms - g_rpmBajoDesde > 2000) { g_motorEnc = false; g_ralentiDesde = 0; }
  }

  if (rpm > RPM_ROJO) registrarEvento(EVT_SOBRE_RPM, rpm);

  // Ralentí: motor caliente (o 3 min encendido), parada y en neutral
  float v = isnan(datos.vel) ? 0 : datos.vel;
  bool caliente = !isnan(datos.tempC) ? datos.tempC > 60 : (g_rpmAltoDesde && ms - g_rpmAltoDesde > 180000);
  if (g_motorEnc && v < 1 && datos.marcha == 0 && caliente) {
    if (g_ralentiDesde == 0) { g_ralentiDesde = ms; g_ralenti = rpm; }
    g_ralenti = g_ralenti * 0.98f + rpm * 0.02f;
    if (ms - g_ralentiDesde > 10000) g_ralentiMedido = true;
  } else g_ralentiDesde = 0;

  // Alternador: con el motor arriba de 2500 rpm debe cargar
  if (g_motorEnc && rpm > 2500 && !isnan(datos.vMoto)) {
    uint8_t estado = (datos.vMoto < CARGA_MIN_V) ? 2 : (datos.vMoto > CARGA_MAX_V) ? 3 : 1;
    if (estado == 1) { g_cargaMalaDesde = 0; g_estadoCarga = 1; }
    else {
      if (g_cargaMalaDesde == 0) g_cargaMalaDesde = ms;
      if (ms - g_cargaMalaDesde > 20000) {
        if (g_estadoCarga != estado) registrarEvento(EVT_NO_CARGA, datos.vMoto);
        g_estadoCarga = estado;
      }
    }
  } else if (!g_motorEnc) g_estadoCarga = 0;
}

bool ralentiFuera() {
  return g_ralentiMedido && (g_ralenti < RALENTI_MIN || g_ralenti > RALENTI_MAX);
}

// ================================================================
// 18) BATERÍAS: salud y predicción
// ================================================================
void registrarReposoDiario(float v) {
  uint32_t d = ymd(ahora());
  if (!g_rtcOk || isnan(v) || P.diaReposo == d) return;
  P.vReposo[P.idxReposo] = v;
  P.idxReposo = (P.idxReposo + 1) % 7;
  P.diaReposo = d;
  g_nvsSucio = true;
}

uint8_t reposoCuantos() {
  uint8_t n = 0;
  for (uint8_t i = 0; i < 7; i++) if (P.vReposo[i] > 5) n++;
  return n;
}

// Pendiente en V/día con regresión lineal sobre los últimos 7 días
float reposoTendencia() {
  if (reposoCuantos() < 3) return 0;
  float sx = 0, sy = 0, sxx = 0, sxy = 0; uint8_t n = 0;
  for (uint8_t k = 0; k < 7; k++) {
    uint8_t i = (P.idxReposo + k) % 7;   // del más viejo al más nuevo
    if (P.vReposo[i] < 5) continue;
    float x = k, y = P.vReposo[i];
    sx += x; sy += y; sxx += x * x; sxy += x * y; n++;
  }
  float den = n * sxx - sx * sx;
  return fabs(den) < 1e-6 ? 0 : (n * sxy - sx * sy) / den;
}

float reposoUltimo() {
  uint8_t i = (P.idxReposo + 6) % 7;
  return P.vReposo[i];
}

// Días estimados hasta que la batería quede débil (<12.2V en reposo)
int diasHastaBateriaDebil() {
  float m = reposoTendencia();
  float u = reposoUltimo();
  if (m > -0.005f || u < 5) return -1;
  float d = (u - BAT_REPOSO_DEBIL) / -m;
  return d < 0 ? 0 : (int)d;
}

const char* estadoBateriaMoto() {
  float v = datos.vMoto;
  if (isnan(v)) return "SIN DATO";
  if (g_motorEnc) {
    if (g_estadoCarga == 2) return "NO CARGA";
    if (g_estadoCarga == 3) return "SOBRECARGA";
    return "CARGANDO";
  }
  if (v >= BAT_REPOSO_BUENA) return "BUENA";
  if (v >= BAT_REPOSO_DEBIL) return "MEDIA";
  return "DEBIL";
}

// Al despertar: ¿cuánto bajó el voltaje por hora mientras estuvo dormida?
void revisarAutodescarga() {
  if (P.epochDormir == 0 || !g_rtcOk) return;
  uint32_t a = ahoraEpoch();
  if (a <= P.epochDormir) return;
  float horas = (a - P.epochDormir) / 3600.0f;
  if (horas < 6) return;
  float vm = voltajeMoto(), vl = voltajeLipo();
  if (!isnan(vm) && P.vMotoDormir > 5) {
    float tasa = max((P.vMotoDormir - vm) / horas, 0.0f);
    if (P.descMotoBase <= 0) P.descMotoBase = max(tasa, 0.002f);
    else {
      g_alertaDescMoto = tasa > 2.5f * P.descMotoBase && tasa > 0.01f;
      P.descMotoBase = P.descMotoBase * 0.9f + tasa * 0.1f;
    }
  }
  if (!isnan(vl) && P.vLipoDormir > 2) {
    float tasa = max((P.vLipoDormir - vl) / horas, 0.0f);
    if (P.descLipoBase <= 0) P.descLipoBase = max(tasa, 0.001f);
    else {
      g_alertaDescLipo = tasa > 2.5f * P.descLipoBase && tasa > 0.005f;
      P.descLipoBase = P.descLipoBase * 0.9f + tasa * 0.1f;
    }
  }
  P.epochDormir = 0;
  g_nvsSucio = true;
}

// ================================================================
// 19) SHIFT LIGHT CON APRENDIZAJE Y PID
// ================================================================
// Por cada marcha aprende en qué rpm la moto acelera más. El punto de
// cambio óptimo es donde la aceleración cae al 85 % del pico. Un PID
// lleva suavemente el punto de cambio actual hacia ese objetivo, para
// que no brinque de golpe con cada lectura.
void shiftInit() {
  for (uint8_t m = 0; m < NUM_MARCHAS; m++) {
    g_shiftActual[m] = constrain(P.shiftAprendido[m] * PERFIL_FACTOR[P.perfil], SHIFT_MIN, SHIFT_MAX);
    g_pidInt[m] = 0;
    g_pidErrPrev[m] = 0;
    for (uint8_t b = 0; b < BINS_RPM; b++) { g_accBin[m][b] = 0; g_accCnt[m][b] = 0; }
  }
}

float shiftObjetivo(uint8_t m) {
  int pico = -1;
  for (uint8_t b = 0; b < BINS_RPM; b++)
    if (g_accCnt[m][b] >= 3 && (pico < 0 || g_accBin[m][b] > g_accBin[m][pico])) pico = b;
  if (pico < 0) return P.shiftAprendido[m];
  float limite = g_accBin[m][pico] * 0.85f;
  for (uint8_t b = pico + 1; b < BINS_RPM; b++)
    if (g_accCnt[m][b] >= 3 && g_accBin[m][b] < limite) return b * 500.0f;
  int ultimo = pico;
  for (uint8_t b = pico; b < BINS_RPM; b++) if (g_accCnt[m][b] >= 3) ultimo = b;
  return (ultimo + 1) * 500.0f;
}

void shiftAprender(float dtS) {
  float v = isnan(datos.vel) ? 0 : datos.vel;
  float a = (v - g_velPrev) / dtS;
  g_velPrev = v;
  g_accelKmhs = g_accelKmhs * 0.7f + a * 0.3f;

  int m = datos.marcha;
  if (m >= 1 && m <= NUM_MARCHAS && datos.rpm > 2500 && g_accelKmhs > 0.8f) {
    uint8_t b = constrain(datos.rpm / 500, 0, BINS_RPM - 1);
    uint8_t i = m - 1;
    g_accBin[i][b] = (g_accCnt[i][b] == 0) ? g_accelKmhs : g_accBin[i][b] * 0.8f + g_accelKmhs * 0.2f;
    if (g_accCnt[i][b] < 250) g_accCnt[i][b]++;
  }

  for (uint8_t i = 0; i < NUM_MARCHAS; i++) {
    float obj = constrain(shiftObjetivo(i) * PERFIL_FACTOR[P.perfil], SHIFT_MIN, SHIFT_MAX);
    float err = obj - g_shiftActual[i];
    g_pidInt[i] = constrain(g_pidInt[i] + err * dtS, -5000.0f, 5000.0f);
    float der = (err - g_pidErrPrev[i]) / dtS;
    g_pidErrPrev[i] = err;
    float salida = PID_KP * err + PID_KI * g_pidInt[i] + PID_KD * der;
    g_shiftActual[i] = constrain(g_shiftActual[i] + salida * dtS, SHIFT_MIN, SHIFT_MAX);
  }
}

float puntoCambioActual() {
  int m = datos.marcha;
  if (m >= 1 && m <= NUM_MARCHAS) return g_shiftActual[m - 1];
  return SHIFT_DEF * PERFIL_FACTOR[P.perfil];
}

void ledsActualizar() {
  uint32_t ms = millis();
  if (ms - g_ultLeds < 30) return;
  g_ultLeds = ms;
  int rpm = datos.rpm;
  // Apagada (motor apagado o sin llave): se manda a la tira una sola vez, no 33 veces por segundo
  static bool apagada = false;
  // Direccional olvidada: toda la tira parpadea en ámbar (se ve aunque no veas el LCD ni el teléfono)
  bool avisoDir = datos.dirOlvidada && (datos.ignicion || g_modoDemo);
  bool encender = (rpm > 0 && (datos.ignicion || g_modoDemo)) || avisoDir;
  if (!encender && apagada) return;
  apagada = !encender;
  leds.clear();
  if (avisoDir) {
    leds.setBrightness(120);
    if ((ms / 250) % 2) for (uint8_t i = 0; i < NUM_LEDS; i++) leds.setPixelColor(i, leds.Color(255, 140, 0));
    leds.show();
    return;
  }
  if (encender) {
    uint8_t brillo = 80;
    if (P.autoBrillo && datos.luz >= 0) brillo = map(datos.luz, 0, 100, 10, 120);
    leds.setBrightness(brillo);
    float sp = puntoCambioActual();
    float inicio = sp * 0.6f;
    if (rpm >= sp) {
      if ((ms / 62) % 2) for (uint8_t i = 0; i < NUM_LEDS; i++) leds.setPixelColor(i, leds.Color(255, 0, 0));
    } else if (rpm > inicio) {
      int n = (int)((rpm - inicio) / (sp - inicio) * NUM_LEDS + 0.5f);
      for (int i = 0; i < n && i < NUM_LEDS; i++) {
        uint32_t c;
        if (i < NUM_LEDS * 0.5f)        c = leds.Color(0, 255, 0);       // verde
        else if (i < NUM_LEDS * 0.875f) c = leds.Color(255, 255, 255);   // blanco
        else                            c = leds.Color(255, 0, 0);       // rojo
        leds.setPixelColor(i, c);
      }
    }
  }
  leds.show();
}

// ================================================================
// 20) MODO PISTA
// ================================================================
void pistaActualizar() {
  if (!g_pistaActiva) return;
  float v = isnan(datos.vel) ? 0 : datos.vel;
  g_pistaVmax = max(g_pistaVmax, v);
  g_pistaRpmMax = max(g_pistaRpmMax, datos.rpm);
  g_pistaGmax = max(g_pistaGmax, fabs(datos.aFwd));
  if (!g_pistaCorriendo && v < 1) g_pistaT0 = 0;
  if (!g_pistaCorriendo && g_pistaT0 == 0 && v < 1) g_pistaT0 = 1;  // armado
  if (!g_pistaCorriendo && g_pistaT0 == 1 && v >= 1) { g_pistaCorriendo = true; g_pistaT0 = millis(); }
  if (g_pistaCorriendo && v >= PISTA_OBJETIVO_KMH) {
    g_pistaCorriendo = false;
    g_pistaUltimo = (millis() - g_pistaT0) / 1000.0f;
    g_pistaT0 = 2;   // terminado, espera a volver a 0
    if (!g_modoDemo && (P.pistaMejor <= 0 || g_pistaUltimo < P.pistaMejor)) { P.pistaMejor = g_pistaUltimo; nvsGuardar(); }
    char f[24], l[96];
    fechaTexto(f, sizeof f, ahora());
    snprintf(l, sizeof l, "%s,%.2f,%.0f,%d,%.2f", f, g_pistaUltimo, g_pistaVmax, g_pistaRpmMax, g_pistaGmax);
    sdAgregar("/pista.csv", "fecha,t_0_60,vmax,rpm_max,g_max", l);
  }
  if (g_pistaCorriendo && millis() - g_pistaT0 > 30000) { g_pistaCorriendo = false; g_pistaT0 = 2; }  // abortado
}

void pistaReset() {
  g_pistaUltimo = 0; g_pistaVmax = 0; g_pistaGmax = 0; g_pistaRpmMax = 0;
  g_pistaCorriendo = false; g_pistaT0 = 0;
}

// ================================================================
// 21) CORTE DE MOTOR (relevador)
// ================================================================
extern bool g_llaveCerrada;
bool g_paroLlavero = false;   // botón de paro del llavero TamaXOF: solo en RAM, se quita con "Permitir" o al quitar la llave
void releAplicar() {
  bool cortar = P.corteActivo || g_corteCaida || g_llaveCerrada || g_paroLlavero;   // llave de proximidad: hasta que llegue tu teléfono o tu llavero
  digitalWrite(PIN_RELE, (cortar == RELE_ACTIVO_ALTO) ? HIGH : LOW);
}

bool corteCambiar(bool activar, Print& out) {
  float v = isnan(datos.vel) ? 0 : datos.vel;
  if (activar && v > VEL_MAX_CORTE) { out.println(F("No se puede cortar en movimiento.")); return false; }
  P.corteActivo = activar;
  if (!activar) g_corteCaida = false;
  releAplicar();
  nvsGuardar();
  registrarEvento(EVT_CORTE, activar ? 1 : 0);
  out.println(activar ? F("Motor BLOQUEADO.") : F("Motor desbloqueado."));
  return true;
}

// ================================================================
// 21b) FUNCIONES AVANZADAS (todas apagadas de fábrica)
// ================================================================
// Limitador de RPM, launch control y quickshifter cortan la chispa unos milisegundos
// poniendo a tierra el cable de paro del CDI con un MOSFET (ver HARDWARE-CORTE-CHISPA.md).
// El relevador de PIN_RELE NO sirve para esto: es mecánico, tarda 5-15 ms y se gasta.
// Reglas de seguridad (no se pueden quitar desde la app):
//   - Sin USAR_CORTE_CHISPA 1 y un pin válido no se toca nada.
//   - Nada corta en modo demo, con la llave apagada o con el motor apagado.
//   - Ningún corte dura más de CORTE_MAX_MS; después la chispa vuelve al menos CORTE_PAUSA_MIN_MS.
//   - Si la tarjeta se reinicia o se cuelga, el pin queda sin señal y el MOSFET suelta (la moto
//     sigue con chispa normal): el corte falla "abierto".
//   - Prender cualquiera pide enlace cifrado, la moto parada y la palabra "confirmar".
// El diagnóstico de motor y batería solo mide (no corta nada) y también arranca apagado.
const uint16_t LIM_RPM_MIN = 6000, LIM_RPM_MAX = 11000, LIM_RPM_DEF = 9500;
const uint16_t LC_RPM_MIN  = 3000, LC_RPM_MAX  = 8000,  LC_RPM_DEF  = 6000;
const uint8_t  QS_MS_MIN   = 30,   QS_MS_MAX   = 100,   QS_MS_DEF   = 60;
const uint16_t QS_RPM_MIN  = 3000, QS_RPM_MAX  = 9000,  QS_RPM_DEF  = 4500;
const uint16_t CORTE_MAX_MS       = 120;   // tope de un corte seguido
const uint16_t CORTE_PAUSA_MIN_MS = 40;    // chispa obligada entre cortes
const uint16_t LIM_CORTE_MS       = 20;    // golpe del limitador (unas 3 vueltas a 9500)
const uint16_t QS_BLOQUEO_MS      = 400;   // tiempo mínimo entre dos cambios
const float    QS_VEL_MIN         = 15.0f; // el quickshifter solo rodando
const float    LC_VEL_FIN         = 15.0f; // el launch se suelta al pasar esta velocidad
const uint8_t  NUM_ARRANQUES_DIAG = 5;

struct Avanzado {
  uint32_t magic;
  bool lim; uint16_t limRpm;
  bool lc;  uint16_t lcRpm;
  bool qs;  uint8_t qsMs; uint16_t qsRpm;
  bool diag;
  float arranques[NUM_ARRANQUES_DIAG];   // voltaje mínimo de los últimos arranques
  uint8_t idxArr;
};
const uint32_t MAGIC_AVANZADO = 0xF150AD01;
Avanzado A;
uint32_t g_cortesLim = 0, g_cortesQs = 0;
bool g_lcListo = false;            // launch armado: parado, fuera de neutral

#if USAR_CORTE_CHISPA
const bool HAY_CORTE_CHISPA = PIN_CORTE_CHISPA >= 0;
#else
const bool HAY_CORTE_CHISPA = false;
#endif

void avanzadoDefaults() {
  memset(&A, 0, sizeof(A));
  A.magic = MAGIC_AVANZADO;
  A.limRpm = LIM_RPM_DEF; A.lcRpm = LC_RPM_DEF; A.qsMs = QS_MS_DEF; A.qsRpm = QS_RPM_DEF;
  for (uint8_t i = 0; i < NUM_ARRANQUES_DIAG; i++) A.arranques[i] = NAN;
}

void avanzadoGuardar() {
  Preferences s;
  s.begin("avanzado", false);
  s.putBytes("a", &A, sizeof(A));
  s.end();
}

void avanzadoCargar() {
  Preferences s;
  s.begin("avanzado", true);
  bool ok = s.getBytesLength("a") == sizeof(A) && s.getBytes("a", &A, sizeof(A)) == sizeof(A) && A.magic == MAGIC_AVANZADO;
  s.end();
  if (!ok) avanzadoDefaults();
  A.limRpm = constrain(A.limRpm, LIM_RPM_MIN, LIM_RPM_MAX);
  A.lcRpm = constrain(A.lcRpm, LC_RPM_MIN, LC_RPM_MAX);
  A.qsMs = constrain(A.qsMs, QS_MS_MIN, QS_MS_MAX);
  A.qsRpm = constrain(A.qsRpm, QS_RPM_MIN, QS_RPM_MAX);
  if (!HAY_CORTE_CHISPA) { A.lim = false; A.lc = false; A.qs = false; }
}

// Lo llama motorActualizar al detectar un arranque (con diagnóstico prendido)
void avanzadoArranque(float dip) {
  if (!A.diag || isnan(dip)) return;
  A.arranques[A.idxArr % NUM_ARRANQUES_DIAG] = dip;
  A.idxArr = (A.idxArr + 1) % NUM_ARRANQUES_DIAG;
  avanzadoGuardar();
}

#if USAR_CORTE_CHISPA
void chispaPin(bool cortar) {
  g_cortandoChispa = cortar;
  digitalWrite(PIN_CORTE_CHISPA, (cortar == CHISPA_ACTIVO_ALTO) ? HIGH : LOW);
}

bool qsPisado() {
  if (PIN_QS_SENSOR < 0) return false;
  return (digitalRead(PIN_QS_SENSOR) == LOW) == QS_ACTIVO_BAJO;
}

// Tarea propia (cada 1 ms) para que el corte no dependa de lo que tarde loop() con el LCD.
void tareaChispa(void*) {
  uint32_t cortaDesde = 0, cortaHasta = 0, libreDesde = 0;
  uint32_t pulsosAlSoltar = 0, ultQs = 0;
  uint8_t qsCuenta = 0;
  bool qsSuelto = true;
  for (;;) {
    uint32_t ms = millis();
    bool cortando = cortaHasta != 0;
    float v = isnan(datos.vel) ? 0 : datos.vel;
    bool permitido = !g_modoDemo && datos.ignicion && g_motorEnc && (A.lim || A.lc || A.qs);

    if (cortando) {
      // Fin del golpe, tope de seguridad o algo dejó de permitirlo
      if (!permitido || (int32_t)(ms - cortaHasta) >= 0 || ms - cortaDesde >= CORTE_MAX_MS) {
        chispaPin(false);
        cortaHasta = 0;
        libreDesde = ms;
        pulsosAlSoltar = g_pulsos;
      }
    } else if (permitido && ms - libreDesde >= CORTE_PAUSA_MIN_MS) {
      uint16_t duracion = 0;

      // Quickshifter: flanco del sensor (2 lecturas seguidas), rodando, en 1a a 4a
      bool pisado = qsPisado();
      qsCuenta = pisado ? min(qsCuenta + 1, 3) : 0;
      if (!pisado) qsSuelto = true;
      if (A.qs && qsSuelto && qsCuenta >= 2 && v > QS_VEL_MIN && datos.marcha >= 1 &&
          datos.marcha < NUM_MARCHAS && datos.rpm >= A.qsRpm && ms - ultQs > QS_BLOQUEO_MS) {
        duracion = A.qsMs;
        qsSuelto = false;
        ultQs = ms;
        g_cortesQs++;
      }

      // Limitador / launch: solo con RPM recién medidas (2 chispas después del último corte,
      // porque mientras se corta no hay pulsos y la lectura se queda vieja)
      if (!duracion && g_pulsos - pulsosAlSoltar >= 2) {
        uint16_t tope = 0;
        if (A.lim) tope = A.limRpm;
        if (A.lc && g_lcListo) tope = tope ? min(tope, A.lcRpm) : A.lcRpm;
        int rpm = rpmInstantanea();
        if (tope && rpm > tope) { duracion = LIM_CORTE_MS; g_cortesLim++; }
      }

      if (duracion) {
        chispaPin(true);
        cortaDesde = ms;
        cortaHasta = ms + duracion;
      }
    }
    vTaskDelay(1);
  }
}
#endif

void avanzadoBegin() {
  avanzadoCargar();
#if USAR_CORTE_CHISPA
  if (PIN_CORTE_CHISPA >= 0) {
    pinMode(PIN_CORTE_CHISPA, OUTPUT);
    chispaPin(false);
    if (PIN_QS_SENSOR >= 0) pinMode(PIN_QS_SENSOR, INPUT_PULLUP);
    // Núcleo 1 (el de loop), prioridad arriba de loop
    xTaskCreatePinnedToCore(tareaChispa, "chispa", 3072, nullptr, 3, nullptr, 1);
  }
#endif
}

// Cada tick (100 ms): arma o suelta el launch control
void avanzadoTick() {
  float v = isnan(datos.vel) ? 0 : datos.vel;
  if (!A.lc) g_lcListo = false;
  else if (v < VEL_MAX_CORTE && !datos.neutral && g_motorEnc) g_lcListo = true;
  else if (v > LC_VEL_FIN || !g_motorEnc) g_lcListo = false;
}

void avanzadoJson(Print& out) {
  out.printf("{\"av\":1,\"hw\":%d,\"qsh\":%d,\"lim\":%d,\"lr\":%u,\"lc\":%d,\"lcr\":%u,\"qs\":%d,\"qm\":%u,\"qr\":%u,\"dg\":%d}\n",
             HAY_CORTE_CHISPA ? 1 : 0, (HAY_CORTE_CHISPA && PIN_QS_SENSOR >= 0) ? 1 : 0,
             A.lim, A.limRpm, A.lc, A.lcRpm, A.qs, A.qsMs, A.qsRpm, A.diag);
}

//  av                              estado en JSON (la app lo lee)
//  av lim on 9500 confirmar | off  limitador de RPM
//  av lc on 6000 confirmar | off   launch control
//  av qs on 60 4500 confirmar | off  quickshifter (ms de corte, rpm mínimas)
//  av diag on|off                  diagnóstico de motor y batería
void avanzadoComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (c1 == "") { avanzadoJson(out); return; }
  if (c1 == "diag") {
    A.diag = (c2 == "on");
    if (A.diag) { noInterrupts(); g_chispaFaltas = 0; g_irrSuma = 0; g_irrN = 0; interrupts(); }
    avanzadoGuardar();
    avanzadoJson(out);
    return;
  }
  bool esCorte = c1 == "lim" || c1 == "lc" || c1 == "qs";
  if (!esCorte) { out.println(F("Usa: av | av lim|lc|qs on ... confirmar | off | av diag on|off")); return; }
  if (c2 == "off") {
    if (c1 == "lim") A.lim = false; else if (c1 == "lc") A.lc = false; else A.qs = false;
    avanzadoGuardar();
    avanzadoJson(out);
    return;
  }
  if (c2 != "on" || low.indexOf("confirmar") < 0) { out.println(F("Falta 'confirmar'.")); return; }
  if (!HAY_CORTE_CHISPA) { out.println(F("Sin hardware: arma el corte de chispa y compila con USAR_CORTE_CHISPA 1.")); return; }
  float v = isnan(datos.vel) ? 0 : datos.vel;
  if (v > VEL_MAX_CORTE) { out.println(F("Solo con la moto parada.")); return; }
  int n1 = palabra(low, 3).toInt(), n2 = palabra(low, 4).toInt();
  if (c1 == "lim") { if (n1 > 0) A.limRpm = constrain(n1, LIM_RPM_MIN, LIM_RPM_MAX); A.lim = true; }
  else if (c1 == "lc") { if (n1 > 0) A.lcRpm = constrain(n1, LC_RPM_MIN, LC_RPM_MAX); A.lc = true; }
  else {
    if (PIN_QS_SENSOR < 0) { out.println(F("Sin sensor de quickshifter (PIN_QS_SENSOR).")); return; }
    if (n1 > 0) A.qsMs = constrain(n1, QS_MS_MIN, QS_MS_MAX);
    if (n2 > 0) A.qsRpm = constrain(n2, QS_RPM_MIN, QS_RPM_MAX);
    A.qs = true;
  }
  avanzadoGuardar();
  avanzadoJson(out);
}

// Mensaje "d" para la app (cada 3 s con el diagnóstico prendido)
int jsonDiagnostico(char* b, size_t n) {
  noInterrupts();
  uint32_t faltas = g_chispaFaltas, suma = g_irrSuma, cuenta = g_irrN, pulsos = g_pulsos;
  interrupts();
  char arr[48] = "";
  size_t k = 0;
  for (uint8_t i = 0; i < NUM_ARRANQUES_DIAG; i++) {
    float x = A.arranques[(A.idxArr + i) % NUM_ARRANQUES_DIAG];   // del más viejo al más nuevo
    if (isnan(x)) continue;
    k += snprintf(arr + k, sizeof(arr) - k, "%s%.2f", k ? "," : "", x);
  }
  return snprintf(b, n,
    "{\"k\":\"d\",\"cf\":%lu,\"pu\":%lu,\"ir\":%lu,\"ar\":[%s],\"ad\":%d,\"ca\":%d,\"ra\":%d,\"cl\":%lu,\"cq\":%lu,\"lc\":%d}",
    (unsigned long)faltas, (unsigned long)pulsos, (unsigned long)(cuenta ? suma / cuenta : 0), arr,
    g_arranqueDebil ? 1 : 0, g_estadoCarga, g_ralentiMedido ? (int)g_ralenti : 0,
    (unsigned long)g_cortesLim, (unsigned long)g_cortesQs, g_lcListo ? 1 : 0);
}

// ================================================================
// 21c) PLACA B: ENTRADAS AISLADAS, RELEVADORES 2 Y 3, SALIDA AISLADA Y CARGA DE LA CELDA
// ================================================================
void placaBegin() {
  pinMode(PIN_ENT2, INPUT_PULLUP);       // el PC817 jala a tierra cuando el cable tiene voltaje
  pinMode(PIN_ENT3, INPUT_PULLUP);
  pinMode(PIN_RELE2, OUTPUT);  digitalWrite(PIN_RELE2, LOW);
  pinMode(PIN_RELE3, OUTPUT);  digitalWrite(PIN_RELE3, LOW);
  pinMode(PIN_SALIDA, OUTPUT); digitalWrite(PIN_SALIDA, LOW);
  pinMode(PIN_CARGA, OUTPUT);  digitalWrite(PIN_CARGA, LOW);
  if (PIN_MPU_INT >= 0) pinMode(PIN_MPU_INT, INPUT);   // la 10k de J11 lo deja en bajo
}

// Cada tick (100 ms): freno, direccionales y "dejaste la direccional"
void entradasActualizar(uint32_t dt) {
  uint32_t ms = millis();
  const uint8_t pines[2] = {PIN_ENT2, PIN_ENT3};
  const FuncionEntrada funciones[2] = {FUNCION_ENT2, FUNCION_ENT3};
  bool freno = false;
  for (uint8_t i = 0; i < 2; i++) {
    bool voltaje = digitalRead(pines[i]) == LOW;
    if (funciones[i] == ENT_FRENO && voltaje) freno = true;
    if (funciones[i] == ENT_DIRECCIONAL && voltaje) g_dirUltPulso = ms;
  }
  placaEEntradas(freno, ms);             // entradas de la placa E con función de freno o direccional
  if (g_modoDemo) return;                // el demo pone sus propios valores
  datos.freno = freno;
  if (freno) g_frenoUltimo = ms;
  if (freno && !g_frenoAntes) g_frenadas++;
  g_frenoAntes = freno;
  // La direccional parpadea (~1.5 por segundo): cuenta como prendida si hubo destello en el último 1.2 s
  datos.direccional = g_dirUltPulso != 0 && ms - g_dirUltPulso < 1200;
  float v = isnan(datos.vel) ? 0 : datos.vel;
  if (!datos.direccional) g_dirRodandoMs = 0;
  else if (v > DIR_VEL_MIN) g_dirRodandoMs += dt;   // esperando en un alto no cuenta
  datos.dirOlvidada = g_dirRodandoMs > DIR_OLVIDADA_MS;
}

/** ¿Hay sensor de freno? (para no contar baches como frenadas fuertes) */
bool hayFreno() { return FUNCION_ENT2 == ENT_FRENO || FUNCION_ENT3 == ENT_FRENO; }

bool alarmaSirenaAhora();
uint8_t alarmaSirenaEn();

// Relevadores 2 y 3 y la salida aislada: tuyos (luces, claxon...), desde la app. La alarma puede usar uno de sirena.
void salidasAplicar() {
  uint32_t ms = millis();
  if (g_rele2Hasta && (int32_t)(ms - g_rele2Hasta) >= 0) { g_rele2 = false; g_rele2Hasta = 0; }
  if (g_rele3Hasta && (int32_t)(ms - g_rele3Hasta) >= 0) { g_rele3 = false; g_rele3Hasta = 0; }
  if (g_salidaHasta && (int32_t)(ms - g_salidaHasta) >= 0) { g_salida = false; g_salidaHasta = 0; }
  bool sirena = alarmaSirenaAhora();
  uint8_t s = alarmaSirenaEn();
  digitalWrite(PIN_RELE2, (g_rele2 || (sirena && s == 2)) ? HIGH : LOW);
  digitalWrite(PIN_RELE3, (g_rele3 || (sirena && s == 3)) ? HIGH : LOW);
  digitalWrite(PIN_SALIDA, (g_salida || (sirena && s == 4)) ? HIGH : LOW);
}

void releJson(Print& out) { out.printf("{\"rl\":[%d,%d,%d]}\n", g_rele2, g_rele3, g_salida); }

//  rele                          estado {"rl":[relevador2, relevador3, salida]}
//  rele 2|3|s on [segundos] | off  (con segundos se apaga solo; el relevador 1 es el bloqueo: "corte")
void releComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (c1 == "") { releJson(out); return; }
  bool* est; uint32_t* hasta;
  if (c1 == "2") { est = &g_rele2; hasta = &g_rele2Hasta; }
  else if (c1 == "3") { est = &g_rele3; hasta = &g_rele3Hasta; }
  else if (c1 == "s" || c1 == "salida") { est = &g_salida; hasta = &g_salidaHasta; }
  else { out.println(F("Usa: rele 2|3|s on [segundos] | off")); return; }
  if (c2 == "on") {
    uint32_t s = (uint32_t)palabra(low, 3).toInt();
    *est = true;
    *hasta = s ? millis() + min(s, (uint32_t)86400) * 1000UL : 0;
  } else if (c2 == "off") { *est = false; *hasta = 0; }
  else { out.println(F("Usa: rele 2|3|s on [segundos] | off")); return; }
  salidasAplicar();
  releJson(out);
}

// Carga de la celda (BD140 -> TP4056). Con el motor prendido el alternador sobra; sin motor solo si la batería de la
// moto está bien y la celda baja. El TP4056 se corta solo al llenarla. Dormida, la 10k de la base la deja apagada.
void cargaActualizar() {
  float vl = datos.vLipo, vm = datos.vMoto;
  if (g_modoDemo || isnan(vl) || isnan(vm)) g_cargando = false;
  else if (!g_cargando) g_cargando = (g_motorEnc && vl < 4.10f) || (vm > 12.5f && vl < 3.80f);
  else if (!(g_motorEnc || vm > 12.3f)) g_cargando = false;   // cargando, la celda marca el voltaje del cargador
  digitalWrite(PIN_CARGA, g_cargando ? HIGH : LOW);
}

// ================================================================
// 21d) ALARMA DE MOVIMIENTO (MPU6050 + su pin INT en J11)
// ================================================================
// Estacionada (sin llave 2 min) el MPU vigila solo: si alguien mueve la moto, su pin INT despierta a la tarjeta
// (aunque esté dormida). Espera 20 s: si gira la llave eres tú. Si no: evento, mensaje por Telegram (si estás en el
// WiFi de casa) y, si quieres, sirena con un relevador o la salida. Máximo una alarma cada 5 min.
// Dormido, el MPU se queda en "modo ciclo" (mide 5 veces por segundo, ~70 µA).
struct Alarma { uint32_t magic; bool activa; uint8_t sens; uint8_t sirena; };   // sirena: 0 nada, 2/3 relevador, 4 salida
const uint32_t MAGIC_ALARMA = 0xF150A1A2;
Alarma g_alarma;
RTC_DATA_ATTR bool g_alarmaPausa = false;     // acaba de sonar dormida: el siguiente sueño no vigila
RTC_DATA_ATTR bool g_mpuVigilando = false;    // el MPU quedó configurado para vigilar (sobrevive al sueño)
bool g_alarmaArmada = false;
uint32_t g_alarmaUltima = 0, g_sirenaHasta = 0, g_movidaDesde = 0;
const uint8_t MOT_UMBRAL[5] = {40, 25, 15, 10, 6};   // ×2 mg · sensibilidad 1 (poca) a 5 (mucha)

void alarmaCargar() {
  Preferences s;
  s.begin("alarma", true);
  bool ok = s.getBytesLength("a") == sizeof(Alarma) && s.getBytes("a", &g_alarma, sizeof(Alarma)) == sizeof(Alarma) &&
            g_alarma.magic == MAGIC_ALARMA;
  s.end();
  if (!ok) { g_alarma.magic = MAGIC_ALARMA; g_alarma.activa = true; g_alarma.sens = 3; g_alarma.sirena = 0; }
  g_alarma.sens = constrain(g_alarma.sens, 1, 5);
  if (g_alarma.sirena != 2 && g_alarma.sirena != 3 && g_alarma.sirena != 4) g_alarma.sirena = 0;
}

void alarmaGuardar() {
  Preferences s;
  s.begin("alarma", false);
  s.putBytes("a", &g_alarma, sizeof g_alarma);
  s.end();
}

uint8_t alarmaSirenaEn() { return g_alarma.sirena; }

/** Sirena intermitente (medio segundo sí, medio no) mientras dura. */
bool alarmaSirenaAhora() {
  return g_alarma.sirena && g_sirenaHasta && (int32_t)(g_sirenaHasta - millis()) > 0 && (millis() / 500) % 2 == 0;
}

/** Sirve vigilar si hay a quién avisar: Telegram o una sirena. */
bool alarmaUtil() { return PIN_MPU_INT >= 0 && g_alarma.activa && (tgListo() || g_alarma.sirena != 0); }

/** Detección de movimiento del MPU (interrupción en su pin INT) prendida o apagada. */
void imuMovimiento(bool on) {
  imuEscribir(0x1F, MOT_UMBRAL[g_alarma.sens - 1]);   // umbral
  imuEscribir(0x20, 40);                              // 40 ms seguidos
  imuEscribir(0x1C, on ? 0x09 : 0x08);                // ±4 g; con alarma, pasa altas de 5 Hz para el detector
  imuEscribir(0x38, on ? 0x40 : 0x00);                // MOT_EN
  imuLeer(0x3A);                                      // limpia la interrupción pendiente
}

bool tgEnviar(const String& texto);
bool casaWifiConectar(uint32_t esperaMs);

void alarmaDisparar(bool dormida) {
  uint32_t ms = millis();
  if (!dormida && g_alarmaUltima && ms - g_alarmaUltima < 300000) return;   // una cada 5 min
  g_alarmaUltima = ms;
  registrarEvento(EVT_MOVIDA, 1);
  aviso("MOTO MOVIDA");
  bleEvento("{\"k\":\"m\"}");              // el teléfono (si está conectado) manda fotos y audio
  if (g_alarma.sirena) g_sirenaHasta = ms + 6000;
#if USAR_WIFI
  if (tgListo() && casaWifiConectar(dormida ? 10000 : 3000))
    tgEnviar(String("🚨 Movieron la moto") + (dormida ? " (estaba dormida)" : "") + ". Escribe /ubicacion o /bloquear.");
#endif
}

// Cada tick, despierta: se arma estacionada y se desarma al girar la llave
void alarmaTick() {
  if (!g_imuOk || !alarmaUtil() || g_modoDemo) {
    if (g_alarmaArmada) { imuMovimiento(false); g_alarmaArmada = false; }
    return;
  }
  uint32_t ms = millis();
  bool estacionada = !datos.ignicion && !g_motorEnc && ms - g_ultIgnOn > 120000;
  if (estacionada != g_alarmaArmada) { imuMovimiento(estacionada); g_alarmaArmada = estacionada; g_movidaDesde = 0; }
  if (!g_alarmaArmada) return;
  if (digitalRead(PIN_MPU_INT) == HIGH) {
    imuLeer(0x3A);
    if (g_movidaDesde == 0) g_movidaDesde = ms;       // 20 s para ver si eres tú (giras la llave)
  }
  if (g_movidaDesde && ms - g_movidaDesde > 20000) { g_movidaDesde = 0; alarmaDisparar(false); }
}

/** Antes de dormir: el MPU queda vigilando solo y su pin INT puede despertar a la tarjeta. */
bool alarmaAlDormir() {
  if (!alarmaUtil() || g_alarmaPausa) return false;
  if (g_imuOk) {                                       // despierta normal: se configura
    imuMovimiento(true);
    imuEscribir(0x6C, 0x47);                           // PWR_MGMT_2: 5 lecturas por segundo, giroscopio dormido
    imuEscribir(0x6B, 0x28);                           // PWR_MGMT_1: modo ciclo, sin termómetro
    imuLeer(0x3A);
    g_mpuVigilando = true;
  } else if (g_mpuVigilando) {
    imuLeer(0x3A);                                     // despertó por el reloj: el MPU sigue configurado
  }
  if (!g_mpuVigilando) return false;
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_MPU_INT, 1);
  return true;
}

// Despertó porque la movieron: ¿eres tú? (giras la llave en 20 s) Si no, alarma y a dormir otra vez
void despertarPorMovimiento() {
  uint32_t t0 = millis();
  while (millis() - t0 < 20000) {
    if (leerIgnicion()) { g_mpuVigilando = false; return; }   // eres tú: arranque normal (imuBegin lo reinicia)
    delay(100);
  }
  for (uint8_t i = 0; i < 20; i++) { adcActualizar(); delay(20); }
  datos.vMoto = voltajeMoto();
  datos.vLipo = voltajeLipo();
  alarmaDisparar(true);
  while (g_alarma.sirena && (int32_t)(g_sirenaHasta - millis()) > 0) { salidasAplicar(); delay(50); }
  g_sirenaHasta = 0;
  salidasAplicar();
  g_alarmaPausa = true;                                // el siguiente sueño (5 min) no vigila: no suena en bucle
  irADormir(true);
}

//  alarma | alarma on|off | alarma sens 1-5 | alarma sirena 0|2|3|s | alarma prueba
void alarmaJson(Print& out) {
  out.printf("{\"alm\":%d,\"as\":%u,\"ar\":%u,\"aa\":%d,\"ok\":%d}\n", g_alarma.activa ? 1 : 0, g_alarma.sens,
             g_alarma.sirena, g_alarmaArmada ? 1 : 0, (PIN_MPU_INT >= 0 && g_imuOk) ? 1 : 0);
}

void alarmaComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (c1 == "on" || c1 == "off") g_alarma.activa = c1 == "on";
  else if (c1 == "sens") g_alarma.sens = constrain((int)c2.toInt(), 1, 5);
  else if (c1 == "sirena") g_alarma.sirena = c2 == "2" ? 2 : c2 == "3" ? 3 : (c2 == "s" || c2 == "salida") ? 4 : 0;
  else if (c1 == "prueba") { g_alarmaUltima = 0; alarmaDisparar(false); }
  if (c1 != "" && c1 != "prueba") {
    alarmaGuardar();
    if (g_alarmaArmada) imuMovimiento(true);           // nueva sensibilidad
  }
  alarmaJson(out);
}

// ================================================================
// 21e) IA DE VIBRACIONES: aprende cómo vibra TU moto sana y avisa cuando algo cambia
// ================================================================
// Sin internet ni modelo de fábrica: la tarjeta aprende sola mientras ruedas. Cada 1.28 s toma 128 lecturas del
// acelerómetro (100 por segundo, por la FIFO del MPU) y saca 4 "huellas":
//   - vibración total (RMS)
//   - energía a la frecuencia de las explosiones del motor (rpm/120 Hz)
//   - energía a la vuelta de la rueda y al doble (cadena, rueda desbalanceada, balero, rin)
// Por cada rango de 500 rpm guarda el promedio y la variación normal de cada huella. Cuando un rango ya conoce bien
// tu moto (2 min ahí), mide qué tan lejos está cada lectura de lo normal (desviaciones). Más de 3.5 seguido ~10 s =
// "VIBRACION RARA": cadena floja o seca, rueda o balero, tornillo o soporte suelto, motor raro.
// Con "vibra captura on" guarda todo en vibra.csv: con esos datos se puede entrenar después una red neuronal más fina.
const uint8_t VB_N = 128, VB_BINS = 20, VB_F = 4;
const float VB_HZ = 100.0f;
struct ModeloVibra { uint32_t magic; uint16_t n[VB_BINS]; float media[VB_BINS][VB_F]; float var[VB_BINS][VB_F]; };
const uint32_t MAGIC_VIBRA = 0xF150B1B1;
ModeloVibra g_vb;
bool g_vbActiva = false, g_vbCaptura = false, g_vbSucio = false, g_vbFifo = false;
float g_vbBuf[3][VB_N];
uint8_t g_vbI = 0;
float g_vbMedia[3] = {0, 0, 1};
float g_vbScore = 0;
float g_vbRuedaZ = 0;
uint8_t g_vbSeguidas = 0, g_vbBien = 0;
uint32_t g_vbGuardado = 0, g_vbVentanas = 0;

void vibraCargar() {
  Preferences s;
  s.begin("vibra", true);
  g_vbActiva = s.getBool("on", false);
  g_vbCaptura = s.getBool("cap", false);
  bool ok = s.getBytesLength("m") == sizeof(ModeloVibra) && s.getBytes("m", &g_vb, sizeof g_vb) == sizeof g_vb &&
            g_vb.magic == MAGIC_VIBRA;
  s.end();
  if (!ok) { memset(&g_vb, 0, sizeof g_vb); g_vb.magic = MAGIC_VIBRA; }
}

void vibraGuardar(bool modelo) {
  Preferences s;
  s.begin("vibra", false);
  s.putBool("on", g_vbActiva);
  s.putBool("cap", g_vbCaptura);
  if (modelo) { s.putBytes("m", &g_vb, sizeof g_vb); g_vbSucio = false; g_vbGuardado = millis(); }
  s.end();
}

void vibraFifo(bool on) {
  if (!g_imuOk || on == g_vbFifo) return;
  imuEscribir(0x6A, 0x04);                      // reinicia la FIFO
  imuEscribir(0x23, on ? 0x08 : 0x00);          // solo el acelerómetro
  imuEscribir(0x6A, on ? 0x40 : 0x00);          // FIFO prendida / apagada
  g_vbFifo = on;
  g_vbI = 0;
}

/** Energía de la frecuencia f (Hz) en x[0..n) (algoritmo de Goertzel), normalizada. */
float goertzel(const float* x, uint8_t n, float f) {
  float w = 2.0f * PI * f / VB_HZ, c = 2.0f * cosf(w), s1 = 0, s2 = 0;
  for (uint8_t i = 0; i < n; i++) { float s0 = x[i] + c * s1 - s2; s2 = s1; s1 = s0; }
  return (s1 * s1 + s2 * s2 - c * s1 * s2) / ((float)n * n);
}

float vibraEnergia(float f) {
  if (f < 1.5f || f > 45.0f) return NAN;        // fuera de lo que se puede medir a 100 por segundo con el filtro de 44 Hz
  return goertzel(g_vbBuf[0], VB_N, f) + goertzel(g_vbBuf[1], VB_N, f) + goertzel(g_vbBuf[2], VB_N, f);
}

void vibraVentana() {
  int rpm = datos.rpm;
  float v = isnan(datos.vel) ? 0 : datos.vel;
  if (!g_motorEnc || rpm < 1500 || rpm >= VB_BINS * 500 || v < 5) return;   // solo rodando
  float suma = 0;
  for (uint8_t i = 0; i < VB_N; i++) suma += g_vbBuf[0][i] * g_vbBuf[0][i] + g_vbBuf[1][i] * g_vbBuf[1][i] + g_vbBuf[2][i] * g_vbBuf[2][i];
  float rueda = v / 3.6f / (CIRCUNF_RUEDA_MM / 1000.0f);   // vueltas de la rueda por segundo
  float f[VB_F] = { sqrtf(suma / VB_N), vibraEnergia(rpm / 120.0f), vibraEnergia(rueda), vibraEnergia(rueda * 2) };
  uint8_t b = rpm / 500;
  uint16_t& n = g_vb.n[b];
  float z = 0, zr = 0; uint8_t k = 0, kr = 0;
  for (uint8_t j = 0; j < VB_F; j++) {
    if (isnan(f[j])) continue;
    float y = log10f(f[j] + 1e-7f);
    f[j] = y;
    if (n >= 120) {
      float zj = fabsf(y - g_vb.media[b][j]) / sqrtf(g_vb.var[b][j] + 1e-4f);
      z += zj; k++;
      if (j >= 2) { zr += zj; kr++; }              // huellas de la rueda (cadena, rin, balero)
    }
  }
  if (kr) g_vbRuedaZ += 0.05f * (zr / kr - g_vbRuedaZ);   // promedio lento: lo usa el estado de la cadena
  g_vbScore = k ? z / k : 0;
  g_vbVentanas++;
  // Aprende (lento: hasta 600 ventanas por rango ≈ 13 min, así se adapta a la moto con el tiempo), pero no de lo raro
  if (g_vbScore < 3.0f) {
    if (n < 600) n++;
    for (uint8_t j = 0; j < VB_F; j++) {
      if (isnan(f[j])) continue;
      float d = f[j] - g_vb.media[b][j];
      g_vb.media[b][j] += d / n;
      g_vb.var[b][j] += (d * (f[j] - g_vb.media[b][j]) - g_vb.var[b][j]) / n;
    }
    g_vbSucio = true;
  }
  // ~10 s seguidos raros = alerta; se quita después de ~40 s normales
  if (k && g_vbScore > 3.5f) { g_vbBien = 0; if (g_vbSeguidas < 255) g_vbSeguidas++; }
  else { g_vbSeguidas = 0; if (g_vbBien < 255) g_vbBien++; }
  if (!datos.vibraAlerta && g_vbSeguidas >= 8) { datos.vibraAlerta = true; registrarEvento(EVT_VIBRA, g_vbScore); }
  if (datos.vibraAlerta && g_vbBien >= 30) datos.vibraAlerta = false;
  if (g_vbCaptura) {
    char fe[24], l[128];
    fechaTexto(fe, sizeof fe, ahora());
    snprintf(l, sizeof l, "%s,%d,%.1f,%d,%.4f,%.3f,%.3f,%.3f,%.2f", fe, rpm, v, datos.marcha,
             f[0], f[1], f[2], f[3], g_vbScore);
    sdAgregar("/vibra.csv", "fecha,rpm,vel,marcha,log_rms,log_motor,log_rueda,log_rueda2,score", l);
  }
}

// En cada vuelta de loop: saca de la FIFO lo que haya (máx. 20 lecturas por llamada, ~11 ms del bus I2C)
void vibraActualizar() {
  bool usar = g_vbActiva && g_imuOk && !g_modoDemo && g_motorEnc;
  vibraFifo(usar);
  if (!usar) {
    if (g_vbSucio && millis() - g_vbGuardado > 300000) vibraGuardar(true);
    return;
  }
  static uint32_t ultima = 0;                   // cada 50 ms (se juntan ~5 lecturas): no ocupar el bus I2C de más
  if (millis() - ultima < 50) return;
  ultima = millis();
  uint16_t cuenta = ((uint16_t)imuLeer(0x72) << 8) | imuLeer(0x73);
  if (cuenta >= 1000) { vibraFifo(false); vibraFifo(true); return; }    // se llenó: se perdió el orden, empieza de nuevo
  uint8_t muestras = min((uint16_t)20, (uint16_t)(cuenta / 6));
  if (!muestras) return;
  Wire.beginTransmission(MPU_DIR);
  Wire.write(0x74);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)MPU_DIR, (uint8_t)(muestras * 6)) != muestras * 6) return;
  for (uint8_t m = 0; m < muestras; m++) {
    for (uint8_t e = 0; e < 3; e++) {
      int16_t raw = (Wire.read() << 8) | Wire.read();
      float g = raw / 8192.0f;
      g_vbMedia[e] += 0.02f * (g - g_vbMedia[e]);       // quita la gravedad y lo lento (pasa altas ~0.3 Hz)
      g_vbBuf[e][g_vbI] = g - g_vbMedia[e];
    }
    if (++g_vbI >= VB_N) { g_vbI = 0; vibraVentana(); }
  }
  if (g_vbSucio && millis() - g_vbGuardado > 300000) vibraGuardar(true);
}

uint8_t vibraMaduros() { uint8_t m = 0; for (uint8_t b = 0; b < VB_BINS; b++) if (g_vb.n[b] >= 120) m++; return m; }

//  vibra | vibra on|off | vibra captura on|off | vibra olvidar
void vibraJson(Print& out) {
  out.printf("{\"vb\":%d,\"vc\":%d,\"vm\":%u,\"vn\":%lu,\"vs\":%.2f,\"va\":%d}\n", g_vbActiva ? 1 : 0, g_vbCaptura ? 1 : 0,
             vibraMaduros(), (unsigned long)g_vbVentanas, g_vbScore, datos.vibraAlerta ? 1 : 0);
}

void vibraComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (c1 == "on" || c1 == "off") { g_vbActiva = c1 == "on"; vibraGuardar(false); }
  else if (c1 == "captura") { g_vbCaptura = c2 == "on"; vibraGuardar(false); }
  else if (c1 == "olvidar") { memset(&g_vb, 0, sizeof g_vb); g_vb.magic = MAGIC_VIBRA; datos.vibraAlerta = false; vibraGuardar(true); }
  vibraJson(out);
}

// ================================================================
// 21f) MÁS IA Y AYUDAS: baches, estado de los componentes, llave de proximidad y resumen semanal
// ================================================================
// --- IA de baches: un golpe vertical (en la dirección de la gravedad con la moto derecha) mucho más fuerte que la
// vibración normal de ese momento. Se compara contra la vibración que viene trayendo (adaptativo): en empedrado o a
// muchas RPM sube el umbral solo. Rodando a más de 15 km/h y con GPS. Va a baches.csv y a la app (su mapa de baches).
const float BACHE_MIN_G = 0.45f;       // nunca menos que esto
const float BACHE_VECES = 4.0f;        // ... ni menos de 4 veces la vibración normal
float g_vertRms = 0.1f;
uint32_t g_bacheUlt = 0;
uint16_t g_bachesHoy = 0;

void bachesRevisar() {
  if (g_modoSeguro) return;
  float nr = sqrtf(P.imuRef[0] * P.imuRef[0] + P.imuRef[1] * P.imuRef[1] + P.imuRef[2] * P.imuRef[2]);
  if (nr < 0.5f) return;
  float vert = (g_acc[0] * P.imuRef[0] + g_acc[1] * P.imuRef[1] + g_acc[2] * P.imuRef[2]) / nr - nr;   // g extra hacia arriba/abajo
  float v = isnan(datos.vel) ? 0 : datos.vel;
  float f = fabsf(vert);
  bool golpe = f > max(BACHE_MIN_G, BACHE_VECES * g_vertRms);
  g_vertRms = sqrtf(g_vertRms * g_vertRms * 0.98f + vert * vert * 0.02f);   // vibración normal (~1 s)
  if (!golpe || g_modoDemo || v < 15 || !datos.gpsFix || millis() - g_bacheUlt < 1500) return;
  g_bacheUlt = millis();
  g_bachesHoy++;
  float fuerza = f * 9.81f;            // en m/s², como los mide el teléfono
  char l[96];
  char fe[24];
  fechaTexto(fe, sizeof fe, ahora());
  snprintf(l, sizeof l, "%s,%.6f,%.6f,%.2f,%.0f", fe, datos.lat, datos.lon, fuerza, v);
  sdAgregar("/baches.csv", "fecha,lat,lon,fuerza_ms2,vel", l);
  snprintf(l, sizeof l, "{\"k\":\"b\",\"la\":%.6f,\"lo\":%.6f,\"f\":%.1f}", datos.lat, datos.lon, fuerza);
  bleEvento(l);
}

// --- Estado de los componentes: 0-100 y qué hacer, con lo que la tarjeta ya mide.
extern float g_vbRuedaZ;

float mantFraccion(uint8_t i) { return P.mant[i].intKm ? constrain(mantKmDesde(i) / P.mant[i].intKm, 0.0f, 1.5f) : 0; }

uint8_t saludCalcular(ItemSalud* it) {
  // Batería: voltaje en reposo, tendencia, último arranque y carga del alternador
  int p = 100; String c = "Bien.";
  float ur = reposoUltimo();
  if (ur > 5 && ur < 12.2f) { p -= 40; c = "En reposo está baja (" + String(ur, 2) + " V): cárgala o revísala."; }
  else if (ur > 5 && ur < 12.4f) { p -= 20; c = "En reposo está a media carga (" + String(ur, 2) + " V)."; }
  int dias = diasHastaBateriaDebil();
  if (dias >= 0 && dias < 30) { p -= 20; c = "Va bajando: en ~" + String(dias) + " días quedaría débil."; }
  float dip = NAN;
  for (uint8_t i = 0; i < NUM_ARRANQUES_DIAG; i++) { float x = A.arranques[(A.idxArr + NUM_ARRANQUES_DIAG - 1 - i) % NUM_ARRANQUES_DIAG]; if (!isnan(x)) { dip = x; break; } }
  if (!isnan(dip) && dip < 9.6f) { p -= 35; c = "Al dar marcha baja a " + String(dip, 1) + " V: la batería ya está cansada."; }
  else if (!isnan(dip) && dip < 10.2f) { p -= 15; c = "Al dar marcha baja a " + String(dip, 1) + " V: vigílala."; }
  if (g_estadoCarga == 2) { p -= 40; c = "El alternador no está cargando: revisa el regulador."; }
  if (g_estadoCarga == 3) { p -= 40; c = "Sobrecarga: el regulador está fallando."; }
  it[0] = {"Batería", constrain(p, 0, 100), c};
  // Cadena: km desde la última lubricada + vibración a la vuelta de la rueda (IA de vibraciones)
  float fr = mantFraccion(0);
  p = 100 - (int)(70 * min(fr, 1.0f)); c = fr >= 1 ? "Ya toca lubricarla y ajustarla." : fr > 0.7f ? "Pronto toca lubricarla." : "Bien.";
  if (g_vbRuedaZ > 2.5f) { p -= 25; c = "Vibra raro a la vuelta de la rueda: revisa la tensión de la cadena y el rin."; }
  it[1] = {"Cadena", constrain(p, 0, 100), c};
  // Encendido: chispas que faltan, irregularidad, ralentí y bujía
  p = 100; c = "Bien.";
  noInterrupts(); uint32_t pul = g_pulsos, fal = g_chispaFaltas, irs = g_irrSuma, irn = g_irrN; interrupts();
  float pf = pul > 2000 ? 100.0f * fal / pul : 0;
  if (pf > 2) { p -= 50; c = "Faltan chispas (" + String(pf, 1) + " %): revisa bujía, capuchón y cable."; }
  else if (pf > 0.5f) { p -= 25; c = "Se brinca alguna chispa: revisa la bujía."; }
  if (irn > 500 && irs / irn > 120) { p -= 20; if (c == "Bien.") c = "El motor va irregular."; }
  if (ralentiFuera()) { p -= 15; if (c == "Bien.") c = "Ralentí fuera de rango (" + String((int)g_ralenti) + " rpm)."; }
  if (mantFraccion(3) >= 1) { p -= 20; if (c == "Bien.") c = "Ya toca cambiar la bujía."; }
  it[2] = {"Encendido", constrain(p, 0, 100), c};
  // Frenos: km desde el último servicio
  fr = mantFraccion(4);
  it[3] = {"Frenos", constrain(100 - (int)(70 * min(fr, 1.0f)), 0, 100), fr >= 1 ? String("Ya toca revisar balatas.") : fr > 0.7f ? String("Pronto toca revisarlas.") : String("Bien.")};
  // Motor: aceite, temperatura y ralentí
  float frKm = mantFraccion(1), frEf = iaAceiteFraccion();        // km del odómetro vs km efectivos (uso pesado)
  fr = max(frKm, frEf);
  p = 100 - (int)(50 * min(fr, 1.0f)); c = fr >= 1 ? "Ya toca cambio de aceite." : fr > 0.7f ? "Pronto toca cambio de aceite." : "Bien.";
  if (fr > 0.7f && frEf > frKm + 0.1f) c += " (lo has exigido: muchas RPM, calor o viajes cortos)";
  if (!isnan(datos.tempC) && datos.tempC > TEMP_MAX_C) { p -= 40; c = "Se está calentando de más (" + String((int)datos.tempC) + " °C)."; }
  if (mantFraccion(2) >= 1) { p -= 10; if (c == "Bien.") c = "Ya toca cambiar el filtro."; }
  it[4] = {"Motor", constrain(p, 0, 100), c};
  // Embrague: IA del motor (21i)
  p = iaEmbraguePuntos(c);
  it[5] = {"Embrague", p, c};
  return 6;
}

//  salud      estado de los componentes en JSON (la app y Telegram)
void saludJson(Print& out) {
  ItemSalud it[6];
  uint8_t n = saludCalcular(it);
  out.print(F("{\"salud\":["));
  for (uint8_t i = 0; i < n; i++) {
    char cons[80];
    textoSeguro(cons, sizeof cons, it[i].consejo.c_str());
    out.printf("%s{\"c\":\"%s\",\"p\":%d,\"t\":\"%s\"}", i ? "," : "", it[i].nombre, it[i].puntos, cons);
  }
  out.println(F("]}"));
}

// --- Llave de proximidad (APAGADA de fábrica): al girar la llave con la moto parada, el bloqueo (relevador 1) se
// queda puesto hasta que tu teléfono vinculado (el POCO o el iPhone) se conecte cifrado, o escribas tu código con
// los 3 botones (de fábrica: arriba, arriba, abajo, OK). Nunca bloquea rodando; ya liberada no vuelve hasta apagar.
struct Llave { uint32_t magic; bool activa; uint8_t codigo[4]; };
const uint32_t MAGIC_LLAVE = 0xF150C1A1;
Llave g_llave;
bool g_llaveCerrada = false;
uint8_t g_llaveIdx = 0;

void llaveCargar() {
  Preferences s;
  s.begin("llave", true);
  bool ok = s.getBytesLength("l") == sizeof(Llave) && s.getBytes("l", &g_llave, sizeof(Llave)) == sizeof(Llave) && g_llave.magic == MAGIC_LLAVE;
  s.end();
  if (!ok) { g_llave = {MAGIC_LLAVE, false, {EV_ARRIBA, EV_ARRIBA, EV_ABAJO, EV_OK}}; }
}

void llaveGuardar() { Preferences s; s.begin("llave", false); s.putBytes("l", &g_llave, sizeof g_llave); s.end(); }

bool telefonoCerca();   // en la parte del Bluetooth (29b): un teléfono vinculado conectado y cifrado
bool llaveroPresente();  // llavero TamaXOF con la clave, hace menos de 15 s (sección del llavero, abajo)
void llaveroCambiar(bool on);
extern bool g_llaveroOn;

void llaveTick() {
  static bool ignAntes = false;
  bool ign = datos.ignicion;
  if (!ign && g_paroLlavero) { g_paroLlavero = false; releAplicar(); }   // el paro dura hasta quitar la llave
  if (!g_llave.activa || g_modoDemo) { g_llaveCerrada = false; ignAntes = ign; return; }
  float v = isnan(datos.vel) ? 0 : datos.vel;
  bool tuyo = telefonoCerca() || llaveroPresente();
  if (ign && !ignAntes && v < VEL_MAX_CORTE && !tuyo) { g_llaveCerrada = true; g_llaveIdx = 0; }
  if (!ign) g_llaveCerrada = false;
  if (g_llaveCerrada && tuyo) { g_llaveCerrada = false; aviso(telefonoCerca() ? "Telefono OK" : "Llavero OK"); }
  ignAntes = ign;
}

// --- Llavero TamaXOF (ESP-NOW cifrado, ver llavero/LEEME.md). PRENDIDO de fábrica; "llave llavero off" lo apaga.
// Mientras la tarjeta está despierta el WiFi se queda en STA (sin conectarse a nada) para poder oír al llavero.
// Órdenes: presencia (libera la llave de proximidad), bloquear (como /bloquear: solo parada), apagar (botón de
// paro: corta aunque vayas rodando, porque lo pides tú manteniendo OK 2 s; dura hasta "permitir" o quitar la
// llave), permitir (quita paro y bloqueo) y buscar (sirena 5 s si configuraste una en la alarma).
bool g_llaveroOn = true;

void llaveroCargar() { Preferences s; s.begin("llave", true); g_llaveroOn = s.getBool("tx", true); s.end(); }

#if USAR_LLAVERO
bool llaveroPresente() { return g_llaveroOn && llaveroCerca(); }

void llaveroCambiar(bool on) {
  g_llaveroOn = on;
  Preferences s; s.begin("llave", false); s.putBool("tx", on); s.end();
  if (on) txMotoIniciar(); else txMotoParar();
}

// Apaga el WiFi "de verdad" solo si el llavero no lo necesita; si no, nada más se desconecta y se queda en STA.
void wifiSoltar() {
  if (g_llaveroOn) { WiFi.disconnect(false); if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA); }
  else WiFi.mode(WIFI_OFF);
}

bool txMotoEjecutar(uint8_t orden) {
  TextoPrint tp;
  switch (orden) {
    case OR_PRESENCIA:
      if (g_llaveCerrada) { g_llaveCerrada = false; g_llaveIdx = 0; aviso("Llavero OK"); releAplicar(); }
      return true;
    case OR_BLOQUEAR:
      return corteCambiar(true, tp);                     // igual que /bloquear: se niega rodando
    case OR_APAGAR:
      if (g_modoDemo) return false;
      g_paroLlavero = true;
      releAplicar();
      registrarEvento(EVT_CORTE, 2);
      aviso("PARO (llavero)");
      return true;
    case OR_PERMITIR:
      g_paroLlavero = false;
      if (g_llaveCerrada) { g_llaveCerrada = false; g_llaveIdx = 0; }
      if (P.corteActivo || g_corteCaida) corteCambiar(false, tp); else releAplicar();
      aviso("Motor libre (llavero)");
      return true;
    case OR_BUSCAR:
      if (!g_alarma.sirena) return false;
      g_sirenaHasta = millis() + 5000;
      return true;
    case OR_PRESTAR:                                     // "prestar moto": arranca con la pura llave
      g_llave.activa = false;
      g_llaveCerrada = false;
      llaveGuardar();
      releAplicar();
      aviso("Moto prestada");
      return true;
    case OR_DEVOLVER:                                    // vuelve la llave de proximidad
      g_llave.activa = true;
      llaveGuardar();
      aviso("Llave prox. ON");
      return true;
  }
  return false;
}

bool construirAlerta(char* txt, size_t n, Icono& icono);   // sección 22

// Telemetría para la pantalla "Tablero" del llavero (4 veces por segundo mientras la tiene abierta)
void txMotoTele(TxTele& t) {
  TxEstado e = {};
  txMotoLlenar(e);
  t.flags = e.flags;
  t.vel = e.vel;
  t.gas = e.gas;
  t.vMoto_cV = e.vMoto_cV;
  t.km10 = e.km10;
  t.epoch = e.epoch;
  t.rpm = datos.rpm < 0 ? -1 : (int16_t)min(datos.rpm, 30000);
  t.marcha = datos.neutral ? 0 : (int8_t)datos.marcha;
  t.temp10 = isnan(datos.tempC) ? INT16_MIN : (int16_t)lroundf(datos.tempC * 10);
  char txt[sizeof t.alerta];
  Icono ic;
  if (construirAlerta(txt, sizeof txt, ic)) {
    t.tipoAlerta = ic == ICO_BT ? TA_TEL : TA_MOTO;
    memcpy(t.alerta, txt, sizeof t.alerta);
    t.alerta[sizeof t.alerta - 1] = 0;
  }
}

void txMotoLlenar(TxEstado& e) {
  float v = isnan(datos.vel) ? 0 : datos.vel;
  e.flags = 0;
  if (P.corteActivo || g_corteCaida || g_llaveCerrada) e.flags |= EF_BLOQ;
  if (g_paroLlavero) e.flags |= EF_APAGADO;
  if (datos.ignicion) e.flags |= EF_IGN;
  if (v > VEL_MAX_CORTE) e.flags |= EF_RODANDO;
  if (g_llave.activa) e.flags |= EF_LLAVE;
  e.vMoto_cV = isnan(datos.vMoto) ? -1 : (int16_t)lroundf(datos.vMoto * 100);
  e.gas = datos.gasPct < 0 ? -1 : (int8_t)constrain(datos.gasPct, 0, 100);
  e.vel = (uint8_t)constrain((int)lroundf(v), 0, 255);
  e.km10 = (uint32_t)(P.odometro * 10);
  e.epoch = g_rtcOk ? ahoraEpoch() : 0;
}
#else
bool llaveroPresente() { return false; }
void llaveroCambiar(bool on) { g_llaveroOn = on; }
#endif

bool llaveBoton(uint8_t ev) {
  if (!g_llaveCerrada) return false;
  if (ev == EV_OK_LARGO) return true;
  if (ev == g_llave.codigo[g_llaveIdx]) {
    if (++g_llaveIdx >= 4) { g_llaveCerrada = false; g_llaveIdx = 0; aviso("Codigo OK"); releAplicar(); }
  } else g_llaveIdx = (ev == g_llave.codigo[0]) ? 1 : 0;
  return true;
}

//  llave | llave on|off | llave codigo <4 de a/b/o>  (a = arriba, b = abajo, o = OK)
void llaveComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (c1 == "on" || c1 == "off") { g_llave.activa = c1 == "on"; if (!g_llave.activa) g_llaveCerrada = false; llaveGuardar(); }
  else if (c1 == "llavero" && (c2 == "on" || c2 == "off")) { llaveroCambiar(c2 == "on"); }
  else if (c1 == "codigo") {
    if (c2.length() != 4) { out.println(F("Usa: llave codigo aabo (a arriba, b abajo, o OK)")); return; }
    for (uint8_t i = 0; i < 4; i++) {
      char x = c2[i];
      if (x != 'a' && x != 'b' && x != 'o') { out.println(F("Solo a, b u o.")); return; }
      g_llave.codigo[i] = x == 'a' ? EV_ARRIBA : x == 'b' ? EV_ABAJO : EV_OK;
    }
    llaveGuardar();
  }
  out.printf("{\"ll\":%d,\"lc\":%d,\"tel\":%d,\"tx\":%d,\"txc\":%d,\"paro\":%d}\n", g_llave.activa ? 1 : 0,
             g_llaveCerrada ? 1 : 0, telefonoCerca() ? 1 : 0, g_llaveroOn ? 1 : 0, llaveroPresente() ? 1 : 0, g_paroLlavero ? 1 : 0);
}

// --- Resumen semanal (Telegram, el lunes): km, viajes, gasolina, velocidad máxima y baches
struct Semana { uint32_t magic, id; float km, litros, vmax; uint16_t viajes, baches; };
const uint32_t MAGIC_SEMANA = 0xF150D1A1;
Semana g_semana;

uint32_t semanaId() { return g_rtcOk ? (ahoraEpoch() - 345600UL) / 604800UL : 0; }   // cambia los lunes a las 0:00

void semanaCargar() {
  Preferences s; s.begin("semana", true);
  bool ok = s.getBytesLength("s") == sizeof(Semana) && s.getBytes("s", &g_semana, sizeof g_semana) == sizeof g_semana && g_semana.magic == MAGIC_SEMANA;
  s.end();
  if (!ok) { memset(&g_semana, 0, sizeof g_semana); g_semana.magic = MAGIC_SEMANA; g_semana.id = semanaId(); }
}

void semanaGuardar() { Preferences s; s.begin("semana", false); s.putBytes("s", &g_semana, sizeof g_semana); s.end(); }

void semanaSumarViaje(float km, float litros, float vmax) {
  if (g_modoDemo) return;
  g_semana.km += km; g_semana.litros += litros; g_semana.viajes++;
  g_semana.vmax = max(g_semana.vmax, vmax);
  g_semana.baches += g_bachesHoy; g_bachesHoy = 0;
  semanaGuardar();
}

/** Texto del resumen de la semana que terminó ("" si no hubo viajes). */
String semanaTexto() {
  if (g_semana.viajes == 0) return "";
  String t = "📊 Tu semana en la FT150TS\n🛣️ " + String(g_semana.km, 1) + " km en " + String(g_semana.viajes) + " viajes\n";
  if (g_semana.litros > 0.1f) t += "⛽ ~" + String(g_semana.litros, 1) + " L (" + String(g_semana.km / g_semana.litros, 1) + " km/L)\n";
  t += "🏁 Máxima " + String((int)g_semana.vmax) + " km/h\n";
  if (g_semana.baches) t += "🕳️ " + String(g_semana.baches) + " baches\n";
  t += "🔧 Escribe /salud para ver cómo está la moto.";
  return t;
}

// ================================================================
// 21g) PLACA E: EXPANSIÓN I2C (PCF8574 en 0x20)
// ================================================================
// P0 = relevador 1 (BOMBA), P1/P2 = relevadores 2 y 3, P3 = salida aislada, P4..P7 = entradas 1..4. Todo activo en 0.
// Las entradas se leen solo si su bit está en 1 (el PCF solo jala a tierra), así que siempre se escriben en 1.
// La INT del PCF no llega a la placa B: se lee cada 100 ms. Sin la placa E todo sigue igual (se busca cada 5 s).
// Al arrancar y antes de dormir se escribe 0xFF: si la tarjeta se reinicia con la BOMBA prendida, se apaga en < 1 s.
const uint8_t  E_DIR             = 0x20;
const uint16_t E_BOMBA_MAX_S     = 600;    // tope de una inflada (10 min): casi todos los infladores piden descanso
const uint16_t E_BOMBA_DESCANSO_S = 300;   // después de llegar al tope, 5 min sin poder prenderla
const float    E_BOMBA_ARRANQUE_V = 11.8f; // motor apagado y batería abajo de esto: no arranca (prende el motor)
const float    E_BOMBA_CORTE_V   = 10.5f;  // inflando, si la batería cae abajo de esto 2 s: se apaga (batería o motor trabado)
// Qué hay en las 4 entradas de la placa E (las mismas opciones que ENT2/ENT3 de la placa B)
const FuncionEntrada FUNCION_E[4] = {ENT_LIBRE, ENT_LIBRE, ENT_LIBRE, ENT_LIBRE};

bool g_eHay = false;              // la placa E contesta
uint8_t g_eFallas = 0;            // errores I2C seguidos
uint8_t g_eSal = 0;               // bit 0 BOMBA, 1 relevador 2, 2 relevador 3, 3 salida (1 = prendido)
uint32_t g_eHasta[4] = {0, 0, 0, 0};
uint8_t g_eEnt = 0;               // bits 0..3: 1 = la entrada tiene voltaje
uint8_t g_eCorto = 0;             // salidas que se leen al revés (pista en corto o PCF dañado)
uint32_t g_eBombaDesde = 0, g_eDescansoHasta = 0, g_eBajoDesde = 0, g_eBuscar = 0;
String g_eMotivo = "";            // por qué se apagó la BOMBA la última vez

void guardianError(uint8_t cod, const String& texto);
extern uint32_t g_reiniciarEn;     // "reiniciar" (sección 28): el guardián la usa para reiniciar ordenadamente
const uint8_t ERR_PLACA_E = 10, ERR_BOMBA = 11, ERR_E_CORTO = 12;

bool pcfEscribir(uint8_t v) { Wire.beginTransmission(E_DIR); Wire.write(v); return Wire.endTransmission() == 0; }
int pcfLeer() { if (Wire.requestFrom(E_DIR, (uint8_t)1) != 1) return -1; return Wire.read(); }
uint8_t eByte() { return (uint8_t)(0xF0 | (~g_eSal & 0x0F)); }   // salidas activas en 0, entradas en 1

void placaEBegin() {
  g_eSal = 0;
#if !USAR_PLACA_E
  return;
#endif
  g_eHay = pcfEscribir(0xFF);
  Serial.printf("Placa E (0x%02X): %s\n", E_DIR, g_eHay ? "si" : "no esta");
}

/** Todo apagado (antes de dormir o si algo falla). */
void placaEApagar() {
  g_eSal = 0;
  for (uint8_t i = 0; i < 4; i++) g_eHasta[i] = 0;
  if (g_eHay) pcfEscribir(0xFF);
}

void eBombaParar(const String& motivo) {
  if (!(g_eSal & 1)) return;
  g_eSal &= ~1;
  g_eHasta[0] = 0;
  g_eMotivo = motivo;
  Serial.println("BOMBA apagada: " + motivo);
}

void placaETick() {
#if !USAR_PLACA_E
  return;
#endif
  uint32_t ms = millis();
  if (!g_eHay) {
    if (ms - g_eBuscar < 5000) return;
    g_eBuscar = ms;
    if (!pcfEscribir(0xFF)) return;
    g_eHay = true; g_eFallas = 0; g_eSal = 0;
    Serial.println(F("Placa E conectada"));
  }
  for (uint8_t i = 0; i < 4; i++)
    if (g_eHasta[i] && (int32_t)(ms - g_eHasta[i]) >= 0) {
      if (i == 0) eBombaParar("terminó el tiempo");
      else g_eSal &= ~(1 << i);
      g_eHasta[i] = 0;
    }
  // BOMBA: tope de tiempo, batería y moto en movimiento
  if (g_eSal & 1) {
    float v = datos.vMoto, vel = isnan(datos.vel) ? 0 : datos.vel;
    if (ms - g_eBombaDesde > E_BOMBA_MAX_S * 1000UL) {
      eBombaParar("llegó al tope de " + String(E_BOMBA_MAX_S / 60) + " min (descansa " + String(E_BOMBA_DESCANSO_S / 60) + " min)");
      g_eDescansoHasta = ms + E_BOMBA_DESCANSO_S * 1000UL;
    } else if (vel > 5) eBombaParar("la moto empezó a moverse");
    else if (!isnan(v) && v > 5 && v < E_BOMBA_CORTE_V) {
      if (!g_eBajoDesde) g_eBajoDesde = ms;
      else if (ms - g_eBajoDesde > 2000) {
        eBombaParar("la batería cayó a " + String(v, 1) + " V");
        guardianError(ERR_BOMBA, "La BOMBA se apagó sola: la batería cayó a " + String(v, 1) + " V (batería débil o el motor de la bomba se trabó)");
      }
    } else g_eBajoDesde = 0;
  } else g_eBajoDesde = 0;

  uint8_t b = eByte();
  int r = pcfEscribir(b) ? pcfLeer() : -1;
  if (r < 0) {
    if (++g_eFallas >= 3) {
      g_eHay = false;
      bool habia = g_eSal != 0;
      g_eSal = 0;
      guardianError(ERR_PLACA_E, habia ? "La placa E dejó de contestar con algo prendido: revisa el cable I2C (sus relevadores pueden quedarse como estaban)"
                                       : "La placa E dejó de contestar: revisa el cable I2C");
    }
    return;
  }
  g_eFallas = 0;
  // Una salida apagada (1) que se lee en 0 = algo la jala a tierra: corto. Se apaga y se avisa una vez.
  uint8_t corto = (uint8_t)(b & ~r & 0x0F);
  if (corto && corto != g_eCorto) guardianError(ERR_E_CORTO, "Placa E: la salida P" + String(__builtin_ctz(corto)) + " se lee al revés (corto en la pista o el PCF8574 dañado)");
  g_eCorto = corto;
  g_eEnt = (uint8_t)((~r >> 4) & 0x0F);
}

/** Entradas de la placa E con función de freno o direccional (las lee entradasActualizar). */
void placaEEntradas(bool& freno, uint32_t ms) {
  if (!g_eHay) return;
  for (uint8_t i = 0; i < 4; i++) {
    if (!(g_eEnt & (1 << i))) continue;
    if (FUNCION_E[i] == ENT_FRENO) freno = true;
    if (FUNCION_E[i] == ENT_DIRECCIONAL) g_dirUltPulso = ms;
  }
}

void placaEJson(Print& out) {
  uint32_t ms = millis();
  long resta = (g_eSal & 1) && g_eHasta[0] ? (long)(g_eHasta[0] - ms) / 1000 : -1;
  long descanso = g_eDescansoHasta && (int32_t)(g_eDescansoHasta - ms) > 0 ? (long)(g_eDescansoHasta - ms) / 1000 : 0;
  char mot[64];
  textoSeguro(mot, sizeof mot, g_eMotivo.c_str());
  out.printf("{\"e\":{\"hay\":%d,\"s\":[%d,%d,%d,%d],\"in\":[%d,%d,%d,%d],\"bt\":%ld,\"des\":%ld,\"corto\":%u,\"mot\":\"%s\"}}\n",
             g_eHay, g_eSal & 1, (g_eSal >> 1) & 1, (g_eSal >> 2) & 1, (g_eSal >> 3) & 1,
             g_eEnt & 1, (g_eEnt >> 1) & 1, (g_eEnt >> 2) & 1, (g_eEnt >> 3) & 1, resta, descanso, g_eCorto, mot);
}

//  e                                   estado de la placa E
//  e bomba on [segundos] | off         BOMBA (de fábrica 3 min; tope 10 min)
//  e 2|3|s on [segundos] | off         relevadores 2 y 3 de la placa E y su salida aislada
void placaEComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (c1 == "") { placaEJson(out); return; }
  if (!g_eHay) { out.println(F("La placa E no contesta (revisa el cable I2C y que su dirección sea 0x20).")); return; }
  int8_t i = c1 == "bomba" || c1 == "1" ? 0 : c1 == "2" ? 1 : c1 == "3" ? 2 : (c1 == "s" || c1 == "salida") ? 3 : -1;
  if (i < 0 || (c2 != "on" && c2 != "off")) { out.println(F("Usa: e bomba|2|3|s on [segundos] | off")); return; }
  uint32_t ms = millis();
  if (c2 == "off") {
    if (i == 0) eBombaParar("la apagaste");
    else { g_eSal &= ~(1 << i); g_eHasta[i] = 0; }
  } else {
    uint32_t s = (uint32_t)palabra(low, 3).toInt();
    if (i == 0) {
      float v = datos.vMoto, vel = isnan(datos.vel) ? 0 : datos.vel;
      if (g_eDescansoHasta && (int32_t)(g_eDescansoHasta - ms) > 0) { out.printf("La BOMBA descansa %ld s más.\n", (long)(g_eDescansoHasta - ms) / 1000); return; }
      if (vel > 3) { out.println(F("Con la moto en movimiento no.")); return; }
      if (!g_motorEnc && !isnan(v) && v > 5 && v < E_BOMBA_ARRANQUE_V) {
        out.printf("Batería a %.1f V: prende el motor para inflar.\n", v); return;
      }
      s = constrain(s ? s : 180, (uint32_t)5, (uint32_t)E_BOMBA_MAX_S);
      if (!(g_eSal & 1)) g_eBombaDesde = ms;
      g_eMotivo = "";
    } else if (s) s = min(s, (uint32_t)86400);
    g_eSal |= (1 << i);
    g_eHasta[i] = s ? ms + s * 1000UL : 0;
  }
  placaETick();
  placaEJson(out);
}

// ================================================================
// 21h) GUARDIÁN: detecta fallas, se protege y te avisa
// ================================================================
// - Vigilante (watchdog): si loop() se traba 30 s, la tarjeta se reinicia sola en vez de quedarse congelada.
// - Al arrancar revisa por qué se reinició (falla, vigilante, bajón de voltaje) y lo anota.
// - 3 fallas seguidas en menos de 5 min = MODO SEGURO: apaga lo que no es indispensable (IA de vibraciones,
//   baches, LEDs) para que el tablero, el Bluetooth, la OTA y el WiFi sigan y la puedas arreglar.
// - Temperatura del chip > 80 °C: baja el procesador a 80 MHz hasta que baje de 65 °C.
// - Memoria libre muy baja: avisa y, estacionada, se reinicia ordenadamente antes de que truene.
// - Componentes que fallan (reloj, MPU, SD, temperatura, LCD), el regulador de la moto y la placa E.
// Todo queda en una bitácora de 12 renglones (NVS) y lo nuevo se manda por Telegram la próxima vez que haya WiFi
// de casa (y a la app por Bluetooth como evento "w"). Consola: "errores" / "errores borrar"; Telegram: /errores.
#include <esp_task_wdt.h>
const uint32_t GUARDIA_WDT_MS = 30000;
const uint8_t  N_ERRORES = 12;
const uint8_t  ERR_REINICIO = 1, ERR_MODO_SEGURO = 2, ERR_TEMP_CHIP = 3, ERR_MEMORIA = 4, ERR_COMPONENTE = 20, ERR_REGULADOR = 6, ERR_EMBRAGUE = 7;   // componentes: 20 + cuál (0..4)
struct RegError { uint32_t t; uint8_t cod; uint8_t enviado; char txt[110]; };
struct Bitacora { uint32_t magic; uint8_t idx; RegError r[N_ERRORES]; uint8_t compOk; };
const uint32_t MAGIC_BITACORA = 0xF150E44B;
Bitacora g_bit;
bool g_bitSucia = false;
RTC_DATA_ATTR uint8_t g_fallasSeguidas = 0;
bool g_chipLento = false;
uint32_t g_guardiaDesde = 0;
uint8_t g_cargaAntes = 0;

void bitacoraCargar() {
  Preferences s;
  s.begin("guardian", true);
  bool ok = s.getBytesLength("b") == sizeof(Bitacora) && s.getBytes("b", &g_bit, sizeof(Bitacora)) == sizeof(Bitacora) &&
            g_bit.magic == MAGIC_BITACORA;
  s.end();
  if (!ok) { memset(&g_bit, 0, sizeof g_bit); g_bit.magic = MAGIC_BITACORA; g_bit.compOk = 0; }   // 0: lo que nunca estuvo no se reporta
}

void bitacoraGuardar() {
  if (!g_bitSucia) return;
  Preferences s;
  s.begin("guardian", false);
  s.putBytes("b", &g_bit, sizeof g_bit);
  s.end();
  g_bitSucia = false;
}

/** Anota una falla (si la misma ya se anotó en la última hora, no se repite) y avisa. */
void guardianError(uint8_t cod, const String& texto) {
  // Freno en RAM (aunque no haya reloj): la misma clase de falla máximo una vez cada 10 min. Así un cable que hace
  // falso contacto no escribe la flash cada 5 s.
  static uint32_t ultimaVez[32] = {0};
  uint32_t ms = millis();
  if (cod < 32 && ultimaVez[cod] && ms - ultimaVez[cod] < 600000UL) return;
  if (cod < 32) ultimaVez[cod] = ms ? ms : 1;
  uint32_t t = g_rtcOk ? ahoraEpoch() : 0;
  for (uint8_t i = 0; i < N_ERRORES; i++) {
    const RegError& e = g_bit.r[i];
    if (e.cod == cod && t && e.t && t - e.t < 3600 && texto.startsWith(String(e.txt).substring(0, 20))) return;
  }
  RegError& e = g_bit.r[g_bit.idx];
  g_bit.idx = (g_bit.idx + 1) % N_ERRORES;
  e.t = t; e.cod = cod; e.enviado = 0;
  cortarUtf8(e.txt, sizeof e.txt, texto.c_str());
  g_bitSucia = true;
  bitacoraGuardar();
  Serial.println("[GUARDIAN] " + texto);
  char ev[48];
  snprintf(ev, sizeof ev, "{\"k\":\"w\",\"c\":%u}", cod);
  bleEvento(ev);
}

const char* motivoReinicio(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_PANIC: return "una falla del programa (panic)";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "el vigilante (el programa se trabó)";
    case ESP_RST_BROWNOUT: return "un bajón de voltaje (revisa la alimentación de 5 V y la celda)";
    default: return nullptr;
  }
}

/** Al arrancar (después de nvsCargar y del reloj). */
void guardianBegin() {
  bitacoraCargar();
  esp_reset_reason_t r = esp_reset_reason();
  const char* m = motivoReinicio(r);
  if (m) {
    if (g_fallasSeguidas < 255) g_fallasSeguidas++;
    guardianError(ERR_REINICIO, String("La tarjeta se reinició por ") + m + ".");
  } else if (r == ESP_RST_POWERON) g_fallasSeguidas = 0;
  if (g_fallasSeguidas >= 3) {
    g_modoSeguro = true;
    guardianError(ERR_MODO_SEGURO, "MODO SEGURO: 3 reinicios por falla seguidos. Apagué la IA de vibraciones, los baches y los LEDs. "
                                   "El tablero, Bluetooth, OTA y WiFi siguen. Manda 'errores' o actualiza el firmware.");
  }
}

/** Al terminar setup(): el vigilante empieza a cuidar loop(). */
void guardianVigilar() {
  esp_task_wdt_config_t c = {};
  c.timeout_ms = GUARDIA_WDT_MS;
  c.idle_core_mask = 1;                 // también cuida que el núcleo 0 no se quede sin respirar
  c.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&c) != ESP_OK) esp_task_wdt_init(&c);
  enableLoopWDT();
  g_guardiaDesde = millis();
}

/** Cada minuto. */
void guardianTick() {
  uint32_t ms = millis();
  // 5 min sin reiniciarse: se olvida la racha (el modo seguro sigue hasta el siguiente arranque)
  if (g_fallasSeguidas && ms - g_guardiaDesde > 300000) g_fallasSeguidas = 0;
  // Temperatura del chip
  float tc = temperatureRead();
  if (!g_chipLento && tc > 80) {
    setCpuFrequencyMhz(80); g_chipLento = true;
    guardianError(ERR_TEMP_CHIP, "El chip está a " + String(tc, 0) + " °C: bajé el procesador a 80 MHz. Revisa que la caja ventile y no le dé el sol directo.");
  } else if (g_chipLento && tc < 65) { setCpuFrequencyMhz(240); g_chipLento = false; }
  // Memoria
  uint32_t libre = ESP.getFreeHeap();
  if (libre < 25000) guardianError(ERR_MEMORIA, "Memoria libre baja: " + String(libre / 1024) + " KB.");
  float vel = isnan(datos.vel) ? 0 : datos.vel;
  if (libre < 12000 && !g_motorEnc && vel < 1 && !g_otaActivo) {
    guardianError(ERR_MEMORIA, "Me reinicié para liberar memoria (" + String(libre / 1024) + " KB libres).");
    nvsGuardar();
    g_reiniciarEn = millis() + 500;
  }
  // Regulador / alternador
  if (g_estadoCarga != g_cargaAntes && (g_estadoCarga == 2 || g_estadoCarga == 3))
    guardianError(ERR_REGULADOR, g_estadoCarga == 2 ? "El alternador no está cargando la batería (" + String(datos.vMoto, 1) + " V con el motor prendido): revisa el regulador y el fusible."
                                                    : "Sobrecarga: la batería recibe " + String(datos.vMoto, 1) + " V. El regulador está fallando y puede dañar la batería y los focos.");
  g_cargaAntes = g_estadoCarga;
  bitacoraGuardar();
}

/** Componentes: avisa cuando uno que funcionaba deja de hacerlo (no cada arranque). Se llama tras el diagnóstico. */
void guardianComponentes() {
  const bool ok[5] = {g_rtcOk, g_imuOk, g_sdOk, g_tempOk, g_lcdOk};
  const char* nombre[5] = {"el reloj DS3231", "el MPU6050", "la tarjeta SD", "el sensor de temperatura", "la pantalla LCD"};
  uint8_t mask = 0;
  for (uint8_t i = 0; i < 5; i++) if (ok[i]) mask |= 1 << i;
  for (uint8_t i = 0; i < 5; i++)
    if ((g_bit.compOk & (1 << i)) && !ok[i]) guardianError(ERR_COMPONENTE + i, String("Dejó de responder ") + nombre[i] + ": revisa su cable o conector.");
  if (g_bit.compOk != mask) { g_bit.compOk = mask; g_bitSucia = true; bitacoraGuardar(); }
}

String fechaCorta(uint32_t t) {
  if (!t) return "--";
  DateTime d(t);                       // el reloj guarda la hora local
  char b[16];
  snprintf(b, sizeof b, "%02d/%02d %02d:%02d", d.day(), d.month(), d.hour(), d.minute());
  return b;
}

String erroresTexto(bool soloNuevos) {
  String t;
  for (uint8_t k = 0; k < N_ERRORES; k++) {
    const RegError& e = g_bit.r[(g_bit.idx + k) % N_ERRORES];
    if (!e.cod || (soloNuevos && e.enviado)) continue;
    t += "• " + fechaCorta(e.t) + " " + e.txt + "\n";
  }
  return t;
}

void erroresJson(Print& out) {
  out.printf("{\"err\":[");
  bool primero = true;
  for (uint8_t k = 0; k < N_ERRORES; k++) {
    const RegError& e = g_bit.r[(g_bit.idx + k) % N_ERRORES];
    if (!e.cod) continue;
    char tx[120];
    textoSeguro(tx, sizeof tx, e.txt);
    out.printf("%s{\"t\":%lu,\"c\":%u,\"x\":\"%s\"}", primero ? "" : ",", (unsigned long)e.t, e.cod, tx);
    primero = false;
  }
  out.printf("],\"seguro\":%d,\"tc\":%.0f,\"hp\":%u}\n", g_modoSeguro, temperatureRead(), (unsigned)(ESP.getFreeHeap() / 1024));
}

//  errores | errores borrar
void erroresComando(const String& low, Print& out) {
  if (palabra(low, 1) == "borrar") {
    uint8_t comp = g_bit.compOk;
    memset(&g_bit, 0, sizeof g_bit);
    g_bit.magic = MAGIC_BITACORA; g_bit.compOk = comp;
    g_bitSucia = true; bitacoraGuardar();
  }
  erroresJson(out);
}

/** Con WiFi de casa: manda por Telegram lo que no se ha mandado. */
void guardianEnviar() {
  if (!tgListo()) return;
  String t = erroresTexto(true);
  if (!t.length()) return;
  if (!tgEnviar("🛡️ La tarjeta detectó:\n" + t)) return;
  for (uint8_t i = 0; i < N_ERRORES; i++) g_bit.r[i].enviado = 1;
  g_bitSucia = true;
  bitacoraGuardar();
}

// ================================================================
// 21i) IA DEL MOTOR: EMBRAGUE QUE PATINA Y DESGASTE REAL DEL ACEITE
// ================================================================
// Embrague: en cada marcha aprende cuánto se aleja de lo normal la relación RPM/velocidad a velocidad constante
// (promedio y variación, Welford). Acelerando fuerte en 3a o más, si las RPM suben de más para la velocidad
// (la relación se va > 4 % y > 3 desviaciones arriba de lo normal durante 1.5 s), el embrague está patinando.
// Aceite: "km efectivos". Cada km vale más si el motor va muy revolucionado, muy caliente o frío (viajes cortos).
// Se guarda aparte ("ia" en NVS) para no tocar la memoria principal.
struct IaMotor {
  uint32_t magic;
  float embProm[NUM_MARCHAS], embM2[NUM_MARCHAS];   // desviación de la relación a velocidad constante (fracción)
  uint32_t embN[NUM_MARCHAS];
  uint16_t patinadas;              // veces que se detectó patinando (desde la última revisión)
  float kmEval;                    // km acelerando fuerte en 3a+ (para saber cuántas oportunidades hubo)
  float aceiteEf;                  // km efectivos desde el último cambio de aceite
  float aceiteRefKm;               // odómetro del último cambio (si cambias el aceite en el menú, se reinicia)
};
const uint32_t MAGIC_IA = 0xF150A1E0;
IaMotor g_ia;
bool g_iaSucia = false;
uint32_t g_iaGuardado = 0, g_patinaDesde = 0;
float g_velAntes = NAN;
uint32_t g_motorEncDesde = 0;

void iaCargar() {
  Preferences s;
  s.begin("ia", true);
  bool ok = s.getBytesLength("m") == sizeof(IaMotor) && s.getBytes("m", &g_ia, sizeof(IaMotor)) == sizeof(IaMotor) && g_ia.magic == MAGIC_IA;
  s.end();
  if (!ok) { memset(&g_ia, 0, sizeof g_ia); g_ia.magic = MAGIC_IA; g_ia.aceiteRefKm = P.mant[1].kmUltimo; }
}

void iaGuardar(bool ya) {
  if (!g_iaSucia || (!ya && millis() - g_iaGuardado < 300000)) return;
  Preferences s;
  s.begin("ia", false);
  s.putBytes("m", &g_ia, sizeof g_ia);
  s.end();
  g_iaSucia = false;
  g_iaGuardado = millis();
}

/** Cuánto "desgasta" el aceite este momento (1 = normal). */
float iaFactorAceite() {
  float f = 1.0f;
  if (datos.rpm > RPM_ROJO * 0.8f) f += 0.6f;                   // muy revolucionado
  if (!isnan(datos.tempC)) {
    if (datos.tempC > TEMP_MAX_C - 10) f += 0.5f;                // muy caliente
    else if (datos.tempC < 50) f += 0.4f;                        // frío: el aceite aún no protege bien
  } else if (g_motorEnc && millis() - g_motorEncDesde < 300000) f += 0.4f;   // sin sensor: los primeros 5 min
  return f;
}

/** Cada tick (100 ms), solo con sensores reales. */
void iaMotorTick(uint32_t dt) {
  if (g_modoDemo || g_modoSeguro) return;
  if (!g_motorEnc) g_motorEncDesde = millis();
  float v = isnan(datos.vel) ? 0 : datos.vel;
  // --- Aceite
  if (P.mant[1].kmUltimo != g_ia.aceiteRefKm) { g_ia.aceiteRefKm = P.mant[1].kmUltimo; g_ia.aceiteEf = 0; g_iaSucia = true; }
  if (v > 1) { g_ia.aceiteEf += v * dt / 3600000.0f * iaFactorAceite(); g_iaSucia = true; }
  // --- Embrague
  float a = isnan(g_velAntes) ? 0 : (v - g_velAntes) * 1000.0f / max(dt, (uint32_t)1);      // km/h por segundo
  g_velAntes = v;
  static float acel = 0;
  acel = acel * 0.8f + a * 0.2f;                                 // suavizada: el sensor de velocidad brinca
  int m = datos.marcha;
  if (m < 1 || m > NUM_MARCHAS || v < 15 || datos.rpm < 2000) { g_patinaDesde = 0; return; }
  float esperado = P.ratioMarcha[m - 1];
  float d = (datos.rpm / v - esperado) / esperado;               // > 0 = más RPM de las que tocan
  if (fabs(acel) < 0.5f) {
    // Velocidad constante: aprende lo normal en esta marcha
    uint8_t i = m - 1;
    if (g_ia.embN[i] < 50000) {
      g_ia.embN[i]++;
      float delta = d - g_ia.embProm[i];
      g_ia.embProm[i] += delta / g_ia.embN[i];
      g_ia.embM2[i] += delta * (d - g_ia.embProm[i]);
      g_iaSucia = true;
    }
    g_patinaDesde = 0;
    return;
  }
  if (m < 3 || acel < 1.5f || datos.rpm < 4500) { g_patinaDesde = 0; return; }
  g_ia.kmEval += v * dt / 3600000.0f;
  uint8_t i = m - 1;
  if (g_ia.embN[i] < 300) return;                                // todavía no conoce esta marcha (~30 s a velocidad constante)
  float sd = sqrtf(g_ia.embM2[i] / (g_ia.embN[i] - 1));
  bool raro = d - g_ia.embProm[i] > max(0.04f, 3 * sd);
  if (!raro) { g_patinaDesde = 0; return; }
  if (!g_patinaDesde) g_patinaDesde = millis();
  else if (millis() - g_patinaDesde > 1500) {
    g_patinaDesde = 0;
    if (g_ia.patinadas < 60000) g_ia.patinadas++;
    g_iaSucia = true;
    Serial.printf("IA: el embrague patinó en %da (%.0f%% de más)\n", m, (d - g_ia.embProm[i]) * 100);
    if (g_ia.patinadas == 3 || g_ia.patinadas == 20)
      guardianError(ERR_EMBRAGUE, "El embrague está patinando al acelerar fuerte (" + String(g_ia.patinadas) + " veces): ajusta el juego del chicote; si sigue, revisa los discos.");
  }
  iaGuardar(false);
}

/** Puntos del embrague para "salud" (100 = bien). */
int iaEmbraguePuntos(String& consejo) {
  uint16_t n = 0;
  for (uint8_t i = 2; i < NUM_MARCHAS; i++) if (g_ia.embN[i] >= 300) n++;
  if (!n) { consejo = "Aprendiendo: rueda unos minutos a velocidad constante en 3a, 4a y 5a."; return 100; }
  if (g_ia.patinadas >= 20) { consejo = "Patina seguido al acelerar: revisa los discos del embrague."; return 30; }
  if (g_ia.patinadas >= 3) { consejo = "Patinó " + String(g_ia.patinadas) + " veces: ajusta el juego del chicote (2-3 mm)."; return 60; }
  consejo = "Bien.";
  return 100;
}

//  ia                 lo que lleva aprendido (JSON)
//  ia embrague ok     ya lo revisaste/ajustaste: vuelve a contar desde cero
void iaComando(const String& low, Print& out) {
  if (palabra(low, 1) == "embrague" && palabra(low, 2) == "ok") { g_ia.patinadas = 0; g_ia.kmEval = 0; g_iaSucia = true; iaGuardar(true); }
  out.printf("{\"ia\":{\"pat\":%u,\"kme\":%.1f,\"acEf\":%.0f,\"acKm\":%.0f,\"n\":[", g_ia.patinadas, g_ia.kmEval, g_ia.aceiteEf,
             mantKmDesde(1));
  for (uint8_t i = 0; i < NUM_MARCHAS; i++) out.printf("%s%lu", i ? "," : "", (unsigned long)g_ia.embN[i]);
  out.println("]}}");
}

/** Fracción del intervalo de aceite ya gastada según los km efectivos. */
float iaAceiteFraccion() { return P.mant[1].intKm ? min(g_ia.aceiteEf / P.mant[1].intKm, 1.5f) : 0.0f; }

// ================================================================
// 22) ALERTAS (fila 4 de la pantalla principal)
// ================================================================
// Devuelve true si hay una alerta. El texto va sin ícono (para mandarlo
// también al teléfono) y el ícono que le toca se regresa en 'icono'.
bool construirAlerta(char* txt, size_t n, Icono& icono) {
  uint32_t ms = millis();
  float v = isnan(datos.vel) ? 0 : datos.vel;
  icono = ICO_ALERTA;

  if (g_llaveCerrada) { snprintf(txt, n, "ACERCA TU TELEFONO"); return true; }
  if (g_paroLlavero) { snprintf(txt, n, "PARO (LLAVERO)"); return true; }
  if (P.corteActivo || g_corteCaida) { snprintf(txt, n, "MOTOR BLOQUEADO"); return true; }
  if (g_caida) { snprintf(txt, n, "CAIDA DETECTADA"); return true; }
  if (datos.dirOlvidada) { snprintf(txt, n, "DIRECCIONAL PRENDIDA"); return true; }
  if (datos.vibraAlerta) { snprintf(txt, n, "VIBRACION RARA"); return true; }
  if (g_iphone.llamada) {
    char de[24];
    aAscii(g_iphone.llamadaDe, de, sizeof de);
    icono = ICO_BT;
    snprintf(txt, n, "Tel %s", de[0] ? de : "entrante");
    return true;
  }
  if (ms < g_notifHasta) { icono = ICO_BT; snprintf(txt, n, "%s", g_notif); return true; }
  if (datos.gasPct >= 0 && datos.gasPct <= GAS_CRITICA_PCT) {
    registrarEvento(EVT_GAS_CRITICA, datos.gasPct);
    snprintf(txt, n, "GASOLINA CRITICA"); return true;
  }
  if (!isnan(datos.tempC) && datos.tempC > TEMP_MAX_C) {
    registrarEvento(EVT_TEMP_ALTA, datos.tempC);
    snprintf(txt, n, "MOTOR CALIENTE"); return true;
  }
  if (g_estadoCarga == 2) { snprintf(txt, n, "NO CARGA ALTERNAD"); return true; }
  if (g_estadoCarga == 3) { snprintf(txt, n, "SOBRECARGA REGUL"); return true; }
  if (!isnan(datos.vMoto) && datos.vMoto < BAT_BAJA_V && !g_motorEnc && datos.ignicion) {
    registrarEvento(EVT_BAT_BAJA, datos.vMoto);
    snprintf(txt, n, "BATERIA BAJA"); return true;
  }
  // Alertas predictivas
  if (!isnan(datos.tempC) && datos.tempC + tempPendiente() * 2 > TEMP_MAX_C && tempPendiente() > 1) {
    snprintf(txt, n, "TEMP SUBIENDO"); return true;
  }
  float aut = autonomiaKm();
  if (!isnan(aut) && aut < AUTONOMIA_AVISO_KM && datos.gasPct > GAS_CRITICA_PCT) {
    icono = ICO_GAS; snprintf(txt, n, "Gas p/ ~%dkm", (int)aut); return true;
  }
  if (g_arranqueDebil) { snprintf(txt, n, "Bat debil arranque"); return true; }
  if (g_alertaDescMoto) { snprintf(txt, n, "Bat moto se descarga"); return true; }
  if (g_alertaDescLipo) { snprintf(txt, n, "Li-ion retiene poco"); return true; }
  int dias = diasHastaBateriaDebil();
  if (dias >= 0 && dias < 30) { snprintf(txt, n, "Bat moto ~%dd vida", dias); return true; }
  int mv = mantPrimeroVencido();
  if (mv >= 0 && v < 5) { icono = ICO_LLAVE; snprintf(txt, n, "Toca: %s", P.mant[mv].nombre); return true; }
  if (ralentiFuera() && v < 1) { snprintf(txt, n, "Ralenti %d rpm", (int)g_ralenti); return true; }
  return false;
}

void construirFila3(char* b, size_t n) {
  char t[32];
  Icono ic;
  if (construirAlerta(t, sizeof t, ic)) {
    if (ic == ICO_BT) snprintf(b, n, "%c%s", ico(ic), t);
    else snprintf(b, n, "%c %s", ico(ic), t);
    return;
  }

  // Ruta frecuente al inicio del viaje
  if (g_viaje.activo && g_viaje.tieneInicioGps && millis() - g_inicioViajeMs < 90000) {
    int r = rutaBuscarDesde(g_viaje.latI, g_viaje.lonI);
    if (r >= 0) { snprintf(b, n, "Ruta ~%dmin %.1fL", (int)P.rutas[r].minProm, P.rutas[r].litProm); return; }
  }

  // Normal: autonomía + estado GPS/BT + hora
  float aut = autonomiaKm();
  char a[8];
  if (!isnan(aut)) snprintf(a, sizeof a, "%3dkm", (int)aut); else strcpy(a, "---km");
  DateTime t2 = ahora();
  snprintf(b, n, "~%s %c%c    %02d:%02d", a,
           datos.gpsFix ? ico(ICO_GPS) : ' ',
           g_bleConectado ? ico(ICO_BT) : ' ',
           t2.hour(), t2.minute());
}

// ================================================================
// 23) VISTAS DE LA PANTALLA
// ================================================================
void vistaPrincipal() {
  char b[48];
  char vel[12];
  if (!isnan(datos.vel)) snprintf(vel, sizeof vel, "%3dkm/h", (int)(datos.vel + 0.5f));
  else strcpy(vel, "---km/h");
  char m = datos.marcha < 0 ? '-' : datos.marcha == 0 ? 'N' : (char)('0' + datos.marcha);
  snprintf(b, sizeof b, "%s %s MARCHA %c", vel, g_modoDemo ? "DEM" : (P.perfil ? "SPT" : "ECO"), m);
  escribirFila(0, b);

  char rp[12];
  if (datos.rpm >= 0) snprintf(rp, sizeof rp, "%5d", constrain(datos.rpm, 0, 99999)); else strcpy(rp, "-----");
  int lleno = datos.rpm <= 0 ? 0 : constrain(datos.rpm * 9 / RPM_MAX_BARRA, 0, 9);
  char barra[10];
  for (int i = 0; i < 9; i++) barra[i] = i < lleno ? (char)0xFF : '.';
  barra[9] = '\0';
  snprintf(b, sizeof b, "RPM%s [%s]", rp, barra);
  escribirFila(1, b);

  char v[16], g[16], t[16];
  if (!isnan(datos.vMoto)) snprintf(v, sizeof v, "%4.1fV", datos.vMoto); else strcpy(v, "--.-V");
  if (datos.gasPct >= 0) snprintf(g, sizeof g, "%3d%%", datos.gasPct); else strcpy(g, " --%");
  if (!isnan(datos.tempC)) snprintf(t, sizeof t, "%3dC", (int)datos.tempC); else strcpy(t, " --C");
  snprintf(b, sizeof b, "%c%s %c%s %c%s", ico(ICO_BAT), v, ico(ICO_GAS), g, ico(ICO_TEMP), t);
  escribirFila(2, b);

  construirFila3(b, sizeof b);
  escribirFila(3, b);
}

void vistaViaje() {
  char b[48];
  DateTime t = ahora();
  bool act = g_viaje.activo;
  snprintf(b, sizeof b, "VIAJE %s %02d/%02d", act ? "EN CURSO" : "HOY     ", t.day(), t.month());
  escribirFila(0, b);

  float km = act ? g_viaje.km : P.hoy.km;
  uint32_t seg = act ? g_viaje.msMov / 1000 : P.hoy.segMov;
  snprintf(b, sizeof b, "Dist%6.1fkm  %02lu:%02luh", km, (unsigned long)(seg / 3600), (unsigned long)((seg / 60) % 60));
  escribirFila(1, b);

  float lit = act ? viajeLitros() : P.hoy.litros;
  float vmax = act ? g_viaje.velMax : P.hoy.velMax;
  char c[8];
  if (lit > 0.05f) snprintf(c, sizeof c, "%4.1f", km / lit); else strcpy(c, " -.-");
  snprintf(b, sizeof b, "%skm/l  Vmax%4d", c, (int)vmax);
  escribirFila(2, b);

  float aut = autonomiaKm();
  if (act && g_viaje.msParado > 0) {
    uint32_t sp = g_viaje.msParado / 60000;
    snprintf(b, sizeof b, "Parado %lumin ~%dkm", (unsigned long)sp, isnan(aut) ? 0 : (int)aut);
  } else if (!isnan(aut)) snprintf(b, sizeof b, "Autonomia ~%dkm", (int)aut);
  else snprintf(b, sizeof b, "Autonomia ---km");
  escribirFila(3, b);
}

void columnaKmpl(char* out, size_t n, const Resumen& r) {
  if (r.litros > 0.05f) snprintf(out, n, "%5.1f", r.km / r.litros); else snprintf(out, n, "  -.-");
}

void vistaComparar() {
  char b[48];
  snprintf(b, sizeof b, "COMPAR  HOY AYER PRM");
  escribirFila(0, b);
  snprintf(b, sizeof b, "km   %5.1f%5.1f%5.1f", P.hoy.km, P.ayer.km, P.prom.km);
  escribirFila(1, b);
  char c1[8], c2[8], c3[8];
  columnaKmpl(c1, sizeof c1, P.hoy); columnaKmpl(c2, sizeof c2, P.ayer); columnaKmpl(c3, sizeof c3, P.prom);
  snprintf(b, sizeof b, "km/l %s%s%s", c1, c2, c3);
  escribirFila(2, b);
  snprintf(b, sizeof b, "Vmax %5d%5d%5d", (int)P.hoy.velMax, (int)P.ayer.velMax, (int)P.prom.velMax);
  escribirFila(3, b);
}

void vistaMant() {
  char b[48];
  snprintf(b, sizeof b, "MANTENIMIENTO   %d/%d", g_selMant + 1, NUM_MANT);
  escribirFila(0, b);
  uint8_t ini = (g_selMant >= 2) ? min((int)g_selMant - 1, NUM_MANT - 3) : 0;
  bool verDias = (millis() / 2000) % 2;
  for (uint8_t f = 0; f < 3; f++) {
    uint8_t i = ini + f;
    if (i >= NUM_MANT) { b[0] = '\0'; escribirFila(f + 1, b); continue; }
    char sel = (i == g_selMant) ? '>' : ' ';
    char flag = mantVencido(i) ? '!' : ' ';
    int d = mantDiasDesde(i);
    if (verDias && d >= 0)
      snprintf(b, sizeof b, "%c%-8s%4dd/%3dd%c", sel, P.mant[i].nombre, d, P.mant[i].intDias, flag);
    else
      snprintf(b, sizeof b, "%c%-8s%4d/%4d%c", sel, P.mant[i].nombre, (int)mantKmDesde(i), P.mant[i].intKm, flag);
    escribirFila(f + 1, b);
  }
}

void vistaBaterias() {
  char b[48];
  float m = reposoTendencia();
  const char* tend = reposoCuantos() < 3 ? "" : (m < -0.02f ? " BAJANDO" : " ESTABLE");
  snprintf(b, sizeof b, "BATERIAS%s", tend);
  escribirFila(0, b);
  if (!isnan(datos.vMoto)) snprintf(b, sizeof b, "Moto %5.2fV %s", datos.vMoto, estadoBateriaMoto());
  else snprintf(b, sizeof b, "Moto  --.--V");
  escribirFila(1, b);
  if (!isnan(datos.vLipo)) snprintf(b, sizeof b, "Li-ion %4.2fV %3d%%", datos.vLipo, porcentajeLipo(datos.vLipo));
  else snprintf(b, sizeof b, "Li-ion -.--V");
  escribirFila(2, b);
  int dias = diasHastaBateriaDebil();
  if (dias >= 0) snprintf(b, sizeof b, "Cambio aprox ~%dd", dias);
  else if (reposoCuantos() > 0) snprintf(b, sizeof b, "Reposo %5.2fV (%dd)", reposoUltimo(), reposoCuantos());
  else snprintf(b, sizeof b, "Reposo: sin datos");
  escribirFila(3, b);
}

const char* okTxt(bool ok) { return ok ? "OK" : "--"; }

void vistaDiag() {
  char b[48];
  snprintf(b, sizeof b, "DIAGNOSTICO     %d/3", g_pagDiag + 1);
  escribirFila(0, b);
  if (g_pagDiag == 0) {
    snprintf(b, sizeof b, "RTC %s    IMU %s", okTxt(g_rtcOk), okTxt(g_imuOk)); escribirFila(1, b);
    snprintf(b, sizeof b, "GPS %s    SD  %s", okTxt(gpsFuncionando() || g_modoDemo), okTxt(g_sdOk)); escribirFila(2, b);
    snprintf(b, sizeof b, "Temp %s   Gas %s", okTxt(g_tempOk || g_modoDemo), okTxt(datos.gasPct >= 0)); escribirFila(3, b);
  } else if (g_pagDiag == 1) {
    bool bOk = !isnan(datos.vMoto) && datos.vMoto > 9 && datos.vMoto < 16;
    bool lOk = !isnan(datos.vLipo) && datos.vLipo > 3.0f && datos.vLipo < 4.35f;
    snprintf(b, sizeof b, "Bat moto %5.2fV %s", isnan(datos.vMoto) ? 0 : datos.vMoto, okTxt(bOk)); escribirFila(1, b);
    snprintf(b, sizeof b, "Li-ion   %5.2fV %s", isnan(datos.vLipo) ? 0 : datos.vLipo, okTxt(lOk)); escribirFila(2, b);
    snprintf(b, sizeof b, "LCD %s  Luz %3d%%", okTxt(g_lcdOk), datos.luz < 0 ? 0 : datos.luz); escribirFila(3, b);
  } else {
    if (g_ralentiMedido)
      snprintf(b, sizeof b, "Ralenti %4drpm %s", (int)g_ralenti, ralentiFuera() ? "AJ" : "OK");
    else snprintf(b, sizeof b, "Ralenti: midiendo");
    escribirFila(1, b);
    snprintf(b, sizeof b, "Arranques %8lu", (unsigned long)P.arranques); escribirFila(2, b);
    snprintf(b, sizeof b, "Odometro %7.0fkm", P.odometro); escribirFila(3, b);
  }
}

void vistaPista() {
  char b[48];
  const char* est = !g_pistaActiva ? "APAGADO" : g_pistaCorriendo ? "CORRIENDO" : (g_pistaT0 == 1 ? "LISTO" : "PARA EN 0");
  snprintf(b, sizeof b, "PISTA %s", est);
  escribirFila(0, b);
  float t = g_pistaCorriendo ? (millis() - g_pistaT0) / 1000.0f : g_pistaUltimo;
  snprintf(b, sizeof b, "0-%d %5.2fs Mj%5.2f", (int)PISTA_OBJETIVO_KMH, t, P.pistaMejor);
  escribirFila(1, b);
  snprintf(b, sizeof b, "Vmax%4d RPMmx%5d", (int)g_pistaVmax, g_pistaRpmMax);
  escribirFila(2, b);
  snprintf(b, sizeof b, "Gmax %4.2f %s", g_pistaGmax, g_pistaActiva ? "OK=salir" : "OK=activar");
  escribirFila(3, b);
}

const uint8_t NUM_AJUSTES = 6;

void textoAjuste(uint8_t i, char* out, size_t n) {
  switch (i) {
    case 0: snprintf(out, n, "Perfil     %s", P.perfil ? "SPORT" : "ECO"); break;
    case 1: snprintf(out, n, "Velocidad  %s", P.fuenteVel == 0 ? "AUTO" : P.fuenteVel == 1 ? "HALL" : "GPS"); break;
    case 2: snprintf(out, n, "Auto brillo %s", P.autoBrillo ? "SI" : "NO"); break;
    case 3: snprintf(out, n, "WiFi       %s", P.wifiOn ? "SI" : "NO"); break;
    case 4: snprintf(out, n, "Corte motor %s", P.corteActivo ? "SI" : "NO"); break;
    case 5: snprintf(out, n, "Modo demo  %s", g_modoDemo ? "SI" : "NO"); break;
  }
}

void vistaAjustes() {
  char b[48], t[32];
  snprintf(b, sizeof b, "AJUSTES  OKlargo=cam");
  escribirFila(0, b);
  uint8_t ini = (g_selAjuste >= 2) ? min((int)g_selAjuste - 1, NUM_AJUSTES - 3) : 0;
  for (uint8_t f = 0; f < 3; f++) {
    uint8_t i = ini + f;
    textoAjuste(i, t, sizeof t);
    snprintf(b, sizeof b, "%c%s", i == g_selAjuste ? '>' : ' ', t);
    escribirFila(f + 1, b);
  }
}

// escribirFila rellena el texto con espacios: necesita una copia escribible
void filaTexto(uint8_t r, const char* txt) {
  char b[LCD_COLS + 4];
  strncpy(b, txt, LCD_COLS);
  b[LCD_COLS] = '\0';
  escribirFila(r, b);
}

// Pantalla del iPhone: canción que suena y controles
void vistaIphone() {
  char b[48], t[64];
  if (!g_iphone.conectado) {
    filaTexto(0, "IPHONE  sin conexion");
    filaTexto(1, "iPhone > Ajustes >");
    filaTexto(2, "Bluetooth > FT150TS");
    filaTexto(3, "> Vincular");
    return;
  }
  float el = g_iphone.transcurrido + (g_iphone.sonando ? (millis() - g_iphone.msInfo) / 1000.0f * g_iphone.velocidad : 0);
  if (g_iphone.duracion > 0 && el > g_iphone.duracion) el = g_iphone.duracion;
  int e = (int)el, d = (int)g_iphone.duracion;
  if (d > 0) snprintf(b, sizeof b, "%s %d:%02d/%d:%02d", g_iphone.sonando ? ">" : "||", e / 60, e % 60, d / 60, d % 60);
  else snprintf(b, sizeof b, "%s IPHONE", g_iphone.sonando ? ">" : "||");
  escribirFila(0, b);
  aAscii(g_iphone.titulo[0] ? g_iphone.titulo : "Sin musica", t, sizeof t);
  // títulos largos: se recorren poco a poco
  size_t largo = strlen(t);
  if (largo > LCD_COLS) {
    size_t paso = (millis() / 700) % (largo - LCD_COLS + 4);
    if (paso > largo - LCD_COLS) paso = largo - LCD_COLS;
    memmove(t, t + paso, largo - paso + 1);
  }
  t[LCD_COLS] = '\0';
  escribirFila(1, t);
  aAscii(g_iphone.artista, t, sizeof t);
  t[LCD_COLS] = '\0';
  escribirFila(2, t);
  filaTexto(3, "OK=play  Largo=sig");
}

void pantallaMostrar() {
  switch (g_vista) {
    case V_IPHONE:   vistaIphone(); break;
    case V_VIAJE:    vistaViaje(); break;
    case V_COMPARAR: vistaComparar(); break;
    case V_MANT:     vistaMant(); break;
    case V_BATERIAS: vistaBaterias(); break;
    case V_DIAG:     vistaDiag(); break;
    case V_PISTA:    vistaPista(); break;
    case V_AJUSTES:  vistaAjustes(); break;
    default:         vistaPrincipal(); break;
  }
  if (millis() < g_avisoHasta) {
    char b[48];
    snprintf(b, sizeof b, ">> %s", g_aviso);
    escribirFila(3, b);
  }
}

// Diagnóstico al encender: muestra qué sensores respondieron
void diagnosticoInicial() {
  char b[48];
  uint8_t fallas = 0;
  bool gas = porcentajeGas() >= 0;
  float vm = voltajeMoto();
  bool bat = !isnan(vm) && vm > 9 && vm < 16;
  if (!g_rtcOk) fallas++;
  if (!g_imuOk) fallas++;
  if (!g_sdOk) fallas++;
  if (!g_tempOk) fallas++;
  if (!gas) fallas++;
  if (!bat) fallas++;
  lcd.clear();
  snprintf(b, sizeof b, "REVISION %s", fallas ? "CON AVISOS" : "OK");
  escribirFila(0, b);
  snprintf(b, sizeof b, "RTC %s IMU %s SD %s", okTxt(g_rtcOk), okTxt(g_imuOk), okTxt(g_sdOk)); escribirFila(1, b);
  snprintf(b, sizeof b, "TMP %s GAS %s BAT %s", okTxt(g_tempOk), okTxt(gas), okTxt(bat)); escribirFila(2, b);
  snprintf(b, sizeof b, "GPS: buscando senal"); escribirFila(3, b);
  Serial.printf("Diagnostico: RTC=%d IMU=%d SD=%d TEMP=%d GAS=%d BAT=%d LCD=%d\n",
                g_rtcOk, g_imuOk, g_sdOk, g_tempOk, gas, bat, g_lcdOk);
  delay(fallas ? 3000 : 1500);
  lcd.clear();
  limpiarCache();
}

// ================================================================
// 24) MENÚ CON 3 BOTONES
// ================================================================
void accionAjuste(uint8_t i) {
  TextoPrint tp;
  switch (i) {
    case 0: P.perfil = !P.perfil; shiftInit(); aviso(P.perfil ? "Perfil SPORT" : "Perfil ECO"); break;
    case 1: P.fuenteVel = (P.fuenteVel + 1) % 3; aviso("Fuente cambiada"); break;
    case 2: P.autoBrillo = !P.autoBrillo; aviso("Brillo cambiado"); break;
    case 3: P.wifiOn = !P.wifiOn; aviso(P.wifiOn ? "WiFi al reiniciar" : "WiFi apagado");
#if USAR_WIFI
      if (!P.wifiOn) wifiSoltar();
#endif
      break;
    case 4: corteCambiar(!P.corteActivo, tp); aviso(P.corteActivo ? "Motor bloqueado" : "Motor libre"); break;
    case 5: if (!g_modoDemo && g_nvsSucio) nvsGuardar();   // antes de entrar al demo: no perder los km sin guardar
      g_modoDemo = !g_modoDemo; if (!g_modoDemo) { nvsCargar(); memset(&g_viaje, 0, sizeof(g_viaje)); }
      aviso(g_modoDemo ? "Demo activado" : "Demo apagado"); break;
  }
  nvsGuardar();
}

void manejarBotones() {
  Evento e = botonesLeer();
  if (e == EV_NINGUNO) return;
  extern bool llaveBoton(uint8_t ev);
  if (llaveBoton((uint8_t)e)) return;      // esperando tu teléfono: los botones escriben el código
  g_ultActividad = millis();
  float v = isnan(datos.vel) ? 0 : datos.vel;
  bool moviendo = v > VEL_BLOQUEO_MENU && !g_modoDemo;

  // Llamada del iPhone sonando: OK contesta, OK largo cuelga (en cualquier pantalla)
  if (g_iphone.llamada && (e == EV_OK || e == EV_OK_LARGO)) {
    if (iosLlamada(e == EV_OK ? 0 : 1)) aviso(e == EV_OK ? "Contestando" : "Colgando");
    return;
  }
  // Pantalla IPHONE: música aunque vayas en movimiento
  if (g_vista == V_IPHONE && (e == EV_OK || e == EV_OK_LARGO)) {
    if (!iosMusica(e == EV_OK ? 2 : 3)) aviso("iPhone no conectado");
    return;
  }

  if (e == EV_ARRIBA) { pantallaIrA((Vista)((g_vista + V_TOTAL - 1) % V_TOTAL)); return; }
  if (e == EV_ABAJO)  { pantallaIrA((Vista)((g_vista + 1) % V_TOTAL)); return; }

  if (e == EV_OK) {
    switch (g_vista) {
      case V_MANT:    g_selMant = (g_selMant + 1) % NUM_MANT; break;
      case V_AJUSTES: g_selAjuste = (g_selAjuste + 1) % NUM_AJUSTES; break;
      case V_DIAG:    g_pagDiag = (g_pagDiag + 1) % 3; break;
      case V_PISTA:   g_pistaActiva = !g_pistaActiva; if (g_pistaActiva) pistaReset(); break;
      default: break;
    }
    limpiarCache();
    return;
  }

  // OK largo
  if (moviendo && g_vista != V_PISTA) { aviso("Detente primero"); return; }
  switch (g_vista) {
    case V_MANT:
      mantRegistrar(g_selMant);
      aviso("Servicio registrado");
      break;
    case V_AJUSTES:
      accionAjuste(g_selAjuste);
      break;
    case V_PISTA:
      pistaReset();
      aviso("Pista reiniciada");
      break;
    case V_PRINCIPAL:
      if (g_caida || g_corteCaida) { g_caida = false; g_corteCaida = false; releAplicar(); aviso("Alerta borrada"); }
      g_arranqueDebil = false; g_alertaDescMoto = false; g_alertaDescLipo = false;
      break;
    default:
      pantallaIrA(V_PRINCIPAL);
      break;
  }
  limpiarCache();
}

// ================================================================
// 25) MODO DEMO (datos simulados)
// ================================================================
void demoGenerar() {
  float t = millis() / 1000.0f;
  float v = 45 + 40 * sin(t / 6.0f);
  if (v < 0) v = 0;
  int m;
  if (v < 3) m = 0; else if (v < 15) m = 1; else if (v < 30) m = 2; else if (v < 50) m = 3; else if (v < 70) m = 4; else m = 5;
  int rpm = (m == 0) ? 1450 + (int)(40 * sin(t * 3)) : (int)(v * P.ratioMarcha[m - 1] * (1 + 0.03f * sin(t * 2)));

  datos.vel = v; datos.velHall = v; datos.velGps = v;
  datos.rpm = rpm;
  datos.neutral = (m == 0);
  datos.marcha = calcularMarcha(v, rpm, datos.neutral);
  float fase = fmod(t, 20.0f);
  datos.vMoto = (fase < 0.5f) ? 10.9f : 13.9f + 0.2f * sin(t / 4.0f);
  datos.vLipo = 3.9f + 0.1f * sin(t / 30.0f);
  datos.gasPct = 100 - ((int)(t * 2)) % 100;
  datos.gasMv = NAN;
  datos.tempC = 70 + 25 * (1 - exp(-t / 30.0f));
  datos.gpsFix = true;
  datos.lat = 21.5042 + 0.001 * sin(t / 50.0f);
  datos.lon = -104.8946 + 0.001 * cos(t / 50.0f);
  datos.sats = 9;
  datos.ignicion = true;
  datos.incl = 3 + 2 * sin(t);
  datos.aFwd = 0.1f * cos(t / 6.0f);
  datos.freno = cos(t / 6.0f) < -0.7f;                 // frena cuando la velocidad va bajando
  datos.direccional = fmod(t, 40.0f) < 5.0f;           // una vuelta cada 40 s
  datos.dirOlvidada = false;
  if (millis() < g_simCaidaHasta) { datos.incl = 80; datos.vel = 0; }
  if (millis() < g_simFrenadaHasta) { datos.aFwd = -0.7f; datos.vel = max(datos.vel, 30.0f); }
  datos.luz = porcentajeLuz();
}

// ================================================================
// 26) LECTURA DE SENSORES REALES
// ================================================================
void actualizarDatosReales() {
  datos.vMoto = voltajeMoto();
  datos.vLipo = voltajeLipo();
  datos.gasMv = g_mvGas;
  datos.gasPct = porcentajeGas();
  int r = rpmInstantanea();
  g_rpmFilt = (r == 0) ? 0 : g_rpmFilt * 0.6f + r * 0.4f;
  datos.rpm = (int)g_rpmFilt;
  datos.velHall = velocidadHall();
  datos.vel = elegirVelocidad();
  datos.neutral = leerNeutral();
  datos.marcha = calcularMarcha(datos.vel, datos.rpm, datos.neutral);
  datos.ignicion = leerIgnicion();
}

// ================================================================
// 27) NOTIFICACIONES (Bluetooth o WiFi)
// ================================================================
// El LCD solo tiene letras sin acentos: "José" -> "Jose", emojis fuera.
void aAscii(const char* src, char* dst, size_t n) {
  // Latin-1 0xC0..0xFF  ->  letra sin acento
  static const char TABLA[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
  size_t j = 0;
  const uint8_t* s = (const uint8_t*)src;
  for (size_t i = 0; s[i] && j < n - 1; ) {
    uint8_t c = s[i];
    if (c < 0x80) { if (c >= 32 && c != '~') dst[j++] = (char)c; i++; continue; }
    uint8_t c2 = s[i + 1];   // si el texto se acaba aquí, c2 = 0
    if (c == 0xC3 && c2 >= 0x80 && c2 <= 0xBF) dst[j++] = TABLA[c2 - 0x80];
    else if (c == 0xC2 && c2 == 0xA1) dst[j++] = '!';
    else if (c == 0xC2 && c2 == 0xBF) dst[j++] = '?';
    // salta la letra completa (2, 3 o 4 bytes: acentos raros, símbolos, emojis) sin pasarse del final
    uint8_t largo = ((c & 0xE0) == 0xC0) ? 2 : ((c & 0xF0) == 0xE0) ? 3 : ((c & 0xF8) == 0xF0) ? 4 : 1;
    while (largo-- > 0 && s[i]) i++;
  }
  dst[j] = '\0';
}

void notifMostrar(const char* txt) {
  aAscii(txt, g_notif, sizeof(g_notif));
  g_notifHasta = millis() + NOTIF_MS;
}

// Corta un texto UTF-8 sin partir una letra a la mitad (para el JSON de la app)
void cortarUtf8(char* dst, size_t n, const char* src) {
  size_t len = strlen(src);
  if (len >= n) {
    len = n - 1;
    while (len > 0 && ((uint8_t)src[len] & 0xC0) == 0x80) len--;
  }
  memcpy(dst, src, len);
  dst[len] = '\0';
}

#if USAR_BLE
BLEServer* g_servidor = nullptr;
volatile uint16_t g_gattsIf = ESP_GATT_IF_NONE;   // para mandar datos a una sola conexión

// Se guarda el "gatts_if" del servidor (la librería no lo deja leer)
void capturarGattsIf(esp_gatts_cb_event_t e, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t* p) {
  if (e == ESP_GATTS_REG_EVT || e == ESP_GATTS_CONNECT_EVT) g_gattsIf = gatts_if;
}
BLECharacteristic* g_chTel = nullptr;
BLECharacteristic* g_chResp = nullptr;
// Cola de comandos recibidos por Bluetooth (se ejecutan en loop)
const uint8_t COLA_CMD = 6;
char g_cmdCola[COLA_CMD][100];
bool g_cmdCifrado[COLA_CMD];     // el comando llegó por un enlace cifrado (teléfono vinculado)
volatile uint8_t g_cmdIni = 0, g_cmdFin = 0;

// ---------- Seguridad Bluetooth (v1.4) ----------
// Cualquiera con una app BLE genérica podía conectarse y mandar "corte on confirmar". Ahora:
//  1) Los comandos delicados solo se aceptan por un enlace cifrado (teléfono vinculado).
//  2) Vincular un teléfono NUEVO solo se puede en una ventana: los primeros 2 min después de encender
//     la tarjeta, o 2 min después del comando "vincular" (mandado desde un teléfono ya vinculado o por USB).
//  3) A un teléfono ya vinculado se le cifra el enlace al conectarse.
// Por USB (Serial) todo sigue permitido: requiere tener la tarjeta en la mano.
uint32_t g_ventanaVincularHasta = 120000;
bool ventanaVincular() { return (int32_t)(g_ventanaVincularHasta - millis()) > 0; }

bool estaVinculado(const uint8_t* bda) {
  int n = esp_ble_get_bond_device_num();
  if (n <= 0) return false;
  esp_ble_bond_dev_t* lista = (esp_ble_bond_dev_t*)malloc(sizeof(esp_ble_bond_dev_t) * n);
  if (!lista) return false;
  esp_ble_get_bond_device_list(&n, lista);
  bool si = false;
  for (int i = 0; i < n; i++) if (memcmp(lista[i].bd_addr, bda, 6) == 0) si = true;
  free(lista);
  return si;
}
uint32_t g_ultTelRapida = 0, g_ultTelLenta = 0;
uint8_t g_turnoLenta = 0;
/** La app pidió el mensaje rápido en binario ("tel bin", app v3.11+): 18 bytes 10 veces por segundo en vez de un
 *  JSON de ~200 bytes 4 veces por segundo. Una app vieja no lo pide y sigue recibiendo JSON. */
volatile bool g_telBin = false;

ConexionBle g_conex[MAX_CONEX];

// La app de Android cuenta como conectada; el iPhone no (no recibe telemetría)
void recalcularConexiones() {
  bool app = false;
  for (uint8_t i = 0; i < MAX_CONEX; i++) if (g_conex[i].usada && !g_conex[i].esIphone) app = true;
  g_bleConectado = app;
  if (!app) g_telBin = false;      // la próxima app que se conecte dice qué formato quiere
}

/** ¿La conexión [connId] tiene el enlace cifrado (teléfono vinculado)? */
bool conexionCifrada(uint16_t connId) {
  for (uint8_t i = 0; i < MAX_CONEX; i++) if (g_conex[i].usada && g_conex[i].id == connId) return g_conex[i].cifrada;
  return false;
}

// ---------- Actualizar el firmware desde la app (OTA) ----------
// La app manda "ota inicio <bytes> <md5>" (solo enlace cifrado y la moto parada), el .bin en pedazos por BLE_OTA
// ([desde: 4 bytes][datos], escritura confirmada: el teléfono espera a que se grabe cada pedazo) y "ota fin".
// Update revisa el MD5 y que sea un firmware de ESP32 válido: si algo falla, sigue el firmware que ya corre.
// Necesita el esquema de particiones con dos copias: "16M Flash (3MB APP/9.9MB FATFS)".
class BleOtaCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c, esp_ble_gatts_cb_param_t* p) override {
    if (!g_otaActivo || g_otaError) return;
    if (!conexionCifrada(p->write.conn_id)) { g_otaError = true; return; }
    const uint8_t* d = c->getData();
    size_t n = c->getLength();
    if (!d || n < 5) return;
    uint32_t desde = d[0] | (d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
    if (desde != g_otaRecibido) { g_otaError = true; return; }   // se perdió o repitió un pedazo
    size_t k = n - 4;
    if (Update.write((uint8_t*)d + 4, k) != k) { g_otaError = true; return; }
    g_otaRecibido += k;
    g_otaUltimo = millis();
  }
};

void marcarApp(uint16_t connId) {
  for (uint8_t i = 0; i < MAX_CONEX; i++) if (g_conex[i].usada && g_conex[i].id == connId) g_conex[i].esApp = true;
}

void iosDesconectado();   // abajo, en la parte del iPhone

class BleServidorCb : public BLEServerCallbacks {
  void onConnect(BLEServer* s, esp_ble_gatts_cb_param_t* p) override {
    for (uint8_t i = 0; i < MAX_CONEX; i++) {
      if (g_conex[i].usada) continue;
      g_conex[i] = ConexionBle();
      g_conex[i].usada = true;
      g_conex[i].id = p->connect.conn_id;
      memcpy(g_conex[i].bda, p->connect.remote_bda, 6);
      g_conex[i].tipoDir = p->connect.ble_addr_type;
      g_conex[i].desde = millis();
      break;
    }
    // Teléfono ya vinculado: se cifra el enlace de una vez (así sus comandos delicados valen)
    if (estaVinculado(p->connect.remote_bda)) esp_ble_set_encryption(p->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
    recalcularConexiones();
    BLEDevice::startAdvertising();   // sigue visible para el otro teléfono
  }
  void onDisconnect(BLEServer* s, esp_ble_gatts_cb_param_t* p) override {
    for (uint8_t i = 0; i < MAX_CONEX; i++) {
      if (!g_conex[i].usada || g_conex[i].id != p->disconnect.conn_id) continue;
      if (g_conex[i].esIphone) iosDesconectado();
      g_conex[i].usada = false;
    }
    recalcularConexiones();
    BLEDevice::startAdvertising();
  }
};

class BleNotifCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c, esp_ble_gatts_cb_param_t* p) override {
    marcarApp(p->write.conn_id);
    String v = String(c->getValue().c_str());
    strncpy(g_notifBuf, v.c_str(), sizeof(g_notifBuf) - 1);
    g_notifBuf[sizeof(g_notifBuf) - 1] = '\0';
    g_notifNueva = true;
  }
};

// Los comandos se guardan aquí y se ejecutan en loop() (no dentro del
// hilo de Bluetooth, para no chocar con el resto del programa)
class BleCmdCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c, esp_ble_gatts_cb_param_t* p) override {
    marcarApp(p->write.conn_id);
    uint8_t sig = (g_cmdFin + 1) % COLA_CMD;
    if (sig == g_cmdIni) return;   // cola llena: se descarta
    String v = String(c->getValue().c_str());
    strncpy(g_cmdCola[g_cmdFin], v.c_str(), 99);
    g_cmdCola[g_cmdFin][99] = '\0';
    bool cif = false;
    for (uint8_t i = 0; i < MAX_CONEX; i++)
      if (g_conex[i].usada && g_conex[i].id == p->write.conn_id) cif = g_conex[i].cifrada;
    g_cmdCifrado[g_cmdFin] = cif;
    g_cmdFin = sig;
  }
};

// ================================================================
// 27b) IPHONE: notificaciones (ANCS), música (AMS) y hora (CTS)
// ================================================================
// Son servicios que iOS trae para accesorios (así reciben avisos los
// relojes que no son de Apple). No hay que instalar nada en el iPhone.
// Cómo se reconoce: la app de Android escribe un comando apenas se
// conecta; si una conexión no escribe nada en 3.5 s, se revisa si
// tiene el servicio ANCS/AMS (eso solo lo tiene un iPhone).
static const char* ANCS_SVC   = "7905F431-B5CE-4E99-A40F-4B1E122D00D0";
static const char* ANCS_AVISO = "9FBF120D-6301-42D9-8C58-25E699A21DBD";
static const char* ANCS_CTRL  = "69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9";
static const char* ANCS_DATOS = "22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB";
static const char* AMS_SVC    = "89D3502B-0F36-433A-8EF4-C502AD55F8DC";
static const char* AMS_CMD    = "9B3C81D8-57B1-4A8A-B8DF-0E56F7CA51C2";
static const char* AMS_ENT    = "2F7CABCE-808D-411F-9A0C-BB92BA96C102";

QueueHandle_t g_colaIos = nullptr;
BLEClient* g_iosCliente = nullptr;
BLERemoteCharacteristic* g_ancsCtrl = nullptr;
BLERemoteCharacteristic* g_amsCmd = nullptr;
volatile int8_t g_iosRevisar = -1;          // conexión que loop pide revisar
volatile bool g_iosAuthOk = false, g_iosAuthFallo = false;
volatile bool g_iosSeFue = false;           // el iPhone se desconectó
portMUX_TYPE g_iosMux = portMUX_INITIALIZER_UNLOCKED;

// Notificación lista (la arma la tarea del iPhone y la muestra loop)
volatile bool g_iosNotifNueva = false;
char g_iosLcd[48] = "";
char g_iosApp[24] = "", g_iosTitulo[48] = "", g_iosMensaje[104] = "";
uint8_t g_iosCategoria = 0;
volatile bool g_iosMusicaCambio = false, g_iosLlamadaCambio = false;

// Respuesta de ANCS en armado (puede llegar en varios pedazos)
uint8_t  g_dsBuf[420];
uint16_t g_dsLen = 0;
uint32_t g_dsUid = 0;
uint8_t  g_dsCat = 0;
bool     g_dsAcciones = false;

class SeguridadCb : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() override { return 123456; }
  void onPassKeyNotify(uint32_t) override {}
  // Vincular un teléfono nuevo solo dentro de la ventana (ver "Seguridad Bluetooth"); los ya vinculados
  // se reconectan cifrados sin pasar por aquí
  bool onConfirmPIN(uint32_t) override { return ventanaVincular(); }
  bool onSecurityRequest() override { return ventanaVincular(); }
  void onAuthenticationComplete(esp_ble_auth_cmpl_t r) override {
    if (r.success) g_iosAuthOk = true; else g_iosAuthFallo = true;
    // Un iPhone ya vinculado cifra el enlace él solo al reconectarse
    for (uint8_t i = 0; i < MAX_CONEX; i++)
      if (g_conex[i].usada && memcmp(g_conex[i].bda, r.bd_addr, 6) == 0) g_conex[i].cifrada = r.success;
  }
};

void iosEncolar(uint8_t origen, const uint8_t* d, size_t n) {
  if (!g_colaIos) return;
  PaqueteIos p;
  p.origen = origen;
  p.len = (uint8_t)min(n, sizeof(p.datos));
  memcpy(p.datos, d, p.len);
  xQueueSend(g_colaIos, &p, 0);   // si la cola está llena, se pierde (no bloquea el Bluetooth)
}

void cbAncsAviso(BLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { iosEncolar(1, d, n); }
void cbAncsDatos(BLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { iosEncolar(2, d, n); }
void cbAmsEnt(BLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { iosEncolar(3, d, n); }
void cbAmsCmd(BLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { iosEncolar(4, d, n); }

void iosDesconectado() {
  g_iosSeFue = true;
  portENTER_CRITICAL(&g_iosMux);
  g_iphone.conectado = false;
  g_iphone.ancs = g_iphone.ams = false;
  g_iphone.sonando = false;
  g_iphone.llamada = false;
  portEXIT_CRITICAL(&g_iosMux);
  g_iosMusicaCambio = true;
  g_iosLlamadaCambio = true;
}

// Nombre corto de la app que mandó la notificación
const char* nombreAppIos(const char* id) {
  struct Par { const char* id; const char* nombre; };
  static const Par APPS[] = {
    {"net.whatsapp.WhatsApp", "WhatsApp"}, {"net.whatsapp.WhatsAppSMB", "WhatsApp"},
    {"com.apple.MobileSMS", "Mensajes"}, {"com.apple.mobilephone", "Tel"},
    {"com.apple.facetime", "FaceTime"}, {"ph.telegra.Telegraph", "Telegram"},
    {"com.burbn.instagram", "Instagram"}, {"com.facebook.Messenger", "Messenger"},
    {"com.facebook.Facebook", "Facebook"}, {"com.google.Gmail", "Gmail"},
    {"com.apple.mobilemail", "Mail"}, {"com.atebits.Tweetie2", "X"},
    {"com.zhiliaoapp.musically", "TikTok"}, {"com.apple.reminders", "Recordat"},
    {"com.apple.mobilecal", "Calendario"}, {"com.ubercab.UberClient", "Uber"},
    {"com.google.Maps", "Maps"}, {"com.apple.Maps", "Mapas"},
  };
  for (const Par& a : APPS) if (strcmp(id, a.id) == 0) return a.nombre;
  const char* punto = strrchr(id, '.');   // com.empresa.App -> App
  return punto ? punto + 1 : id;
}

// Pide al iPhone el detalle de una notificación (app, título y mensaje)
void ancsPedirDetalle(uint32_t uid) {
  if (!g_ancsCtrl || !g_iosCliente || !g_iosCliente->isConnected()) return;
  uint8_t cmd[] = {
    0,                                                       // GetNotificationAttributes
    (uint8_t)uid, (uint8_t)(uid >> 8), (uint8_t)(uid >> 16), (uint8_t)(uid >> 24),
    0,                                                       // AppIdentifier
    1, 40, 0,                                                // Title (40 bytes)
    3, 100, 0,                                               // Message (100 bytes)
  };
  g_ancsCtrl->writeValue(cmd, sizeof cmd, true);
}

// Contestar (0) o colgar/rechazar (1) la llamada
void ancsAccion(uint32_t uid, uint8_t accion) {
  if (!g_ancsCtrl || !g_iosCliente || !g_iosCliente->isConnected()) return;
  uint8_t cmd[] = { 2, (uint8_t)uid, (uint8_t)(uid >> 8), (uint8_t)(uid >> 16), (uint8_t)(uid >> 24), accion };
  g_ancsCtrl->writeValue(cmd, sizeof cmd, true);
}

void ancsProcesarAviso(const uint8_t* d, uint8_t n) {
  if (n < 8) return;
  uint8_t evento = d[0], flags = d[1], cat = d[2];
  uint32_t uid = d[4] | (d[5] << 8) | ((uint32_t)d[6] << 16) | ((uint32_t)d[7] << 24);
  bool previa = flags & 0x04;     // ya estaba antes de conectar
  bool silenciosa = flags & 0x01;

  if (cat == 1) {                 // llamada entrante
    if (evento == 0 || evento == 1) {
      portENTER_CRITICAL(&g_iosMux);
      g_iphone.llamada = true;
      g_iphone.llamadaUid = uid;
      g_iphone.llamadaMs = millis();
      g_iphone.llamadaAcciones = (flags & 0x18) != 0;
      portEXIT_CRITICAL(&g_iosMux);
      g_iosLlamadaCambio = true;
    } else if (evento == 2 && uid == g_iphone.llamadaUid) {
      portENTER_CRITICAL(&g_iosMux);
      g_iphone.llamada = false;
      portEXIT_CRITICAL(&g_iosMux);
      g_iosLlamadaCambio = true;
      return;
    }
  }
  if (evento != 0) return;                        // solo las nuevas
  if ((previa || silenciosa) && cat != 1) return; // no repite las viejas al conectar
  g_dsLen = 0;
  g_dsUid = uid;
  g_dsCat = cat;
  g_dsAcciones = (flags & 0x18) != 0;
  ancsPedirDetalle(uid);
}

// Arma la respuesta: [0][uid x4] y luego (id, largo x2, texto) por cada dato
void ancsProcesarDatos(const uint8_t* d, uint8_t n) {
  if (g_dsLen + n > sizeof(g_dsBuf)) g_dsLen = 0;
  memcpy(g_dsBuf + g_dsLen, d, n);
  g_dsLen += n;
  if (g_dsLen < 5) return;
  if (g_dsBuf[0] != 0) { g_dsLen = 0; return; }

  char appId[48] = "", titulo[48] = "", mensaje[104] = "";
  uint16_t pos = 5;
  uint8_t listos = 0;
  while (listos < 3) {
    if (pos + 3 > g_dsLen) return;                // falta un pedazo: esperar
    uint8_t id = g_dsBuf[pos];
    uint16_t largo = g_dsBuf[pos + 1] | (g_dsBuf[pos + 2] << 8);
    if (pos + 3 + largo > g_dsLen) return;        // falta un pedazo
    char* dst = id == 0 ? appId : id == 1 ? titulo : mensaje;
    size_t cap = id == 0 ? sizeof appId : id == 1 ? sizeof titulo : sizeof mensaje;
    size_t k = min((size_t)largo, cap - 1);
    memcpy(dst, g_dsBuf + pos + 3, k);
    dst[k] = '\0';
    pos += 3 + largo;
    listos++;
  }
  g_dsLen = 0;

  // Texto listo
  const char* app = nombreAppIos(appId);
  char lcd[48];
  if (g_dsCat == 1) snprintf(lcd, sizeof lcd, "Llamada: %s", titulo);
  else if (titulo[0]) snprintf(lcd, sizeof lcd, "%s: %s", app, titulo);
  else snprintf(lcd, sizeof lcd, "%s: %s", app, mensaje);

  portENTER_CRITICAL(&g_iosMux);
  strncpy(g_iosLcd, lcd, sizeof(g_iosLcd) - 1); g_iosLcd[sizeof(g_iosLcd) - 1] = '\0';
  cortarUtf8(g_iosApp, sizeof g_iosApp, app);
  cortarUtf8(g_iosTitulo, sizeof g_iosTitulo, titulo);
  cortarUtf8(g_iosMensaje, sizeof g_iosMensaje, mensaje);
  g_iosCategoria = g_dsCat;
  if (g_dsCat == 1 && g_dsUid == g_iphone.llamadaUid) cortarUtf8(g_iphone.llamadaDe, sizeof g_iphone.llamadaDe, titulo);
  portEXIT_CRITICAL(&g_iosMux);
  g_iosNotifNueva = true;
  if (g_dsCat == 1) g_iosLlamadaCambio = true;
}

// AMS: [entidad][atributo][banderas][texto...]
void amsProcesar(const uint8_t* d, uint8_t n) {
  if (n < 3) return;
  uint8_t ent = d[0], atr = d[1];
  char v[64];
  size_t k = min((size_t)(n - 3), sizeof(v) - 1);
  memcpy(v, d + 3, k);
  v[k] = '\0';
  portENTER_CRITICAL(&g_iosMux);
  if (ent == 2) {                                 // canción
    if (atr == 0) cortarUtf8(g_iphone.artista, sizeof g_iphone.artista, v);
    else if (atr == 1) cortarUtf8(g_iphone.album, sizeof g_iphone.album, v);
    else if (atr == 2) cortarUtf8(g_iphone.titulo, sizeof g_iphone.titulo, v);
    else if (atr == 3) g_iphone.duracion = atof(v);
  } else if (ent == 0) {                          // reproductor
    if (atr == 0) cortarUtf8(g_iphone.app, sizeof g_iphone.app, v);
    else if (atr == 1) {                          // "estado,velocidad,transcurrido"
      int estado = atoi(v);
      const char* c1 = strchr(v, ',');
      const char* c2 = c1 ? strchr(c1 + 1, ',') : nullptr;
      g_iphone.sonando = estado == 1;
      g_iphone.velocidad = c1 ? atof(c1 + 1) : 0;
      g_iphone.transcurrido = c2 ? atof(c2 + 1) : 0;
      g_iphone.msInfo = millis();
    } else if (atr == 2) g_iphone.volumen = atof(v);
  }
  portEXIT_CRITICAL(&g_iosMux);
  g_iosMusicaCambio = true;
}

// Hora del iPhone (Current Time Service): año x2, mes, día, h, min, s
void iosAjustarHora(const uint8_t* d, size_t n) {
  if (n < 7 || !g_rtcOk) return;
  int y = d[0] | (d[1] << 8);
  if (y < 2024 || d[2] < 1 || d[2] > 12 || d[3] < 1) return;
  rtc.adjust(DateTime(y, d[2], d[3], d[4], d[5], d[6]));
  Serial.println(F("iPhone: reloj ajustado."));
}

void iosLimpiar() {
  g_ancsCtrl = nullptr;
  g_amsCmd = nullptr;
  if (g_iosCliente) {
    delete g_iosCliente;      // ya no hay conexión: se libera
    g_iosCliente = nullptr;
  }
}

// Revisa una conexión: si es un iPhone, se vincula y se suscribe
void iosRevisar(uint8_t i) {
  ConexionBle c = g_conex[i];
  if (!c.usada || c.esApp) return;
  if (g_iosCliente) return;                         // ya hay un iPhone
  BLEClient* cli = BLEDevice::createClient();
  if (!cli->connect(BLEAddress(c.bda), (esp_ble_addr_type_t)c.tipoDir, 5000)) { delete cli; return; }
  BLERemoteService* ancs = cli->getService(BLEUUID(ANCS_SVC));
  BLERemoteService* ams = cli->getService(BLEUUID(AMS_SVC));
  if (!ancs && !ams) {                              // no es un iPhone
    cli->disconnect();
    // Antes no se liberaba: cada teléfono o escáner que no era iPhone dejaba un cliente registrado en Bluedroid
    // (hay pocos lugares) y después ya no se podía revisar al iPhone hasta reiniciar la tarjeta.
    vTaskDelay(pdMS_TO_TICKS(300));                 // que termine la desconexión antes de borrarlo (igual que iosLimpiar)
    delete cli;
    return;
  }
  g_conex[i].esIphone = true;
  recalcularConexiones();
  g_iosCliente = cli;
  g_iosSeFue = false;
  Serial.println(F("iPhone conectado: vinculando..."));

  // Cifrado: la primera vez el iPhone pide "Vincular"; después se reconecta solo
  if (!g_conex[i].cifrada) {
    g_iosAuthOk = g_iosAuthFallo = false;
    esp_ble_set_encryption(c.bda, ESP_BLE_SEC_ENCRYPT);
    uint32_t t0 = millis();
    while (!g_iosAuthOk && !g_iosAuthFallo && !g_conex[i].cifrada && millis() - t0 < 25000 && cli->isConnected()) delay(50);
  }
  if (!cli->isConnected()) return;
  if (g_iosAuthFallo) Serial.println(F("iPhone: no se pudo vincular (se intenta igual)"));

  if (ancs) {
    BLERemoteCharacteristic* aviso = ancs->getCharacteristic(BLEUUID(ANCS_AVISO));
    BLERemoteCharacteristic* datos = ancs->getCharacteristic(BLEUUID(ANCS_DATOS));
    g_ancsCtrl = ancs->getCharacteristic(BLEUUID(ANCS_CTRL));
    if (datos) datos->registerForNotify(cbAncsDatos);   // primero los datos (lo pide Apple)
    if (aviso) aviso->registerForNotify(cbAncsAviso);
  }
  if (ams) {
    g_amsCmd = ams->getCharacteristic(BLEUUID(AMS_CMD));
    BLERemoteCharacteristic* ent = ams->getCharacteristic(BLEUUID(AMS_ENT));
    if (g_amsCmd && g_amsCmd->canNotify()) g_amsCmd->registerForNotify(cbAmsCmd);
    if (ent) {
      ent->registerForNotify(cbAmsEnt);
      uint8_t cancion[] = {2, 0, 1, 2, 3};     // canción: artista, álbum, título, duración
      ent->writeValue(cancion, sizeof cancion, true);
      uint8_t repro[] = {0, 0, 1, 2};          // reproductor: app, estado, volumen
      ent->writeValue(repro, sizeof repro, true);
    }
  }
  BLERemoteService* cts = cli->getService(BLEUUID((uint16_t)0x1805));
  if (cts) {
    BLERemoteCharacteristic* hora = cts->getCharacteristic(BLEUUID((uint16_t)0x2A2B));
    if (hora && hora->canRead()) {
      String v = hora->readValue();
      iosAjustarHora((const uint8_t*)v.c_str(), v.length());
    }
  }
  portENTER_CRITICAL(&g_iosMux);
  g_iphone.conectado = true;
  g_iphone.ancs = ancs != nullptr;
  g_iphone.ams = ams != nullptr;
  portEXIT_CRITICAL(&g_iosMux);
  g_iosMusicaCambio = true;
  Serial.println(F("iPhone listo: notificaciones y musica."));
}

// Todo lo del iPhone corre en su propia tarea: así la pantalla y los
// sensores no se traban mientras se vincula o se piden los datos.
void tareaIphone(void*) {
  PaqueteIos p;
  for (;;) {
    if (g_iosSeFue) { g_iosSeFue = false; vTaskDelay(pdMS_TO_TICKS(300)); iosLimpiar(); }
    int8_t r = g_iosRevisar;
    if (r >= 0) { iosRevisar(r); g_iosRevisar = -1; }
    if (xQueueReceive(g_colaIos, &p, pdMS_TO_TICKS(100)) != pdTRUE) continue;
    if (!g_iosCliente || !g_iosCliente->isConnected()) continue;
    switch (p.origen) {
      case 1: ancsProcesarAviso(p.datos, p.len); break;
      case 2: ancsProcesarDatos(p.datos, p.len); break;
      case 3: amsProcesar(p.datos, p.len); break;
      case 10:                                     // orden desde loop / app
        if (p.datos[0] == 1 && g_amsCmd) g_amsCmd->writeValue(&p.datos[1], 1, true);
        else if (p.datos[0] == 2 && g_iphone.llamada) ancsAccion(g_iphone.llamadaUid, p.datos[1]);
        break;
      default: break;
    }
  }
}

// Comandos de música del iPhone (AMS): 0 play, 1 pausa, 2 play/pausa,
// 3 siguiente, 4 anterior, 5 volumen+, 6 volumen-
bool iosMusica(uint8_t comando) {
  if (!g_iphone.conectado || !g_iphone.ams) return false;
  uint8_t d[2] = {1, comando};
  iosEncolar(10, d, 2);
  return true;
}

// Llamada: 0 contestar, 1 colgar/rechazar
bool iosLlamada(uint8_t accion) {
  if (!g_iphone.conectado || !g_iphone.llamada) return false;
  uint8_t d[2] = {2, accion};
  iosEncolar(10, d, 2);
  return true;
}

void iosOlvidar() {
  int n = esp_ble_get_bond_device_num();
  if (n <= 0) return;
  esp_ble_bond_dev_t* lista = (esp_ble_bond_dev_t*)malloc(sizeof(esp_ble_bond_dev_t) * n);
  if (!lista) return;
  esp_ble_get_bond_device_list(&n, lista);
  for (int i = 0; i < n; i++) esp_ble_remove_bond_device(lista[i].bd_addr);
  free(lista);
}

void bleBegin() {
  BLEDevice::init(BLE_NOMBRE);
  BLEDevice::setMTU(247);    // paquetes grandes para mandar el JSON completo

  // Vínculo con el iPhone: "Just Works" (sin PIN), guardado en la memoria
  BLEDevice::setSecurityCallbacks(new SeguridadCb());
  BLESecurity* seg = new BLESecurity();
  seg->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_BOND);
  seg->setCapability(ESP_IO_CAP_NONE);
  seg->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  seg->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);

  BLEDevice::setCustomGattsHandler(capturarGattsIf);
  g_servidor = BLEDevice::createServer();
  g_servidor->setCallbacks(new BleServidorCb());
  BLEService* svc = g_servidor->createService(BLEUUID(BLE_SERVICIO), 20);

  BLECharacteristic* chN = svc->createCharacteristic(BLE_NOTIF, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  chN->setCallbacks(new BleNotifCb());

  g_chTel = svc->createCharacteristic(BLE_TELEM, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  g_chTel->addDescriptor(new BLE2902());

  BLECharacteristic* chC = svc->createCharacteristic(BLE_CMD, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  chC->setCallbacks(new BleCmdCb());

  g_chResp = svc->createCharacteristic(BLE_RESP, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  g_chResp->addDescriptor(new BLE2902());

  // Firmware nuevo (OTA): Bluetooth solo deja escribir aquí con el enlace cifrado (teléfono vinculado)
  BLECharacteristic* chO = svc->createCharacteristic(BLE_OTA, BLECharacteristic::PROPERTY_WRITE);
  chO->setAccessPermissions(ESP_GATT_PERM_WRITE_ENCRYPTED);
  chO->setCallbacks(new BleOtaCb());

  svc->start();

  // Anuncio: el servicio de la app en el paquete principal; el nombre y la
  // "solicitud de ANCS" en la respuesta (así aparece en Ajustes > Bluetooth del iPhone)
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SERVICIO);
  adv->setScanResponse(true);
  BLEAdvertisementData resp;
  resp.setName(BLE_NOMBRE);
  static const uint8_t ANCS_LE[16] = {   // 7905F431-B5CE-4E99-A40F-4B1E122D00D0 al revés
    0xD0, 0x00, 0x2D, 0x12, 0x1E, 0x4B, 0x0F, 0xA4, 0x99, 0x4E, 0xCE, 0xB5, 0x31, 0xF4, 0x05, 0x79 };
  String solicitud;
  solicitud.concat((char)17);       // largo
  solicitud.concat((char)0x15);     // tipo: solicitud de servicio de 128 bits
  for (uint8_t i = 0; i < 16; i++) solicitud.concat((char)ANCS_LE[i]);
  resp.addData(solicitud);
  adv->setScanResponseData(resp);
  BLEDevice::startAdvertising();

  g_colaIos = xQueueCreate(20, sizeof(PaqueteIos));
  xTaskCreatePinnedToCore(tareaIphone, "iphone", 8192, nullptr, 1, nullptr, 0);
}
#endif

#if !USAR_BLE
bool iosMusica(uint8_t comando) { return false; }
void bleEvento(const char* json) {}
bool telefonoCerca() { return false; }
bool iosLlamada(uint8_t accion) { return false; }
void iosOlvidar() {}
#endif

void notifRevisar() {
  if (!g_notifNueva) return;
  g_notifNueva = false;
  notifMostrar(g_notifBuf);
}

// ================================================================
// 28) CONSOLA (Serial y página web usan los mismos comandos)
// ================================================================
void mostrarAyuda(Print& out) {
  out.println(F("=== Comandos ==="));
  out.println(F(" estado                  datos actuales"));
  out.println(F(" demo / real             modo demo o sensores reales"));
  out.println(F(" pantalla N              0..8 (principal, iphone .. ajustes)"));
  out.println(F(" perfil eco|sport"));
  out.println(F(" vel auto|hall|gps       fuente de velocidad"));
  out.println(F(" corte on confirmar      bloquear motor (parado)"));
  out.println(F(" corte off               desbloquear"));
  out.println(F(" cal gas vacio|lleno     guarda la lectura actual"));
  out.println(F(" cal bat 12.65           voltaje real del multimetro"));
  out.println(F(" cal imu                 con la moto derecha"));
  out.println(F(" cal marcha N            rodando en esa marcha"));
  out.println(F(" odo 12345               fija el odometro"));
  out.println(F(" mant                    lista mantenimientos"));
  out.println(F(" mant reset N            registra servicio N"));
  out.println(F(" mant set N km dias      cambia intervalos"));
  out.println(F(" hora 2026-10-02 14:30   ajusta el reloj"));
  out.println(F(" eventos                 ultimos eventos"));
  out.println(F(" notif texto             prueba una notificacion"));
  out.println(F(" mantjson                mantenimiento en JSON (app)"));
  out.println(F(" cfgjson                 ajustes e info de la tarjeta en JSON (app)"));
  out.println(F(" brillo auto|fijo        brillo del LCD y LEDs segun la luz"));
  out.println(F(" wifi on|off             pagina WiFi (on aplica al reiniciar)"));
  out.println(F(" reiniciar               reinicia la tarjeta"));
  out.println(F(" ios                     estado del iPhone"));
  out.println(F(" ios play|pausa|toggle|sig|ant|vol+|vol-   musica del iPhone"));
  out.println(F(" ios contestar|colgar    llamada entrante del iPhone"));
  out.println(F(" ios olvidar             borra el vinculo (volver a vincular)"));
  out.println(F(" vincular                abre 2 min para vincular un telefono nuevo"));
  out.println(F(" wifi clave              muestra la clave del WiFi de la tarjeta"));
  out.println(F(" sim caida|frenada       solo en demo"));
  out.println(F(" backup                  respaldo ahora (WiFi casa)"));
  out.println(F(" dormir                  prueba el modo ahorro"));
  out.println(F(" borrar todo confirmar   regresa a valores de fabrica"));
  out.println(F(" av                      funciones avanzadas (JSON)"));
  out.println(F(" av lim on 9500 confirmar | off   limitador de RPM (requiere corte de chispa)"));
  out.println(F(" av lc on 6000 confirmar | off    launch control (requiere corte de chispa)"));
  out.println(F(" av qs on 60 4500 confirmar | off quickshifter (corte + sensor)"));
  out.println(F(" av diag on|off          diagnostico de motor y bateria"));
  out.println(F(" sd lista | sd leer <archivo> <desde>   registros de la SD (la app los baja)"));
  out.println(F(" casa                    WiFi de casa y Telegram: estado"));
  out.println(F(" casa ssid <red> | casa clave <clave> | casa tg <token> <chat>"));
  out.println(F(" casa cada <min> | casa prueba | casa borrar"));
  out.println(F(" ota                     estado de la actualizacion desde la app"));
  out.println(F(" rele | rele 2|3|s on [seg] | off      relevadores 2 y 3 y la salida aislada"));
  out.println(F(" e | e bomba|2|3|s on [seg] | off     placa E: BOMBA (tope 10 min), relevadores, salida"));
  out.println(F(" errores | errores borrar             bitacora del guardian (fallas, reinicios)"));
  out.println(F(" ia | ia embrague ok                  IA del motor: embrague que patina y km efectivos del aceite"));
  out.println(F(" alarma | alarma on|off | sens 1-5 | sirena 0|2|3|s | prueba"));
  out.println(F(" vibra | vibra on|off | captura on|off | olvidar     IA de vibraciones"));
  out.println(F(" salud                   estado de bateria, cadena, encendido, frenos y motor"));
  out.println(F(" llave | llave on|off | llave codigo aabo    llave de proximidad (apagada de fabrica)"));
}

void mostrarEstado(Print& out) {
  out.printf("Modo: %s | Pantalla: %s\n", g_modoDemo ? "DEMO" : "REAL", NOMBRE_VISTA[g_vista]);
  out.printf("Vel %.1f km/h (hall %.1f gps %.1f) | RPM %d | Marcha %d | Neutral %d\n",
             datos.vel, datos.velHall, datos.velGps, datos.rpm, datos.marcha, datos.neutral);
  out.printf("Bat moto %.2f V (%s) | Li-ion %.2f V | Gas %d%% (%.0f mV)\n",
             datos.vMoto, estadoBateriaMoto(), datos.vLipo, datos.gasPct, datos.gasMv);
  out.printf("Temp %.1f C | Incl %.1f deg | aFwd %.2f g | Luz %d%%\n", datos.tempC, datos.incl, datos.aFwd, datos.luz);
  out.printf("GPS fix %d sats %d %.6f,%.6f | Ignicion %d | Motor %d\n",
             datos.gpsFix, datos.sats, datos.lat, datos.lon, datos.ignicion, g_motorEnc);
  out.printf("Odometro %.1f km | Arranques %lu | km/l prom %.1f | Shift %.0f rpm\n",
             P.odometro, (unsigned long)P.arranques, P.kmPorLitro, puntoCambioActual());
  out.printf("Viaje activo %d km %.2f | Hoy %.1f km | Ayer %.1f km\n", g_viaje.activo, g_viaje.km, P.hoy.km, P.ayer.km);
  out.printf("Corte %d | Caida %d | Perfil %s\n", P.corteActivo, g_caida, P.perfil ? "SPORT" : "ECO");
}

String palabra(const String& s, int n) {
  int idx = 0, i = 0;
  while (i < (int)s.length()) {
    while (i < (int)s.length() && s[i] == ' ') i++;
    int ini = i;
    while (i < (int)s.length() && s[i] != ' ') i++;
    if (ini < i) { if (idx == n) return s.substring(ini, i); idx++; }
  }
  return String("");
}

void hacerBackup(Print& out);
void irADormir(bool porTimer);

uint32_t g_reiniciarEn = 0;     // "reiniciar": se hace un momento después para alcanzar a responder

// Ajustes e información de la tarjeta (lo usa la app para mostrar los interruptores bien puestos)
void cfgJson(Print& out) {
  out.printf("{\"fw\":\"%s\",\"up\":%lu,\"hp\":%u,\"tc\":%.1f,\"pf\":%d,\"fv\":%d,\"ab\":%d,\"wf\":%d,"
             "\"kl\":%.1f,\"bf\":%.3f,\"gv\":%.0f,\"gl\":%.0f,\"dm\":%d,\"rtc\":%d,\"imu\":%d,\"sd\":%d,\"tp\":%d,"
             "\"pm\":%.2f,\"ota\":%d,\"casa\":%d,\"r2\":%d,\"r3\":%d,\"so\":%d,\"alm\":%d,\"as\":%u,\"ar\":%u,\"aok\":%d,\"ll\":%d,"
             "\"vb\":%d,\"vc\":%d,\"vm\":%u,\"pe\":%d,\"seg\":%d,\"placa\":\"B\",\"sh\":[",
             FW_VERSION, (unsigned long)(millis() / 1000), (unsigned)(ESP.getFreeHeap() / 1024), temperatureRead(),
             P.perfil, P.fuenteVel, P.autoBrillo, P.wifiOn, P.kmPorLitro, P.batFactor, P.gasMvVacio, P.gasMvLleno,
             g_modoDemo, g_rtcOk, g_imuOk, g_sdOk, g_tempOk, P.pistaMejor,
             // ota: hay una segunda partición para grabar el firmware nuevo (con "Huge APP" no la hay)
             (USAR_BLE && esp_ota_get_next_update_partition(NULL) != NULL) ? 1 : 0, USAR_WIFI ? 1 : 0,
             g_rele2, g_rele3, g_salida, g_alarma.activa ? 1 : 0, g_alarma.sens, g_alarma.sirena,
             (PIN_MPU_INT >= 0 && g_imuOk) ? 1 : 0, g_llave.activa ? 1 : 0, g_vbActiva ? 1 : 0, g_vbCaptura ? 1 : 0, vibraMaduros(), g_eHay ? 1 : 0, g_modoSeguro ? 1 : 0);
  for (uint8_t i = 0; i < NUM_MARCHAS; i++) out.printf("%s%.0f", i ? "," : "", g_shiftActual[i]);
  out.print(F("],\"rm\":["));
  for (uint8_t i = 0; i < NUM_MARCHAS; i++) out.printf("%s%.1f", i ? "," : "", P.ratioMarcha[i]);
  out.println(F("]}"));
}

// Comandos que cambian algo delicado (motor, calibración, datos, red, llamadas). Solo se aceptan por
// Bluetooth con enlace cifrado (teléfono vinculado) o por USB; nunca por la página WiFi.
bool comandoDelicado(const String& low) {
  String c0 = palabra(low, 0), c1 = palabra(low, 1);
  if (c0 == "corte" || c0 == "cal" || c0 == "odo" || c0 == "real" || c0 == "demo" || c0 == "reiniciar" ||
      c0 == "wifi" || c0 == "vel" || c0 == "vincular" ||
      c0 == "borrar" || c0 == "dormir") return true;   // borrar todo y apagar la tarjeta ("hora" no: la app la manda
                                                       // al conectarse, a veces antes de que el enlace quede cifrado)
  if (c0 == "mant" && (c1 == "reset" || c1 == "set")) return true;
  if (c0 == "av" && c1 != "") return true;   // limitador, launch, quickshifter, diagnóstico
  if (c0 == "ios" && (c1 == "olvidar" || c1 == "contestar" || c1 == "colgar")) return true;
  if (c0 == "ota" && c1 != "") return true;    // grabar firmware nuevo
  if (c0 == "casa" && c1 != "") return true;   // WiFi de tu casa y Telegram (claves)
  if ((c0 == "rele" || c0 == "alarma" || c0 == "vibra" || c0 == "llave") && c1 != "") return true;   // relevadores, alarma, IA, llave
  if ((c0 == "e" || c0 == "errores") && c1 != "") return true;   // BOMBA y relevadores de la placa E, borrar la bitácora
  return false;
}

/** Lo que sigue de la palabra [n] en adelante, tal cual (con mayúsculas y espacios: nombres de red, claves). */
String restoDesde(const String& s, int n) {
  int idx = 0, i = 0;
  while (i < (int)s.length()) {
    while (i < (int)s.length() && s[i] == ' ') i++;
    if (i >= (int)s.length()) break;
    if (idx == n) return s.substring(i);
    while (i < (int)s.length() && s[i] != ' ') i++;
    idx++;
  }
  return String("");
}

// ================================================================
// 28b) FIRMWARE NUEVO (OTA), REGISTROS DE LA SD Y "CASA" (WiFi de tu casa + Telegram)
// ================================================================
//  ota inicio <bytes> <md5> | ota fin | ota cancelar | ota     grabar firmware desde la app (ver 27, BleOtaCb)
void otaComando(const String& low, Print& out) {
#if USAR_BLE
  String c1 = palabra(low, 1);
  if (c1 == "inicio") {
    float v = isnan(datos.vel) ? 0 : datos.vel;
    if (g_motorEnc || v > VEL_MAX_CORTE) { out.println(F("OTA: solo con el motor apagado y la moto parada.")); return; }
    uint32_t tam = (uint32_t)palabra(low, 2).toInt();
    String md5 = palabra(low, 3);
    if (tam < 100000 || md5.length() != 32) { out.println(F("OTA: tamano o md5 invalido.")); return; }
    if (Update.isRunning()) Update.abort();
    if (!Update.begin(tam, U_FLASH)) { out.printf("OTA: no se pudo empezar (%s).\n", Update.errorString()); return; }
    Update.setMD5(md5.c_str());
    g_otaRecibido = 0; g_otaTotal = tam; g_otaError = false; g_otaUltimo = millis();
    g_otaActivo = true;
    out.println(F("OTA listo"));
  } else if (c1 == "fin") {
    g_otaActivo = false;
    if (g_otaError || g_otaRecibido != g_otaTotal) {
      Update.abort();
      out.printf("OTA: incompleto (%lu de %lu bytes). Sigue el firmware de antes.\n",
                 (unsigned long)g_otaRecibido, (unsigned long)g_otaTotal);
      return;
    }
    if (!Update.end()) { out.printf("OTA: no se pudo (%s). Sigue el firmware de antes.\n", Update.errorString()); return; }
    if (g_nvsSucio) nvsGuardar();
    out.println(F("OTA ok: reiniciando con el firmware nuevo."));
    g_reiniciarEn = millis() + 1500;
  } else if (c1 == "cancelar") {
    g_otaActivo = false;
    if (Update.isRunning()) Update.abort();
    out.println(F("OTA cancelada."));
  } else {
    out.printf("{\"ota\":%d,\"rec\":%lu,\"tot\":%lu,\"err\":%d}\n", g_otaActivo ? 1 : 0,
               (unsigned long)g_otaRecibido, (unsigned long)g_otaTotal, g_otaError ? 1 : 0);
  }
#else
  out.println(F("Sin Bluetooth en esta compilacion."));
#endif
}

// Si la app deja de mandar pedazos (se alejó el teléfono, se cerró la app) se cancela: no se queda a medias
void otaVigilar() {
#if USAR_BLE
  if (!g_otaActivo) return;
  g_ultActividad = millis();                      // no dormirse a media actualización
  if (millis() - g_otaUltimo > 30000) { g_otaActivo = false; Update.abort(); Serial.println(F("OTA cancelada: sin datos 30 s.")); }
#endif
}

//  sd lista | sd leer <archivo> <desde>     la app baja los CSV de la tarjeta (solo estos 4 archivos)
const char* const SD_ARCHIVOS[] = {"viajes.csv", "eventos.csv", "bateria.csv", "pista.csv", "vibra.csv"};
const uint8_t NUM_SD_ARCHIVOS = sizeof(SD_ARCHIVOS) / sizeof(SD_ARCHIVOS[0]);
const size_t SD_PEDAZO = 1500;

void sdComando(const String& low, Print& out) {
  String c1 = palabra(low, 1), c2 = palabra(low, 2);
  if (!g_sdOk) { out.println(F("Sin tarjeta SD.")); return; }
  if (c1 == "lista") {
    // "@SDL" al principio: así la app no la confunde con la lista del mantenimiento (que empieza con "[")
    out.print(F("@SDL ["));
    for (uint8_t i = 0; i < NUM_SD_ARCHIVOS; i++) {
      String ruta = String("/") + SD_ARCHIVOS[i];
      long t = 0;
      if (SD.exists(ruta)) { File f = SD.open(ruta); if (f) { t = f.size(); f.close(); } }
      out.printf("%s{\"n\":\"%s\",\"t\":%ld}", i ? "," : "", SD_ARCHIVOS[i], t);
    }
    out.println(']');
    return;
  }
  if (c1 == "leer") {
    bool permitido = false;
    for (const char* a : SD_ARCHIVOS) if (c2 == a) permitido = true;
    if (!permitido) { out.println(F("Archivo no permitido.")); return; }
    File f = SD.open(String("/") + c2);
    if (!f) { out.println(F("No existe.")); return; }
    uint32_t total = f.size();
    uint32_t desde = min((uint32_t)palabra(low, 3).toInt(), total);
    f.seek(desde);
    static uint8_t buf[SD_PEDAZO];
    size_t n = f.read(buf, SD_PEDAZO);
    f.close();
    // Encabezado y luego el texto tal cual (los CSV son solo ASCII)
    out.printf("@SD %s %lu %u %lu\n", c2.c_str(), (unsigned long)desde, (unsigned)n, (unsigned long)total);
    out.write(buf, n);
    return;
  }
  out.println(F("Usa: sd lista | sd leer <archivo> <desde>"));
}

/** Última ubicación conocida (para Telegram): se guarda al terminar cada viaje y al dormirse. */
void ubicGuardar() {
  if (!datos.gpsFix || g_modoDemo) return;
  double u[2] = {datos.lat, datos.lon};
  prefs.putBytes("ubic", u, sizeof u);
}

bool ubicLeer(double& la, double& lo) {
  if (datos.gpsFix && !g_modoDemo) { la = datos.lat; lo = datos.lon; return true; }
  double u[2];
  if (prefs.getBytes("ubic", u, sizeof u) != sizeof u || (u[0] == 0 && u[1] == 0)) return false;
  la = u[0]; lo = u[1];
  return true;
}

#if USAR_WIFI
// ---------- Casa: WiFi de tu casa + tu bot de Telegram ----------
// Con la moto estacionada en tu casa, cada vez que la tarjeta despierta (15 min de fábrica) se conecta unos segundos
// a tu WiFi, te avisa lo importante y contesta tus órdenes. Despierta (llave o botones) revisa cada 30 s.
// Solo obedece a TU chat. Las claves se guardan en la tarjeta (nunca en el código, que es público en GitHub) y
// solo se cambian por Bluetooth vinculado o USB.
struct Casa { char ssid[33]; char clave[65]; char token[64]; int64_t chat; uint16_t cadaMin; };
Casa g_casa;
RTC_DATA_ATTR int64_t g_tgOffset = -1;     // siguiente mensaje por leer; -1 = recién encendida (no se sabe)
RTC_DATA_ATTR bool g_tgAvisoBat = false;   // ya se avisó que la batería de la moto está baja
bool g_tgAvisoCaida = false;
uint32_t g_tgUltimo = 0;

void casaCargar() {
  Preferences s;
  s.begin("casa", true);
  bool ok = s.getBytesLength("c") == sizeof(Casa) && s.getBytes("c", &g_casa, sizeof(Casa)) == sizeof(Casa);
  s.end();
  if (!ok) memset(&g_casa, 0, sizeof g_casa);
  g_casa.ssid[sizeof(g_casa.ssid) - 1] = g_casa.clave[sizeof(g_casa.clave) - 1] = g_casa.token[sizeof(g_casa.token) - 1] = '\0';
  if (g_casa.cadaMin < 5 || g_casa.cadaMin > 240) g_casa.cadaMin = 15;
}

void casaGuardar() {
  Preferences s;
  s.begin("casa", false);
  s.putBytes("c", &g_casa, sizeof g_casa);
  s.end();
}

bool tgListo() { return g_casa.ssid[0] && g_casa.token[0] && g_casa.chat != 0; }
uint32_t casaCadaS() { return tgListo() ? g_casa.cadaMin * 60UL : DESPERTAR_CADA_S; }

bool casaWifiConectar(uint32_t esperaMs) {
  if (!g_casa.ssid[0]) return false;
  if (WiFi.status() == WL_CONNECTED) return true;
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  WiFi.begin(g_casa.ssid, g_casa.clave);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < esperaMs) delay(100);
  return WiFi.status() == WL_CONNECTED;
}

String jsonEsc(const String& t) {
  String r;
  r.reserve(t.length() + 8);
  for (size_t i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c == '"' || c == '\\') { r += '\\'; r += c; }
    else if (c == '\n') r += "\\n";
    else if ((uint8_t)c >= 32) r += c;
  }
  return r;
}

/** Llama a la API de Telegram (HTTPS con el certificado de Telegram verificado). "" si falló. */
String tgLlamar(const char* metodo, const String& cuerpo) {
  if (WiFi.status() != WL_CONNECTED || !g_casa.token[0]) return "";
  NetworkClientSecure cli;
  cli.setCACert(RAIZ_TELEGRAM);
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(10000);
  String url = String("https://api.telegram.org/bot") + g_casa.token + "/" + metodo;
  if (!http.begin(cli, url)) return "";
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(cuerpo);
  String r = (code == 200) ? http.getString() : String("");
  if (code != 200) Serial.printf("Telegram %s: %d\n", metodo, code);
  http.end();
  return r;
}

bool tgEnviar(const String& texto) {
  char chat[24];
  snprintf(chat, sizeof chat, "%lld", (long long)g_casa.chat);
  return tgLlamar("sendMessage", String("{\"chat_id\":") + chat + ",\"text\":\"" + jsonEsc(texto) + "\"}").length() > 0;
}

String tgEstado() {
  String t = String("🏍️ FT150TS ") + FW_VERSION + "\n";
  float vm = datos.vMoto, vl = datos.vLipo;
  t += "Batería moto: " + (isnan(vm) ? String("sin dato") : String(vm, 2) + " V (" + estadoBateriaMoto() + ")") + "\n";
  t += "Batería tarjeta: " + (isnan(vl) ? String("sin dato") : String(vl, 2) + " V, " + porcentajeLipo(vl) + " %") + "\n";
  t += String("Motor: ") + ((P.corteActivo || g_corteCaida) ? "🔒 bloqueado" : "libre") + " · llave " + (datos.ignicion ? "puesta" : "quitada") + "\n";
  t += "Odómetro: " + String(P.odometro, 0) + " km · hoy " + String(P.hoy.km, 1) + " km\n";
  if (!isnan(datos.tempC)) t += "Motor: " + String(datos.tempC, 0) + " °C\n";
  double la, lo;
  if (ubicLeer(la, lo)) t += "Ubicación: https://maps.google.com/?q=" + String(la, 6) + "," + String(lo, 6);
  return t;
}

String tgResponder(const String& o) {
  if (o == "/estado" || o == "estado") return tgEstado();
  if (o == "/bloquear" || o == "/desbloquear") {
    bool bloquear = o == "/bloquear";
    TextoPrint tp;
    bool ok = corteCambiar(bloquear, tp);
    String r = tp.s;
    r.trim();
    if (ok && bloquear) r += "\nSi está dormida, el corte se aplica en cuanto gira la llave.";
    return (ok ? (bloquear ? "🔒 " : "🔓 ") : "⚠️ ") + r;
  }
  if (o == "/salud") {
    ItemSalud it[6];
    uint8_t n = saludCalcular(it);
    String t = "🔧 Estado de la moto\n";
    for (uint8_t i = 0; i < n; i++)
      t += String(it[i].puntos >= 80 ? "🟢 " : it[i].puntos >= 50 ? "🟡 " : "🔴 ") + it[i].nombre + " " + String(it[i].puntos) + "/100 · " + it[i].consejo + "\n";
    return t;
  }
  if (o == "/errores") { String t = erroresTexto(false); return t.length() ? "🛡️ Bitácora de fallas\n" + t : String("🛡️ Sin fallas anotadas."); }
  if (o == "/semana") { String t = semanaTexto(); return t.length() ? t : String("Esta semana todavía no hay viajes."); }
  if (o == "/ubicacion" || o == "/ubicación") {
    double la, lo;
    if (!ubicLeer(la, lo)) return "No tengo ubicación guardada todavía.";
    return "📍 https://maps.google.com/?q=" + String(la, 6) + "," + String(lo, 6);
  }
  return "Órdenes: /estado, /salud, /errores, /semana, /bloquear, /desbloquear, /ubicacion";
}

/** Lee los mensajes nuevos de tu chat y los contesta. Recién encendida solo se salta lo pendiente: así una orden
 *  vieja (p. ej. un /desbloquear de ayer) no se ejecuta tarde. */
void tgRevisarMensajes() {
  char cuerpo[112];
  snprintf(cuerpo, sizeof cuerpo, "{\"offset\":%lld,\"timeout\":0,\"limit\":5,\"allowed_updates\":[\"message\"]}",
           (long long)(g_tgOffset < 0 ? 0 : g_tgOffset));
  String r = tgLlamar("getUpdates", cuerpo);
  if (r.length() == 0) return;
  bool saltar = g_tgOffset < 0;
  int pos = 0;
  while (true) {
    int u = r.indexOf("\"update_id\":", pos);
    if (u < 0) break;
    int sig = r.indexOf("\"update_id\":", u + 12);
    String trozo = r.substring(u, sig < 0 ? r.length() : sig);
    pos = u + 12;
    g_tgOffset = strtoll(r.c_str() + u + 12, nullptr, 10) + 1;
    if (saltar) continue;
    int ch = trozo.indexOf("\"chat\":{\"id\":");
    if (ch < 0 || strtoll(trozo.c_str() + ch + 13, nullptr, 10) != g_casa.chat) continue;   // solo tu chat
    int tx = trozo.indexOf("\"text\":\"");
    if (tx < 0) continue;
    int fin = trozo.indexOf('"', tx + 8);
    String orden = trozo.substring(tx + 8, fin < 0 ? trozo.length() : fin);
    orden.trim();
    orden.toLowerCase();
    int arroba = orden.indexOf('@');                // "/estado@TuBot"
    if (arroba > 0) orden = orden.substring(0, arroba);
    g_ultActividad = millis();
    tgEnviar(tgResponder(orden));
  }
  if (g_tgOffset < 0) g_tgOffset = 0;             // no había nada pendiente
}

// ---------- Bot compartido con la S3 del cuarto (ESP32 Home) ----------
// Telegram solo deja que UN aparato lea los mensajes del bot. Si en tu casa está la S3 del cuarto, ella
// los lee y guarda los de la moto; aquí se los pedimos por la red local (GET /api/xof/tg/moto) y los
// contestamos igual que siempre. Si la S3 no está, se lee Telegram directo como antes (nada cambia).
RTC_DATA_ATTR uint32_t g_s3Ip = 0;            // última IP donde contestó la S3 (sobrevive al sueño)
RTC_DATA_ATTR uint32_t g_s3Fallas = 0;        // intentos seguidos sin S3 (para no gastar batería buscándola)
bool g_mdnsListo = false;

// ---------- Estado de la moto a la casa por ESP-NOW ----------
// Con el WiFi de casa conectado (mismo canal que la S3) manda un paquete de difusión con lo principal:
// baterías, bloqueo, llave, km, temperatura y ubicación. La S3 lo pasa al ESP32 de la casa (panel, app,
// Casa del iPhone). Va firmado con HMAC-SHA256 usando una clave derivada del token del bot (que solo
// tienen la moto y la S3), así nadie puede inventar datos. No lleva órdenes: solo informa.
#include "mbedtls/md.h"
#include <esp_now.h>
struct __attribute__((packed)) PaqueteMoto {
  char magia[4];            // "XMOT"
  uint8_t ver;              // 1
  uint8_t banderas;         // b0 bloqueada, b1 llave puesta, b2 ubicación válida, b3 motor encendido
  uint16_t vMoto_cv, vLipo_cv;   // centivolts (0 = sin dato)
  int16_t temp_dc;          // décimas de °C (-32768 = sin dato)
  uint16_t kmHoy_x10;
  uint32_t odometro_x10;
  int32_t lat_e6, lon_e6;
  uint8_t lipoPct;          // 255 = sin dato
  uint8_t reservado;
  uint32_t contador;
  uint8_t firma[8];         // HMAC-SHA256 truncado
};
RTC_DATA_ATTR uint32_t g_motoCont = 0;

void s3EnviarEstado() {
  if (WiFi.status() != WL_CONNECTED || !g_casa.token[0]) return;
  PaqueteMoto p = {};
  memcpy(p.magia, "XMOT", 4);
  p.ver = 1;
  double la = 0, lo = 0;
  bool ub = ubicLeer(la, lo);
  p.banderas = ((P.corteActivo || g_corteCaida) ? 1 : 0) | (datos.ignicion ? 2 : 0) | (ub ? 4 : 0) | (g_motorEnc ? 8 : 0);
  p.vMoto_cv = isnan(datos.vMoto) ? 0 : (uint16_t)(datos.vMoto * 100);
  p.vLipo_cv = isnan(datos.vLipo) ? 0 : (uint16_t)(datos.vLipo * 100);
  p.temp_dc = isnan(datos.tempC) ? -32768 : (int16_t)(datos.tempC * 10);
  p.kmHoy_x10 = (uint16_t)constrain(P.hoy.km * 10, 0, 65535);
  p.odometro_x10 = (uint32_t)(P.odometro * 10);
  p.lat_e6 = ub ? (int32_t)(la * 1e6) : 0;
  p.lon_e6 = ub ? (int32_t)(lo * 1e6) : 0;
  p.lipoPct = isnan(datos.vLipo) ? 255 : (uint8_t)constrain(porcentajeLipo(datos.vLipo), 0, 100);
  p.contador = ++g_motoCont;
  // clave = SHA256("xof-espnow|" + token); firma = HMAC(clave, paquete sin firma)
  const mbedtls_md_info_t* sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  uint8_t clave[32], h[32];
  String semilla = String("xof-espnow|") + g_casa.token;
  mbedtls_md(sha, (const uint8_t*)semilla.c_str(), semilla.length(), clave);
  mbedtls_md_hmac(sha, clave, sizeof clave, (const uint8_t*)&p, offsetof(PaqueteMoto, firma), h);
  memcpy(p.firma, h, sizeof p.firma);

  bool yaEstaba = false;
#if USAR_LLAVERO
  yaEstaba = txmoto::listo;               // el llavero ya prendió ESP-NOW
#endif
  if (!yaEstaba && esp_now_init() != ESP_OK) return;
  static const uint8_t TODOS[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  if (!esp_now_is_peer_exist(TODOS)) {
    esp_now_peer_info_t pe = {};
    memcpy(pe.peer_addr, TODOS, 6);
    pe.channel = 0;                        // el canal actual (el de tu router)
    pe.ifidx = WIFI_IF_STA;
    esp_now_add_peer(&pe);
  }
  esp_now_send(TODOS, (const uint8_t*)&p, sizeof p);
  if (!yaEstaba) { delay(20); esp_now_deinit(); }
}

/** true = la S3 maneja el bot (ya se atendieron las órdenes de la moto); false = leer Telegram directo. */
bool s3Ordenes() {
  s3EnviarEstado();                         // de paso, le cuenta a la casa cómo está la moto
  if (WiFi.status() != WL_CONNECTED) return false;
  if (g_s3Fallas >= 3 && (g_s3Fallas++ % 8) != 0) return false;   // sin S3: solo la busca 1 de cada 8 veces
  IPAddress ip(g_s3Ip);
  if (!g_s3Ip) {
    if (!g_mdnsListo) g_mdnsListo = MDNS.begin("ft150ts");
    ip = g_mdnsListo ? MDNS.queryHost("cuarto", 1500) : IPAddress();
    if (ip == IPAddress()) { g_s3Fallas++; return false; }
  }
  HTTPClient http;
  http.setConnectTimeout(1500);
  http.setTimeout(2500);
  if (!http.begin("http://" + ip.toString() + "/api/xof/tg/moto")) { g_s3Ip = 0; g_s3Fallas++; return false; }
  int code = http.GET();
  String r = code == 200 ? http.getString() : String("");
  http.end();
  if (code != 200 || r.indexOf("\"bot_en_s3\":true") < 0) { g_s3Ip = 0; g_s3Fallas++; return false; }
  g_s3Ip = (uint32_t)ip;
  g_s3Fallas = 0;
  int i = r.indexOf("\"cmds\":[");
  int fin = r.indexOf(']', i);
  while (i >= 0) {                                  // ["/estado","/bloquear"]
    int a = r.indexOf('"', i + 8);
    if (a < 0 || a > fin) break;
    int b = r.indexOf('"', a + 1);
    if (b < 0 || b > fin) break;
    String orden = r.substring(a + 1, b);
    g_ultActividad = millis();
    tgEnviar(tgResponder(orden));
    i = b;
  }
  return true;
}

// Despertó por el reloj (estacionada): avisos y órdenes, y vuelve a apagar el WiFi
void casaAlDespertar() {
  if (!tgListo()) return;
  float v = datos.vMoto;
  bool baja = !isnan(v) && v > 5 && v < BAT_GUARDA_V;
  if (baja && g_tgAvisoBat) return;              // ya avisaste: ahorra, no prende el WiFi hasta que se recupere
  if (casaWifiConectar(10000)) {
    if (baja) { tgEnviar("⚠️ Batería de la moto baja: " + String(v, 2) + " V. Despertaré cada 4 h para cuidarla."); g_tgAvisoBat = true; }
    else if (!isnan(v) && v > BAT_GUARDA_V + 0.4f) g_tgAvisoBat = false;
    guardianEnviar();
    if (!s3Ordenes()) tgRevisarMensajes();   // con la S3 del cuarto, ella lee el bot
    semanaRevisarEnvio();
  }
#if USAR_LLAVERO
  wifiSoltar();
#else
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
#endif
}

// Empezó otra semana (lunes): manda el resumen de la que terminó (si no se pudo, se intenta en la siguiente revisión)
void semanaRevisarEnvio() {
  uint32_t id = semanaId();
  if (!id || id == g_semana.id) return;
  String t = semanaTexto();
  if (t.length() && !tgEnviar(t)) return;
  memset(&g_semana, 0, sizeof g_semana);
  g_semana.magic = MAGIC_SEMANA;
  g_semana.id = id;
  semanaGuardar();
}

// Despierta y estacionada en tu casa: alarma de caída/movimiento y órdenes cada 30 s
void casaTick() {
  if (!tgListo() || g_modoDemo || g_otaActivo) return;
  float v = isnan(datos.vel) ? 0 : datos.vel;
  if (g_motorEnc || v > 3 || WiFi.status() != WL_CONNECTED) return;
  if (g_caida && !datos.ignicion && !g_tgAvisoCaida) {
    g_tgAvisoCaida = tgEnviar("🚨 ¡Movieron o tiraron la moto! Inclinación " + String(datos.incl, 0) + "°");
  }
  if (!g_caida) g_tgAvisoCaida = false;
  if (millis() - g_tgUltimo < 30000) return;
  g_tgUltimo = millis();
  guardianEnviar();
  if (!s3Ordenes()) tgRevisarMensajes();     // con la S3 del cuarto, ella lee el bot
  semanaRevisarEnvio();
}

//  casa | casa ssid <red> | casa clave <clave> | casa tg <token> <chat> | casa cada <min> | casa prueba | casa borrar
void casaComando(const String& linea, const String& low, Print& out) {
  String c1 = palabra(low, 1);
  if (c1 == "") {
    char ssid[40];
    textoSeguro(ssid, sizeof ssid, g_casa.ssid);
    // v1.9: s3 = 1 si la S3 del cuarto (ESP32 Home) lee el bot y nos pasa las órdenes; en = paquetes de estado
    // mandados a la casa por ESP-NOW (sube cada vez que la tarjeta se conecta a tu WiFi)
    out.printf("{\"casa\":1,\"ssid\":\"%s\",\"clave\":%d,\"tg\":%d,\"chat\":\"%lld\",\"cada\":%u,\"con\":%d,\"s3\":%d,\"en\":%lu}\n", ssid,
               g_casa.clave[0] ? 1 : 0, g_casa.token[0] ? 1 : 0, (long long)g_casa.chat, g_casa.cadaMin,
               WiFi.status() == WL_CONNECTED ? 1 : 0,   // las claves nunca salen de la tarjeta
               g_s3Ip != 0 ? 1 : 0, (unsigned long)g_motoCont);
    return;
  }
  if (c1 == "ssid" || c1 == "clave") {
    String v = restoDesde(linea, 2);
    char* dst = c1 == "ssid" ? g_casa.ssid : g_casa.clave;
    size_t cap = c1 == "ssid" ? sizeof g_casa.ssid : sizeof g_casa.clave;
    if (v.length() >= cap) { out.println(F("Muy largo.")); return; }
    strncpy(dst, v.c_str(), cap - 1);
    dst[cap - 1] = '\0';
    casaGuardar();
    out.println(c1 == "ssid" ? F("Red de casa guardada.") : F("Clave guardada."));
    return;
  }
  if (c1 == "tg") {
    String token = palabra(linea, 2);
    int64_t chat = strtoll(palabra(linea, 3).c_str(), nullptr, 10);
    if (token.indexOf(':') < 0 || token.length() < 30 || token.length() >= sizeof g_casa.token || chat == 0) {
      out.println(F("Usa: casa tg <token del bot> <id de tu chat>")); return;
    }
    strncpy(g_casa.token, token.c_str(), sizeof(g_casa.token) - 1);
    g_casa.chat = chat;
    g_tgOffset = -1;
    casaGuardar();
    out.println(F("Telegram guardado."));
    return;
  }
  if (c1 == "cada") {
    int m = palabra(low, 2).toInt();
    if (m < 5 || m > 240) { out.println(F("Entre 5 y 240 minutos.")); return; }
    g_casa.cadaMin = m;
    casaGuardar();
    out.printf("Revisará cada %d min estando dormida.\n", m);
    return;
  }
  if (c1 == "borrar") {
    memset(&g_casa, 0, sizeof g_casa);
    g_casa.cadaMin = 15;
    casaGuardar();
    out.println(F("Datos de casa borrados."));
    return;
  }
  if (c1 == "prueba") {
    if (!tgListo()) { out.println(F("Falta la red de casa o Telegram.")); return; }
    if (!casaWifiConectar(10000)) { out.println(F("No pude conectarme al WiFi de casa.")); return; }
    out.println(tgEnviar("✅ Hola desde tu FT150TS. Escríbeme /estado cuando quieras.")
                ? F("Mensaje de prueba enviado.") : F("Telegram no respondió: revisa el token y el chat."));
    return;
  }
  out.println(F("Usa: casa | casa ssid ... | casa clave ... | casa tg <token> <chat> | casa cada <min> | casa prueba | casa borrar"));
}
#else
void casaCargar() {}
bool tgListo() { return false; }
uint32_t casaCadaS() { return DESPERTAR_CADA_S; }
void casaAlDespertar() {}
void casaTick() {}
void casaComando(const String& linea, const String& low, Print& out) { out.println(F("WiFi desactivado en esta compilacion.")); }
#endif

#if USAR_WIFI
// Clave del WiFi de la tarjeta: única por tarjeta (se genera al azar la primera vez y se guarda).
// Antes era "12345678" para todas, y está publicada en el repositorio.
char g_apClave[16] = "";
void apClavePreparar() {
  if (strcmp(AP_PASS, "12345678") != 0 && strlen(AP_PASS) >= 8 && strlen(AP_PASS) < sizeof(g_apClave)) {
    strncpy(g_apClave, AP_PASS, sizeof(g_apClave) - 1);   // pusiste tu propia clave en AP_PASS
    return;
  }
  Preferences s;
  s.begin("seguridad", false);
  String c = s.getString("apclave", "");
  if (c.length() < 8) {
    static const char ABC[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // sin 0/O ni 1/I para no confundirse
    c = "";
    for (int i = 0; i < 10; i++) c += ABC[esp_random() % 32];
    s.putString("apclave", c);
  }
  s.end();
  strncpy(g_apClave, c.c_str(), sizeof(g_apClave) - 1);
}
#endif

void ejecutarComando(String linea, Print& out) {
  linea.trim();
  String low = linea;
  low.toLowerCase();
  if (low.length() == 0) return;
  String c0 = palabra(low, 0), c1 = palabra(low, 1), c2 = palabra(low, 2), c3 = palabra(low, 3);
  // Lo que la app manda sola (ubicación cada segundo, consultas al conectarse) no cuenta como uso: con la llave
  // apagada y el teléfono cerca la tarjeta nunca se dormía y se comía la batería de la moto.
  bool automatico = c0 == "gps" || c0 == "hora" || c0 == "cfgjson" || c0 == "mantjson" || c0 == "tel" || c0 == "luz" ||
                    c0 == "salud" || (c0 == "e" && c1 == "") || (c0 == "errores" && c1 == "") || (c0 == "ia" && c1 == "") ||
                    ((c0 == "av" || c0 == "casa" || c0 == "rele" || c0 == "alarma" || c0 == "vibra" || c0 == "llave") && c1 == "");
  if (!automatico) g_ultActividad = millis();

  if (c0 == "ayuda" || c0 == "help") mostrarAyuda(out);
  else if (c0 == "estado") mostrarEstado(out);
  else if (c0 == "demo") {
    if (!g_modoDemo && g_nvsSucio) nvsGuardar();   // los km sin guardar no se pierden al volver con "real"
    g_modoDemo = true; out.println(F("Modo demo activado."));
  }
  else if (c0 == "real") {
    // Solo al salir del demo se recargan los datos guardados (si ya estaba en real, se perdían los km sin guardar)
    if (g_modoDemo) { g_modoDemo = false; nvsCargar(); memset(&g_viaje, 0, sizeof(g_viaje)); }
    out.println(F("Sensores reales."));
  }
  else if (c0 == "pantalla") { int n = c1.toInt(); if (n >= 0 && n < V_TOTAL) { pantallaIrA((Vista)n); out.println(NOMBRE_VISTA[n]); } }
  else if (c0 == "perfil") { P.perfil = (c1 == "sport") ? 1 : 0; shiftInit(); nvsGuardar(); out.println(P.perfil ? "SPORT" : "ECO"); }
  else if (c0 == "vel") { P.fuenteVel = (c1 == "hall") ? 1 : (c1 == "gps") ? 2 : 0; nvsGuardar(); out.println(F("Fuente de velocidad cambiada.")); }
  else if (c0 == "corte") {
    if (c1 == "on" && c2 == "confirmar") corteCambiar(true, out);
    else if (c1 == "off") corteCambiar(false, out);
    else out.println(F("Usa: corte on confirmar  /  corte off"));
  }
  else if (c0 == "cal" && c1 == "gas") {
    if (c2 == "vacio") P.gasMvVacio = g_mvGas; else if (c2 == "lleno") P.gasMvLleno = g_mvGas;
    nvsGuardar();
    out.printf("Gas: vacio=%.0f mV lleno=%.0f mV\n", P.gasMvVacio, P.gasMvLleno);
  }
  else if (c0 == "cal" && c1 == "bat") {
    float real = c2.toFloat();
    float leido = isnan(g_mvBat) ? 0 : g_mvBat / 1000.0f * (BAT_R1 + BAT_R2) / BAT_R2;
    if (real > 5 && leido > 1) { P.batFactor = real / leido; nvsGuardar(); out.printf("Factor bateria = %.4f\n", P.batFactor); }
    else out.println(F("Usa: cal bat 12.65"));
  }
  else if (c0 == "cal" && c1 == "imu") { imuCalibrar(); out.println(F("IMU calibrado (moto derecha = 0 grados).")); }
  else if (c0 == "cal" && c1 == "marcha") {
    int n = c2.toInt();
    if (n >= 1 && n <= NUM_MARCHAS && !isnan(datos.vel) && datos.vel > 5 && datos.rpm > 0) {
      P.ratioMarcha[n - 1] = datos.rpm / datos.vel; nvsGuardar();
      out.printf("Marcha %d = %.1f rpm por km/h\n", n, P.ratioMarcha[n - 1]);
    } else out.println(F("Ve rodando en esa marcha a velocidad constante."));
  }
  else if (c0 == "odo") { P.odometro = c1.toFloat(); nvsGuardar(); out.printf("Odometro = %.1f km\n", P.odometro); }
  else if (c0 == "mant" && c1 == "") {
    for (uint8_t i = 0; i < NUM_MANT; i++)
      out.printf("%d %-8s %5.0f/%u km  %d/%u dias %s\n", i, P.mant[i].nombre, mantKmDesde(i), P.mant[i].intKm,
                 mantDiasDesde(i), P.mant[i].intDias, mantVencido(i) ? "VENCIDO" : "");
  }
  else if (c0 == "mant" && c1 == "reset") { int n = c2.toInt(); if (n >= 0 && n < NUM_MANT) { mantRegistrar(n); out.println(F("Servicio registrado.")); } }
  else if (c0 == "mant" && c1 == "set") {
    int n = c2.toInt();
    if (n >= 0 && n < NUM_MANT) {
      P.mant[n].intKm = c3.toInt();
      P.mant[n].intDias = palabra(low, 4).toInt();
      nvsGuardar(); out.println(F("Intervalo cambiado."));
    }
  }
  else if (c0 == "ios") {
    if (c1 == "" || c1 == "estado") {
      out.printf("iPhone: %s | notif %d | musica %d\n", g_iphone.conectado ? "conectado" : "no", g_iphone.ancs, g_iphone.ams);
      if (g_iphone.conectado) out.printf("%s %s - %s\n", g_iphone.sonando ? "Suena" : "Pausa", g_iphone.titulo, g_iphone.artista);
    }
    else if (c1 == "olvidar") { iosOlvidar(); out.println(F("Vinculos borrados. En el iPhone: Ajustes > Bluetooth > FT150TS > Omitir.")); }
    else if (c1 == "contestar" || c1 == "colgar") out.println(iosLlamada(c1 == "contestar" ? 0 : 1) ? F("OK") : F("No hay llamada."));
    else {
      int cmd = c1 == "play" ? 0 : c1 == "pausa" ? 1 : c1 == "toggle" ? 2 : c1 == "sig" ? 3 : c1 == "ant" ? 4 :
                c1 == "vol+" ? 5 : c1 == "vol-" ? 6 : -1;
      if (cmd < 0) out.println(F("Usa: ios play|pausa|toggle|sig|ant|vol+|vol-"));
      else out.println(iosMusica(cmd) ? F("OK") : F("iPhone no conectado."));
    }
  }
  else if (c0 == "hora") {
    int y, mo, d, h, mi;
    String f = palabra(linea, 1) + " " + palabra(linea, 2);
    if (g_rtcOk && sscanf(f.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) == 5) {
      rtc.adjust(DateTime(y, mo, d, h, mi, 0)); out.println(F("Reloj ajustado."));
    } else out.println(F("Usa: hora 2026-10-02 14:30  (requiere RTC)"));
  }
  else if (c0 == "eventos") {
    for (uint8_t k = 0; k < NUM_EVT_RAM; k++) {
      EventoReg& e = g_evt[(g_evtIdx + k) % NUM_EVT_RAM];
      if (e.epoch == 0) continue;
      char f[24]; fechaTexto(f, sizeof f, DateTime(e.epoch));
      out.printf("%s %s %.2f\n", f, NOMBRE_EVT[e.tipo], e.valor);
    }
  }
  else if (c0 == "gps") {        // lo usa la app: gps <lat> <lon> <kmh>  (sin respuesta)
    g_gpsExtLat = strtod(c1.c_str(), nullptr);
    g_gpsExtLon = strtod(c2.c_str(), nullptr);
    g_gpsExtVel = (c3.length() && c3.toFloat() >= 0) ? c3.toFloat() : NAN;
    if (fabs(g_gpsExtLat) > 0.001 || fabs(g_gpsExtLon) > 0.001) g_gpsExtHasta = millis() + 3000;
  }
  else if (c0 == "mantjson") {   // lo usa la app para dibujar el mantenimiento
    out.print('[');
    for (uint8_t i = 0; i < NUM_MANT; i++) {
      out.printf("%s{\"n\":\"%s\",\"k\":%d,\"ik\":%u,\"d\":%d,\"id\":%u,\"v\":%d}", i ? "," : "",
                 P.mant[i].nombre, (int)mantKmDesde(i), P.mant[i].intKm, mantDiasDesde(i), P.mant[i].intDias, mantVencido(i));
    }
    out.println(']');
  }
  else if (c0 == "notif") { notifMostrar(linea.substring(6).c_str()); out.println(F("Notificacion mostrada.")); }
  else if (c0 == "cfgjson") cfgJson(out);
  else if (c0 == "av") avanzadoComando(low, out);
  else if (c0 == "brillo") {
    if (c1 == "auto") P.autoBrillo = true;
    else if (c1 == "fijo") P.autoBrillo = false;
    nvsGuardar();
    out.println(P.autoBrillo ? F("Brillo automatico.") : F("Brillo fijo."));
  }
#if USAR_WIFI
  else if (c0 == "wifi" && c1 == "clave") out.printf("Red %s  clave %s\n", AP_SSID, g_apClave);
#endif
  else if (c0 == "wifi") {
    if (c1 == "on") P.wifiOn = true;
    else if (c1 == "off") {
      P.wifiOn = false;
#if USAR_WIFI
      wifiSoltar();
#endif
    }
    nvsGuardar();
    out.println(P.wifiOn ? F("WiFi encendido (al reiniciar).") : F("WiFi apagado."));
  }
  else if (c0 == "reiniciar") { nvsGuardar(); g_reiniciarEn = millis() + 1200; out.println(F("Reiniciando...")); }
#if USAR_BLE
  else if (c0 == "vincular") { g_ventanaVincularHasta = millis() + 120000; out.println(F("Vinculacion abierta 2 min.")); }
#endif
  else if (c0 == "sim" && g_modoDemo) {
    if (c1 == "caida") g_simCaidaHasta = millis() + 6000;
    else if (c1 == "frenada") g_simFrenadaHasta = millis() + 1500;
    out.println(F("Simulando."));
  }
  else if (c0 == "backup") hacerBackup(out);
#if USAR_BLE
  else if (c0 == "tel") { g_telBin = (c1 == "bin"); out.println(g_telBin ? F("Telemetria binaria.") : F("Telemetria JSON.")); }
#endif
  else if (c0 == "salud") saludJson(out);
  else if (c0 == "llave") llaveComando(low, out);
  else if (c0 == "rele") releComando(low, out);
  else if (c0 == "e") placaEComando(low, out);
  else if (c0 == "errores") erroresComando(low, out);
  else if (c0 == "ia") iaComando(low, out);
  else if (c0 == "alarma") alarmaComando(low, out);
  else if (c0 == "vibra") vibraComando(low, out);
  else if (c0 == "luz") {          // lo manda la app (sensor de luz del teléfono, sin LDR): luz <0-100>, sin respuesta
    g_luzApp = constrain((int)c1.toInt(), 0, 100);
    g_luzAppMs = millis();
  }
  else if (c0 == "ota") otaComando(low, out);
  else if (c0 == "sd") sdComando(low, out);
  else if (c0 == "casa") casaComando(linea, low, out);
  else if (c0 == "dormir") { out.println(F("Durmiendo...")); irADormir(false); }
  else if (c0 == "borrar" && c1 == "todo" && c2 == "confirmar") {
    nvsDefaults(); prefs.putBytes("p", &P, sizeof(P)); shiftInit(); out.println(F("Valores de fabrica."));
  }
  else { out.print(F("No entendi: ")); out.println(linea); out.println(F("Escribe 'ayuda'.")); }
}

void leerConsola() {
  static String buf;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (buf.length()) { ejecutarComando(buf, Serial); buf = ""; }
    } else if (buf.length() < 120) buf += c;   // "casa clave ..." puede ser larga
  }
}

// ================================================================
// 29) WIFI: página para el celular, descargas CSV y respaldo
// ================================================================
#if USAR_WIFI
String jsonDatos() {
  char b[700];
  DateTime t = ahora();
  snprintf(b, sizeof b,
    "{\"vel\":%.1f,\"rpm\":%d,\"marcha\":%d,\"vMoto\":%.2f,\"vLipo\":%.2f,\"gas\":%d,\"temp\":%.1f,"
    "\"incl\":%.1f,\"fix\":%d,\"lat\":%.6f,\"lon\":%.6f,\"sats\":%d,\"odo\":%.1f,\"arranques\":%lu,"
    "\"viajeKm\":%.2f,\"hoyKm\":%.1f,\"ayerKm\":%.1f,\"kmpl\":%.1f,\"autonomia\":%.0f,\"bat\":\"%s\","
    "\"corte\":%d,\"demo\":%d,\"hora\":\"%02d:%02d\"}",
    isnan(datos.vel) ? 0 : datos.vel, datos.rpm, datos.marcha, isnan(datos.vMoto) ? 0 : datos.vMoto,
    isnan(datos.vLipo) ? 0 : datos.vLipo, datos.gasPct, isnan(datos.tempC) ? 0 : datos.tempC,
    isnan(datos.incl) ? 0 : datos.incl, datos.gpsFix, datos.lat, datos.lon, datos.sats, P.odometro,
    (unsigned long)P.arranques, g_viaje.km, P.hoy.km, P.ayer.km, P.kmPorLitro,
    isnan(autonomiaKm()) ? 0 : autonomiaKm(), estadoBateriaMoto(), P.corteActivo, g_modoDemo, t.hour(), t.minute());
  return String(b);
}

const char PAGINA[] PROGMEM =
  "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>FT150TS</title><style>body{font-family:sans-serif;background:#111;color:#eee;margin:0;padding:12px}"
  "h1{font-size:20px;margin:4px 0 12px}.g{display:grid;grid-template-columns:1fr 1fr;gap:8px}"
  ".c{background:#222;border-radius:10px;padding:10px}.l{font-size:12px;color:#999}.v{font-size:24px}"
  "a,button{color:#7cf}input{width:70%;padding:6px}pre{white-space:pre-wrap;font-size:12px}</style></head><body>"
  "<h1>FT150TS Dashboard</h1><div class='g' id='g'></div>"
  "<h3>Descargas (Excel)</h3><a href='/archivo?f=viajes.csv'>viajes.csv</a> | "
  "<a href='/archivo?f=eventos.csv'>eventos.csv</a> | <a href='/archivo?f=bateria.csv'>bateria.csv</a> | "
  "<a href='/archivo?f=pista.csv'>pista.csv</a>"
  "<h3>Consola</h3><input id='c' placeholder='ayuda'><button onclick='env()'>Enviar</button><pre id='r'></pre>"
  "<script>"
  "const n={vel:'km/h',rpm:'RPM',marcha:'Marcha',vMoto:'Bat moto V',vLipo:'Li-ion V',gas:'Gasolina %',"
  "temp:'Temp C',autonomia:'Autonomia km',viajeKm:'Viaje km',hoyKm:'Hoy km',ayerKm:'Ayer km',kmpl:'km/l',"
  "odo:'Odometro',arranques:'Arranques',bat:'Bateria',sats:'Satelites',hora:'Hora'};"
  "async function t(){try{const d=await (await fetch('/api')).json();let h='';"
  "for(const k in n){h+=`<div class='c'><div class='l'>${n[k]}</div><div class='v'>${d[k]}</div></div>`}"
  "document.getElementById('g').innerHTML=h}catch(e){}}"
  "async function env(){const c=document.getElementById('c').value;"
  "const r=await fetch('/cmd?c='+encodeURIComponent(c));document.getElementById('r').textContent=await r.text()}"
  "setInterval(t,1000);t();</script></body></html>";

void webBegin() {
  if (!P.wifiOn) return;
  // WiFi de casa: el que guardaste desde la app ("casa ssid/clave") o, si no, el del código (STA_SSID)
  bool casa = g_casa.ssid[0] != '\0';
  bool sta = casa || strcmp(STA_SSID, "X") != 0;
  WiFi.mode((sta || g_llaveroOn) ? WIFI_AP_STA : WIFI_AP);   // el llavero escucha por la interfaz STA
  apClavePreparar();                       // ya con la radio prendida: el azar es de verdad
  WiFi.softAP(AP_SSID, g_apClave);
  if (casa) WiFi.begin(g_casa.ssid, g_casa.clave);
  else if (sta) WiFi.begin(STA_SSID, STA_PASS);

  server.on("/", []() { server.send_P(200, "text/html", PAGINA); });
  server.on("/api", []() { server.send(200, "application/json", jsonDatos()); });
  server.on("/cmd", []() {
    String c = server.arg("c");
    String low = c;
    low.trim();
    low.toLowerCase();
    // Por la red WiFi no pasan comandos delicados (corte, calibración, borrar…): solo Bluetooth vinculado o USB
    if (comandoDelicado(low)) { server.send(403, "text/plain", "Ese comando solo por Bluetooth vinculado o USB."); return; }
    TextoPrint tp;
    ejecutarComando(c, tp);
    server.send(200, "text/plain", tp.s);
  });
  server.on("/notif", []() {
    notifMostrar(server.arg("t").c_str());
    server.send(200, "text/plain", "ok");
  });
  server.on("/archivo", []() {
    String f = server.arg("f");
    if (f != "viajes.csv" && f != "eventos.csv" && f != "bateria.csv" && f != "pista.csv") {
      server.send(400, "text/plain", "archivo no permitido"); return;
    }
    if (!g_sdOk || !SD.exists("/" + f)) { server.send(404, "text/plain", "sin datos"); return; }
    File a = SD.open("/" + f);
    server.sendHeader("Content-Disposition", "attachment; filename=" + f);
    server.streamFile(a, "text/csv");
    a.close();
  });
  server.begin();
  g_wifiIniciado = true;
  Serial.printf("WiFi: conectate a '%s' (clave %s) y abre http://%s\n", AP_SSID, g_apClave, WiFi.softAPIP().toString().c_str());
}
#endif

// Sube los CSV a BACKUP_URL una vez al día cuando hay WiFi de casa
void hacerBackup(Print& out) {
#if USAR_WIFI
  if (strcmp(BACKUP_URL, "X") == 0) { out.println(F("Configura BACKUP_URL primero.")); return; }
  if (WiFi.status() != WL_CONNECTED) { out.println(F("Sin WiFi de casa.")); return; }
  if (!g_sdOk) { out.println(F("Sin tarjeta SD.")); return; }
  const char* archivos[4] = {"/viajes.csv", "/eventos.csv", "/bateria.csv", "/pista.csv"};
  bool todoOk = true;
  for (uint8_t i = 0; i < 4; i++) {
    if (!SD.exists(archivos[i])) continue;
    File f = SD.open(archivos[i]);
    HTTPClient http;
    http.begin(BACKUP_URL);
    http.addHeader("Content-Type", "text/csv");
    http.addHeader("X-Archivo", archivos[i] + 1);
    int code = http.sendRequest("POST", &f, f.size());
    http.end();
    f.close();
    out.printf("%s -> %d\n", archivos[i], code);
    if (code < 200 || code >= 300) todoOk = false;
  }
  if (todoOk) { P.diaBackup = ymd(ahora()); nvsGuardar(); }
#else
  out.println(F("WiFi desactivado en esta compilacion."));
#endif
}

void backupAutomatico() {
#if USAR_WIFI
  if (millis() - g_ultBackupIntento < 600000 || g_viaje.activo || g_modoDemo) return;
  if (WiFi.status() != WL_CONNECTED || strcmp(BACKUP_URL, "X") == 0) return;
  if (P.diaBackup == ymd(ahora())) return;
  g_ultBackupIntento = millis();
  hacerBackup(Serial);
#endif
}

// ================================================================
// 29b) TELEMETRÍA PARA LA APP ANDROID (Bluetooth)
// ================================================================
// Tres mensajes JSON cortos (caben en un paquete BLE de 244 bytes):
//   "t" rápido (cada 250 ms): velocidad, rpm, marcha, batería, gasolina...
//       Con "tel bin" (app v3.11+) va en binario cada 100 ms (ver binRapido).
//   "s" estado (cada 1 s):    Li-ion, GPS, alerta, corte, perfil...
//   "x" viaje  (cada 2 s):    odómetro, viaje, hoy/ayer, autonomía...

/**
 * Mensaje rápido en binario: 18 bytes, números enteros little-endian (la app lo lee en Protocolo.parseRapidaBin).
 *  0 0xB1 · 1 vel×10 (i16, -10 = sin dato) · 3 rpm (u16, 0xFFFF = sin dato) · 5 marcha (i8) · 6 V moto×100 (u16)
 *  8 gasolina % (i8) · 9 temp×10 (i16, -990 = sin dato) · 11 incl×10 (i16) · 13 aFwd×100 (i16) · 15 punto de cambio (u16)
 *  17 banderas: 1 = llave, 2 = motor encendido, 4 = freno, 8 = direccional, 16 = direccional olvidada,
 *     32 = vibración rara
 */
int binRapido(uint8_t* b) {
  auto i16 = [b](int k, long v) { v = constrain(v, -32768L, 32767L); b[k] = v & 0xFF; b[k + 1] = (v >> 8) & 0xFF; };
  auto u16 = [b](int k, long v) { v = constrain(v, 0L, 65535L); b[k] = v & 0xFF; b[k + 1] = (v >> 8) & 0xFF; };
  b[0] = 0xB1;
  i16(1, isnan(datos.vel) ? -10 : lroundf(datos.vel * 10));
  u16(3, datos.rpm < 0 ? 0xFFFF : min(datos.rpm, 65534));
  b[5] = (uint8_t)(int8_t)datos.marcha;
  u16(6, isnan(datos.vMoto) ? 0xFFFF : lroundf(datos.vMoto * 100));
  b[8] = (uint8_t)(int8_t)constrain(datos.gasPct, -1, 100);
  i16(9, isnan(datos.tempC) ? -990 : lroundf(datos.tempC * 10));
  i16(11, isnan(datos.incl) ? -10 : lroundf(datos.incl * 10));
  i16(13, lroundf(datos.aFwd * 100));
  u16(15, lroundf(puntoCambioActual()));
  b[17] = (datos.ignicion ? 1 : 0) | (g_motorEnc ? 2 : 0) | (datos.freno ? 4 : 0) | (datos.direccional ? 8 : 0) |
          (datos.dirOlvidada ? 16 : 0) | (datos.vibraAlerta ? 32 : 0);
  return 18;
}
void textoSeguro(char* dst, size_t n, const char* src) {
  size_t j = 0;
  for (size_t i = 0; src[i] && j < n - 1; i++) {
    char c = src[i];
    if ((uint8_t)c < 32 || c == '"' || c == '\\') continue;
    dst[j++] = c;
  }
  dst[j] = '\0';
}

int jsonRapido(char* b, size_t n) {
  return snprintf(b, n,
    "{\"k\":\"t\",\"v\":%.1f,\"r\":%d,\"m\":%d,\"b\":%.2f,\"g\":%d,\"t\":%.1f,"
    "\"i\":%.1f,\"a\":%.2f,\"sp\":%d,\"ig\":%d,\"me\":%d,\"fr\":%d,\"di\":%d,\"do\":%d,\"va\":%d}",
    isnan(datos.vel) ? -1.0f : datos.vel, datos.rpm, datos.marcha,
    isnan(datos.vMoto) ? -1.0f : datos.vMoto, datos.gasPct,
    isnan(datos.tempC) ? -99.0f : datos.tempC, isnan(datos.incl) ? -1.0f : datos.incl,
    datos.aFwd, (int)puntoCambioActual(), datos.ignicion ? 1 : 0, g_motorEnc ? 1 : 0,
    datos.freno ? 1 : 0, datos.direccional ? 1 : 0, datos.dirOlvidada ? 1 : 0, datos.vibraAlerta ? 1 : 0);
}

int jsonEstado(char* b, size_t n) {
  char al[32] = "", alSeg[32] = "";
  Icono ic;
  if (construirAlerta(al, sizeof al, ic)) textoSeguro(alSeg, sizeof alSeg, al);
  return snprintf(b, n,
    "{\"k\":\"s\",\"l\":%.2f,\"lp\":%d,\"f\":%d,\"la\":%.6f,\"lo\":%.6f,\"sa\":%d,"
    "\"es\":\"%s\",\"c\":%d,\"d\":%d,\"pf\":%d,\"ge\":%d,\"ip\":%d,\"al\":\"%s\",\"cg\":%d,\"aa\":%d,\"vs\":%.1f,\"fn\":%lu}",
    isnan(datos.vLipo) ? -1.0f : datos.vLipo, porcentajeLipo(datos.vLipo), datos.gpsFix ? 1 : 0,
    datos.lat, datos.lon, datos.sats, estadoBateriaMoto(),
    (P.corteActivo || g_corteCaida) ? 1 : 0, g_modoDemo ? 1 : 0, P.perfil, g_gpsExterno ? 1 : 0,
    g_iphone.conectado ? 1 : 0, alSeg,
    g_cargando ? 1 : 0, g_alarmaArmada ? 1 : 0, g_vbScore, (unsigned long)g_frenadas);
}

int jsonViaje(char* b, size_t n) {
  float aut = autonomiaKm();
  return snprintf(b, n,
    "{\"k\":\"x\",\"o\":%.1f,\"ar\":%lu,\"va\":%d,\"vk\":%.2f,\"vm\":%.0f,\"vl\":%.2f,"
    "\"hk\":%.1f,\"yk\":%.1f,\"kl\":%.1f,\"au\":%d,\"mv\":%d,\"ra\":%d,\"pm\":%.2f}",
    P.odometro, (unsigned long)P.arranques, g_viaje.activo ? 1 : 0, g_viaje.km, g_viaje.velMax,
    viajeLitros(), P.hoy.km, P.ayer.km, P.kmPorLitro, isnan(aut) ? -1 : (int)aut,
    mantPrimeroVencido(), g_ralentiMedido ? (int)g_ralenti : 0, P.pistaMejor);
}

#if USAR_BLE
// Manda a la app (o apps) conectadas, pero no al iPhone: él no entiende estos datos
// Avisos cortos para la app (bache, recarga de gasolina, moto movida): se encolan desde cualquier parte del loop y
// salen en la siguiente vuelta de bleActualizar. Si no hay app conectada se descartan (ya quedaron en la SD).
const uint8_t COLA_EVT = 4;
char g_evtCola[COLA_EVT][100];
uint8_t g_evtN = 0;
/** Llave de proximidad: ¿hay un teléfono vinculado (el POCO o el iPhone) conectado con el enlace cifrado? */
bool telefonoCerca() {
  for (uint8_t i = 0; i < MAX_CONEX; i++) if (g_conex[i].usada && g_conex[i].cifrada) return true;
  return false;
}

void bleEvento(const char* json) {
  if (!g_bleConectado || g_evtN >= COLA_EVT) return;
  strncpy(g_evtCola[g_evtN], json, sizeof(g_evtCola[0]) - 1);
  g_evtCola[g_evtN][sizeof(g_evtCola[0]) - 1] = '\0';
  g_evtN++;
}

void bleNotificar(BLECharacteristic* ch, const char* txt, size_t len) {
  if (!ch || !g_bleConectado || g_gattsIf == ESP_GATT_IF_NONE) return;
  ch->setValue((uint8_t*)txt, len);
  for (uint8_t i = 0; i < MAX_CONEX; i++) {
    if (!g_conex[i].usada || g_conex[i].esIphone) continue;
    esp_ble_gatts_send_indicate(g_gattsIf, g_conex[i].id, ch->getHandle(), len, (uint8_t*)txt, false);
  }
}

// Mensajes del iPhone para la app:
//   "i" notificación (app, título, mensaje)
//   "a" música (título, artista, si suena, tiempo)
//   "c" llamada entrante (de quién)
int jsonIosNotif(char* b, size_t n) {
  char app[24], ti[48], tx[104];
  portENTER_CRITICAL(&g_iosMux);
  textoSeguro(app, sizeof app, g_iosApp);
  textoSeguro(ti, sizeof ti, g_iosTitulo);
  textoSeguro(tx, sizeof tx, g_iosMensaje);
  uint8_t cat = g_iosCategoria;
  portEXIT_CRITICAL(&g_iosMux);
  return snprintf(b, n, "{\"k\":\"i\",\"ap\":\"%s\",\"ti\":\"%s\",\"tx\":\"%s\",\"ca\":%d}", app, ti, tx, cat);
}

int jsonIosMusica(char* b, size_t n) {
  char ti[64], ar[56], ap[20];
  portENTER_CRITICAL(&g_iosMux);
  textoSeguro(ti, sizeof ti, g_iphone.titulo);
  textoSeguro(ar, sizeof ar, g_iphone.artista);
  textoSeguro(ap, sizeof ap, g_iphone.app);
  bool on = g_iphone.conectado && g_iphone.ams, pl = g_iphone.sonando;
  float du = g_iphone.duracion, ra = g_iphone.velocidad;
  float el = g_iphone.transcurrido + (pl ? (millis() - g_iphone.msInfo) / 1000.0f * ra : 0);
  float vo = g_iphone.volumen;
  portEXIT_CRITICAL(&g_iosMux);
  return snprintf(b, n,
    "{\"k\":\"a\",\"on\":%d,\"pl\":%d,\"ti\":\"%s\",\"ar\":\"%s\",\"ap\":\"%s\",\"du\":%.1f,\"el\":%.1f,\"vo\":%.2f}",
    on ? 1 : 0, pl ? 1 : 0, ti, ar, ap, du, el, vo);
}

int jsonIosLlamada(char* b, size_t n) {
  char de[40];
  portENTER_CRITICAL(&g_iosMux);
  textoSeguro(de, sizeof de, g_iphone.llamadaDe);
  bool on = g_iphone.llamada, acc = g_iphone.llamadaAcciones;
  portEXIT_CRITICAL(&g_iosMux);
  return snprintf(b, n, "{\"k\":\"c\",\"on\":%d,\"de\":\"%s\",\"ac\":%d}", on ? 1 : 0, de, acc ? 1 : 0);
}

void iosActualizar() {
  uint32_t ms = millis();
  // ¿Una conexión nueva que no es la app? Puede ser el iPhone
  if (g_iosRevisar < 0 && !g_iosCliente) {
    for (uint8_t i = 0; i < MAX_CONEX; i++) {
      ConexionBle& c = g_conex[i];
      if (c.usada && !c.esApp && !c.revisada && ms - c.desde > 3500) { c.revisada = true; g_iosRevisar = i; break; }
    }
  }
  char b[244];
  // Notificación nueva del iPhone: al LCD y a la app
  if (g_iosNotifNueva) {
    g_iosNotifNueva = false;
    char lcd[48];
    portENTER_CRITICAL(&g_iosMux);
    strncpy(lcd, g_iosLcd, sizeof lcd);
    portEXIT_CRITICAL(&g_iosMux);
    lcd[sizeof(lcd) - 1] = '\0';
    notifMostrar(lcd);
    int n = jsonIosNotif(b, sizeof b);
    if (n > 0) bleNotificar(g_chTel, b, min(n, (int)sizeof(b) - 1));
  }
  // Llamada: avisa al instante y cada 2 s mientras suena
  static uint32_t ultLlamada = 0;
  if (g_iosLlamadaCambio || (g_iphone.llamada && ms - ultLlamada > 2000)) {
    if (g_iosLlamadaCambio && g_iphone.llamada) aviso("OK=si Largo=no");
    g_iosLlamadaCambio = false;
    ultLlamada = ms;
    int n = jsonIosLlamada(b, sizeof b);
    if (n > 0) bleNotificar(g_chTel, b, min(n, (int)sizeof(b) - 1));
  }
  // Se acabó de sonar sin respuesta (el iPhone a veces no avisa): 45 s máximo
  if (g_iphone.llamada && ms - g_iphone.llamadaMs > 45000) { g_iphone.llamada = false; g_iosLlamadaCambio = true; }
  // Música: al cambiar (máx. 2 veces por segundo) y cada 5 s para sincronizar el tiempo
  static uint32_t ultMusica = 0;
  if ((g_iosMusicaCambio && ms - ultMusica > 500) || (g_iphone.conectado && ms - ultMusica > 5000)) {
    g_iosMusicaCambio = false;
    ultMusica = ms;
    int n = jsonIosMusica(b, sizeof b);
    if (n > 0) bleNotificar(g_chTel, b, min(n, (int)sizeof(b) - 1));
  }
}

void bleActualizar() {
  iosActualizar();

  // 1) Comando recibido desde la app
  if (g_cmdIni != g_cmdFin) {
    String c = String(g_cmdCola[g_cmdIni]);
    bool cifrado = g_cmdCifrado[g_cmdIni];
    g_cmdIni = (g_cmdIni + 1) % COLA_CMD;
    TextoPrint tp;
    String low = c;
    low.trim();
    low.toLowerCase();
    if (!cifrado && comandoDelicado(low)) tp.println(F("Bloqueado: vincula el telefono con la moto (enlace cifrado)."));
    else ejecutarComando(c, tp);
    if (tp.s.length() && g_bleConectado) {
      for (size_t i = 0; i < tp.s.length(); i += 180) {
        String parte = tp.s.substring(i, min(i + 180, (size_t)tp.s.length()));
        bleNotificar(g_chResp, parte.c_str(), parte.length());
        delay(10);
      }
      const char fin = 4;     // marca de fin de respuesta
      bleNotificar(g_chResp, &fin, 1);
    }
  }

  // 2) Telemetría
  if (!g_bleConectado) return;
  for (uint8_t i = 0; i < g_evtN; i++) bleNotificar(g_chTel, g_evtCola[i], strlen(g_evtCola[i]));
  g_evtN = 0;
  uint32_t ms = millis();
  char b[244];
  if (ms - g_ultTelRapida >= (g_telBin ? 100u : 250u)) {
    g_ultTelRapida = ms;
    if (g_telBin) {
      uint8_t bb[18];
      bleNotificar(g_chTel, (const char*)bb, binRapido(bb));
    } else {
      int n = jsonRapido(b, sizeof b);
      if (n > 0) bleNotificar(g_chTel, b, min(n, (int)sizeof(b) - 1));
    }
  }
  if (ms - g_ultTelLenta >= 1000) {
    g_ultTelLenta = ms;
    int n = (g_turnoLenta++ % 2 == 0) ? jsonEstado(b, sizeof b) : jsonViaje(b, sizeof b);
    if (n > 0) bleNotificar(g_chTel, b, min(n, (int)sizeof(b) - 1));
  }
  static uint32_t ultDiag = 0;
  if (A.diag && ms - ultDiag >= 3000) {
    ultDiag = ms;
    int n = jsonDiagnostico(b, sizeof b);
    if (n > 0) bleNotificar(g_chTel, b, min(n, (int)sizeof(b) - 1));
  }
}
#endif

// ================================================================
// 30) AHORRO DE ENERGÍA (sueño profundo)
// ================================================================
void periferico(bool encendido) {
  if (PIN_PERIF_EN >= 0) digitalWrite(PIN_PERIF_EN, encendido ? HIGH : LOW);
}

void irADormir(bool porTimer) {
#if USAR_DORMIR
  if (g_modoDemo || g_otaActivo) return;
  if (!porTimer) {
    viajeTerminar();
    ubicGuardar();                  // dónde quedó estacionada (para /ubicacion en Telegram)
    P.vMotoDormir = voltajeMoto();
    P.vLipoDormir = voltajeLipo();
    P.epochDormir = g_rtcOk ? ahoraEpoch() : 0;
    nvsGuardar();
    leds.clear(); leds.show();
    lcd.clear();
    lcd.noBacklight();
    if (g_vbSucio) vibraGuardar(true);   // lo que aprendió la IA en este viaje
    periferico(false);
  }
#if USAR_LLAVERO
  txMotoParar();
#endif
#if USAR_WIFI
  WiFi.mode(WIFI_OFF);
#endif
  // Dormida no hay relevadores ni carga (sin 5 V de control se sueltan solos; así queda explícito)
  g_rele2 = g_rele3 = g_salida = false;
  g_sirenaHasta = 0;
  salidasAplicar();
  placaEApagar();                        // BOMBA y relevadores de la placa E apagados (el PCF se queda así)
  bitacoraGuardar();
  iaGuardar(true);
  digitalWrite(PIN_CARGA, LOW);
  // Cada cuánto despierta: con Telegram lo que elegiste (15 min de fábrica); si no, cada hora.
  // Protector de batería: con la batería de la moto baja despierta cada 4 h (y casaAlDespertar no prende el WiFi).
  // Después de una alarma: en 5 min (y entonces vuelve a vigilar).
  uint32_t cada = casaCadaS();
  float vb = voltajeMoto();
  if (!isnan(vb) && vb > 5 && vb < BAT_GUARDA_V) cada = DORMIR_GUARDA_S;
  if (g_alarmaPausa) cada = min(cada, (uint32_t)300);
  esp_sleep_enable_timer_wakeup((uint64_t)cada * 1000000ULL);
  alarmaAlDormir();                      // el MPU vigila y su pin INT puede despertarla (si hay a quién avisar)
  uint64_t mascara = (1ULL << PIN_BTN_OK) | (1ULL << PIN_BTN_ARRIBA) | (1ULL << PIN_BTN_ABAJO);
#if USAR_IGNICION
  mascara |= (1ULL << PIN_IGNICION);
#endif
  const uint8_t pines[4] = {PIN_BTN_OK, PIN_BTN_ARRIBA, PIN_BTN_ABAJO, PIN_IGNICION};
  for (uint8_t i = 0; i < 4; i++) {
    rtc_gpio_pullup_en((gpio_num_t)pines[i]);
    rtc_gpio_pulldown_dis((gpio_num_t)pines[i]);
  }
  esp_sleep_enable_ext1_wakeup(mascara, ESP_EXT1_WAKEUP_ANY_LOW);
  Serial.flush();
  esp_deep_sleep_start();
#endif
}

void revisarDormir() {
#if USAR_DORMIR
  if (g_modoDemo) return;
  if (datos.ignicion || g_motorEnc) { g_ultActividad = millis(); return; }
  if (millis() - g_ultActividad > TIEMPO_A_DORMIR_MS) irADormir(false);
#endif
}

// Despertó solo para revisar baterías: mide, guarda y vuelve a dormir
void despertarPorTimer() {
  for (uint8_t i = 0; i < 40; i++) { adcActualizar(); delay(25); }
  datos.vMoto = voltajeMoto();
  datos.vLipo = voltajeLipo();
  datos.ignicion = false;
  if (g_rtcOk && P.epochDormir > 0 && ahoraEpoch() - P.epochDormir > 7200) registrarReposoDiario(datos.vMoto);
  logBaterias();
  if (g_nvsSucio) nvsGuardar();
  casaAlDespertar();               // Telegram: avisos (batería baja) y tus órdenes, si lo configuraste
  g_alarmaPausa = false;           // ya pasó el rato después de una alarma: vuelve a vigilar
  irADormir(true);
}

// ================================================================
// 31) SETUP / LOOP
// ================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_RPM, INPUT_PULLUP);
  pinMode(PIN_HALL, INPUT_PULLUP);
  pinMode(PIN_NEUTRAL, INPUT_PULLUP);
  pinMode(PIN_IGNICION, INPUT_PULLUP);
  pinMode(PIN_RELE, OUTPUT);
  if (PIN_PERIF_EN >= 0) pinMode(PIN_PERIF_EN, OUTPUT);
  for (uint8_t i = 0; i < 4; i++) {
    const uint8_t p[4] = {PIN_BTN_OK, PIN_BTN_ARRIBA, PIN_BTN_ABAJO, PIN_IGNICION};
    rtc_gpio_deinit((gpio_num_t)p[i]);   // regresa los pines a modo normal tras dormir
  }
  if (PIN_MPU_INT >= 0) rtc_gpio_deinit((gpio_num_t)PIN_MPU_INT);
  placaBegin();    // relevadores 2/3, salida y carga apagados; entradas aisladas
  botonesBegin();
  adcBegin();
  nvsCargar();
  releAplicar();   // primero que nada: respeta el bloqueo guardado
  avanzadoBegin(); // funciones avanzadas: el pin del corte de chispa arranca suelto
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);
  placaEBegin();   // placa E: todo apagado lo antes posible (por si se reinició con la BOMBA prendida)
  g_rtcOk = rtc.begin(&Wire);
  if (g_rtcOk && rtc.lostPower()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  sdBegin();
  casaCargar();    // WiFi de casa y Telegram (los usa también el despertar por reloj)
  alarmaCargar();
  llaveCargar();
  llaveroCargar();
  semanaCargar();
  vibraCargar();
  iaCargar();      // IA del motor (embrague y aceite)
  guardianBegin(); // ¿por qué se reinició? bitácora de fallas y modo seguro

#if USAR_DORMIR
  esp_sleep_wakeup_cause_t causa = esp_sleep_get_wakeup_cause();
  if (causa == ESP_SLEEP_WAKEUP_TIMER) despertarPorTimer();
  if (causa == ESP_SLEEP_WAKEUP_EXT0) despertarPorMovimiento();   // regresa solo si giraste la llave (eres tú)
#endif

  periferico(true);
  leds.begin();
  leds.clear();
  leds.show();
  pantallaBegin();
  pantallaSplash();
  g_imuOk = imuBegin();
  tempBegin();
  // Búfer más grande: a 9600 baudios los 256 bytes de fábrica se llenan en ~0.27 s y se perdían frases del GPS
  // mientras loop() estaba ocupado (escribiendo la SD o el respaldo por WiFi)
  GPSSerial.setRxBufferSize(1024);
  GPSSerial.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  attachInterrupt(digitalPinToInterrupt(PIN_RPM), isrRpm, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_HALL), isrHall, FALLING);
  shiftInit();
  for (uint8_t i = 0; i < 25; i++) { adcActualizar(); delay(20); }
  revisarAutodescarga();
  revisarCambioDia();
  diagnosticoInicial();
  guardianComponentes();

  g_modoDemo = DEMO_AL_INICIAR;
#if USAR_WIFI
  webBegin();
  // Con la página WiFi apagada igual se conecta al WiFi de casa (para Telegram), sin esperar
  if (!g_wifiIniciado && g_casa.ssid[0]) { WiFi.mode(WIFI_STA); WiFi.begin(g_casa.ssid, g_casa.clave); }
#endif
#if USAR_LLAVERO
  if (g_llaveroOn && !txMotoIniciar()) Serial.println(F("Llavero: no arrancó ESP-NOW"));
#endif
#if USAR_BLE
  bleBegin();
#endif
  g_ultActividad = millis();
  g_ultIgnOn = millis();
  g_ultTick = millis();
  guardianVigilar();   // desde aquí, si loop() se traba 30 s la tarjeta se reinicia sola
  Serial.printf("FT150TS %s listo. Escribe 'ayuda'.\n", FW_VERSION);
  if (g_modoDemo) Serial.println(F("Arrancó en MODO DEMO (escribe 'real' para sensores)."));
}

void loop() {
  uint32_t ms = millis();

  adcActualizar();
  gpsActualizar();
  imuActualizar();
  tempActualizar();
  manejarBotones();
  leerConsola();
  notifRevisar();
#if USAR_BLE
  bleActualizar();
#endif
#if USAR_WIFI
  if (g_wifiIniciado) server.handleClient();
#endif
#if USAR_LLAVERO
  txMotoTick();
#endif

  if (ms - g_ultTick >= TICK_MS) {
    uint32_t dt = ms - g_ultTick;
    g_ultTick = ms;
    if (g_modoDemo) demoGenerar(); else actualizarDatosReales();
    brilloActualizar();
    revisarCaidasYFrenadas();
    motorActualizar();
    viajeActualizar(dt);
    iaMotorTick(dt);
    pistaActualizar();
    tempHistorial();
    static uint8_t cuenta = 0;
    if (++cuenta >= 2) { cuenta = 0; shiftAprender(dt * 2 / 1000.0f); }
    avanzadoTick();
    releAplicar();
    entradasActualizar(dt);
    cargaActualizar();
    salidasAplicar();
    placaETick();
    alarmaTick();
    llaveTick();
  }
  if (!g_modoSeguro) vibraActualizar();

  if (!g_modoSeguro) ledsActualizar();

  if (g_reiniciarEn && (int32_t)(ms - g_reiniciarEn) >= 0) ESP.restart();

  if (ms - g_ultLcd >= REFRESCO_LCD_MS) {
    g_ultLcd = ms;
    pantallaMostrar();
  }

  static uint32_t ultMin = 0;
  if (ms - ultMin > 60000) {
    ultMin = ms;
    revisarCambioDia();
    if (!datos.ignicion && !g_motorEnc && P.epochDormir == 0 && ms - g_ultIgnOn > 7200000UL)
      registrarReposoDiario(datos.vMoto);
    backupAutomatico();
    guardianTick();
  }
  if (ms - g_ultLogBat > LOG_BAT_MS) { g_ultLogBat = ms; logBaterias(); }
  if (g_nvsSucio && ms - g_ultimoGuardado > 300000) nvsGuardar();

  otaVigilar();
  casaTick();
  revisarDormir();
}
