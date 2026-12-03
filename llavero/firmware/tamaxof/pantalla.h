// pantalla.h - Escoge la pantalla del llavero: TFT 2.01" (v2, por defecto) u OLED 0.96" (v1).
#pragma once
#ifndef USAR_TFT
#define USAR_TFT 1
#endif
#if USAR_TFT
#include "tft.h"
#else
#include "oled.h"
#endif
