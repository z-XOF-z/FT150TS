"""placa_llavero_v2.py - PCB de una cara (36 x 72 mm) del llavero TamaXOF v2 (TFT 2.01" vertical).

Frente (componentes): la pantalla Estardyn 2.01" (35.05 x 50.8 mm) arriba, montada sobre su tira
de 8 pines, y los 3 botones 6x6 abajo.
Atrás (cobre): la ESP32-C3 SuperMini ACOSTADA, con el USB-C hacia la orilla derecha. Sus agujeros
se sueldan sobre los pads (como en la v1). Lo demás va con cables a los pads de abajo:
TP4056 (por su USB-C se carga), switch, diodo, pila, sensor de vibración y el divisor de la pila.

Pines (tft.h): SCL->21  SDA->20  RES->10  DC->9  CS->8  BL->7 (las 6 pistas van derechas a la C3)
Botones 1/2/3, vibración 5 y pila 0 (0..5 son los que despiertan a la C3).
Dos PUENTES de alambre forrado por el frente: GND y VCC de la pantalla (no caben como pista).
Uso: ..\\..\\..\\..\\Documents\\CODE\\ESP32-Home\\pc_asistente\\.venv\\Scripts\\python -I placa_llavero_v2.py
"""
import sys
from pathlib import Path

sys.path.insert(0, r"C:\Users\xbox4\Documents\CODE\ESP32-Home\herramientas")
from pcb_una_cara import Placa, generar  # noqa: E402

P = 2.54
pl = Placa("llavero_v2", 36, 72)

# ---- tira de la pantalla (vista de frente): GND VCC SCL SDA RES DC CS BL ----
TY = 3.0
TFT = ["T_GND", "T_VCC", "IO21", "IO20", "IO10", "IO9", "IO8", "IO7"]
TN = ["GND pant.", "VCC pant.", "SCL", "SDA", "RES", "DC", "CS", "BL"]
for i, (r, n) in enumerate(zip(TFT, TN)):
    pl.pad(r, 9.11 + P * i, TY, n)
pl.marcos.append((0.47, 0.6, 35.52, 51.4, "Pantalla 2.01\" (frente)"))

# ---- C3 SuperMini atrás, USB a la derecha (vista de frente) ----
X0, YT, YB = 14.19, 7.0, 22.24
ARRIBA = ["IO21", "IO20", "IO10", "IO9", "IO8", "IO7", "IO6", "IO5"]
ABAJO = ["IO0", "IO1", "IO2", "IO3", "IO4", "3V3", "GND", "5V"]
for i, r in enumerate(ARRIBA):
    pl.pad(r, X0 + P * i, YT, r)
for i, r in enumerate(ABAJO):
    pl.pad(r, X0 + P * i, YB, r)
pl.marcos.append((12.47, YT - 1.4, 34.97, YB + 1.4, "C3 SuperMini ATRAS (USB a la derecha)"))
for i in range(2, 8):       # pantalla -> C3 derecho
    pl.pista(TFT[i], 0.6, (9.11 + P * i, TY), (9.11 + P * i, YT))

# ---- botones 6x6 (frente). Las patas de arriba son la señal, las de abajo GND ----
BY = 60.0
for cx, red, n in ((9.0, "IO1", "IZQ"), (18.0, "IO2", "OK"), (27.0, "IO3", "DER")):
    pl.pad(red, cx - 3.25, BY - 2.25, n)
    pl.pad(red + "b", cx + 3.25, BY - 2.25, "")          # unida por dentro del botón
    pl.pad("GND", cx - 3.25, BY + 2.25, "")
    pl.pad("GNDb", cx + 3.25, BY + 2.25, "")
pl.pista("IO1", 0.6, (16.73, YB), (16.73, 34.0), (5.75, 34.0), (5.75, BY - 2.25))
pl.pista("IO2", 0.6, (19.27, YB), (19.27, 40.0), (14.75, 40.0), (14.75, BY - 2.25))
pl.pista("IO3", 0.6, (21.81, YB), (21.81, 48.0), (23.75, 48.0), (23.75, BY - 2.25))

# ---- pila (divisor 220k/220k en el cable), vibración, alimentación ----
pl.pad("IO0", 8.0, 30.0, "PILA/2 (divisor)")
pl.pista("IO0", 0.6, (14.19, YB), (14.19, 30.0), (8.0, 30.0))
pl.pad("IO5", 31.97, TY, "VIBRACION")
pl.pista("IO5", 0.6, (31.97, YT), (31.97, TY))
pl.pad("3V3", 26.89, 25.5, "3V3 (puente a VCC pant.)")
pl.pista("3V3", 0.8, (26.89, YB), (26.89, 25.5))
pl.pad("5V", 31.97, 25.5, "5V (del switch/diodo)")
pl.pista("5V", 0.8, (31.97, YB), (31.97, 25.5))
pl.pista("GND", 0.8, (29.43, YB), (29.43, 30.0), (34.2, 30.0), (34.2, 66.0), (5.75, 66.0))
for x in (5.75, 14.75, 23.75):
    pl.pista("GND", 0.8, (x, BY + 2.25), (x, 66.0))
for x in (10.0, 18.0, 26.0):
    pl.pad("GND", x, 69.0, "GND")
    pl.pista("GND", 0.8, (x, 66.0), (x, 69.0))

# puentes de alambre (por el frente)
pl.puentes += [("GND", (9.11, TY), (10.0, 69.0)), ("3V3", (11.65, TY), (26.89, 25.5))]
pl.textos += [(1.0, 52.5, "Puentes rojos: alambre forrado por el frente"),
              (1.0, 70.6, "TamaXOF v2 - una cara 36x72")]

if __name__ == "__main__":
    err, tam = generar(pl, Path(__file__).resolve().parent)
    # las patas "b" de los botones son la misma red por dentro: no cuentan como choque
    err = [e for e in err if not ("b toca a" in e or "b se" in e)]
    print("Barrenos:", tam, "mm")
    print("Revisión:", "SIN ERRORES" if not err else "\n  " + "\n  ".join(err))
