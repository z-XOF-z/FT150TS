// casa.h - "Ya llegué": el llavero le avisa a la casa (S3 del cuarto, ESP32 Home) que está cerca.
//
// Va APARTE del enlace con la moto:
//   - usa la clave de la CASA (secreto_casa.h, la genera ESP32-Home/herramientas/c3_secreto.py),
//     nunca la de la moto; con este paquete nadie puede hacerle nada a la moto,
//   - solo manda un paquete de difusión cada 5 min mientras el llavero está despierto,
//     saltando al canal del WiFi de casa un instante y regresando al de la moto,
//   - nunca lo manda mientras el enlace con la moto tiene una orden pendiente.
// Si no existe secreto_casa.h, este módulo no hace nada.
#pragma once
#include <esp_now.h>
#include <esp_wifi.h>
#include <WiFi.h>
#include "mbedtls/md.h"

#if __has_include("secreto_casa.h")
#include "secreto_casa.h"
#define CASA_ACTIVA 1
#else
#define CASA_ACTIVA 0
#endif

namespace casa {

struct __attribute__((packed)) Paquete {   // mismo formato que los sensores C3 (XSEN)
  char magia[4];
  uint8_t ver, id, tipo, puerta;
  int16_t temp_dc;
  uint16_t hum_x10, bat_mv;
  uint8_t evento, reservado;
  uint32_t contador;
  uint8_t firma[8];
};

RTC_DATA_ATTR uint8_t canalCasa = 0;     // canal del WiFi de casa (0 = no se sabe)
RTC_DATA_ATTR uint32_t cont = 0;
RTC_DATA_ATTR uint32_t ultimoSeg = 0;    // reloj del llavero (segundos) del último aviso
RTC_DATA_ATTR uint8_t busquedas = 0;

const uint32_t CADA_SEG = 5 * 60;
const uint8_t ID_LLAVERO = 7;            // los sensores C3 usan 0..6

/** Llamar en loop(). segundos = reloj del llavero; mv = pila en mV. */
void latido(uint32_t segundos, uint16_t mv, bool enlaceOcupado) {
#if CASA_ACTIVA
  if (enlaceOcupado) return;
  if (ultimoSeg && segundos - ultimoSeg < CADA_SEG) return;
  ultimoSeg = segundos ? segundos : 1;
  uint8_t canalMoto = 0;
  wifi_second_chan_t s2;
  esp_wifi_get_channel(&canalMoto, &s2);
  if (!canalCasa) {
    if (busquedas >= 3) return;          // si no encuentra tu WiFi 3 veces, ya no gasta pila buscándolo
    busquedas++;
    int n = WiFi.scanNetworks(false, false, false, 100);
    for (int i = 0; i < n; i++) if (WiFi.SSID(i) == CASA_SSID) { canalCasa = WiFi.channel(i); break; }
    WiFi.scanDelete();
    esp_wifi_set_channel(canalMoto, WIFI_SECOND_CHAN_NONE);
    if (!canalCasa) return;
  }
  Paquete p = {};
  memcpy(p.magia, "XSEN", 4);
  p.ver = 1;
  p.id = ID_LLAVERO;
  p.tipo = 16;                           // presencia (llavero)
  p.bat_mv = mv;
  p.contador = ++cont;
  uint8_t h[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), CASA_CLAVE, 32,
                  (const uint8_t*)&p, offsetof(Paquete, firma), h);
  memcpy(p.firma, h, sizeof p.firma);
  static const uint8_t TODOS[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  if (!esp_now_is_peer_exist(TODOS)) {
    esp_now_peer_info_t pe = {};
    memcpy(pe.peer_addr, TODOS, 6);
    pe.channel = 0;
    pe.ifidx = WIFI_IF_STA;
    esp_now_add_peer(&pe);
  }
  esp_wifi_set_channel(canalCasa, WIFI_SECOND_CHAN_NONE);
  esp_now_send(TODOS, (const uint8_t*)&p, sizeof p);
  delay(15);
  esp_wifi_set_channel(canalMoto, WIFI_SECOND_CHAN_NONE);   // de regreso con la moto
#else
  (void)segundos; (void)mv; (void)enlaceOcupado;
#endif
}

}  // namespace casa
