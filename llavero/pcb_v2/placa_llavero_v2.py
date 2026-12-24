"""placa_llavero_v2.py - PCB de una cara (36 x 72 mm) del llavero TamaXOF v2 (TFT 2.01" vertical).

Frente (componentes):
  - Pantalla Estardyn 2.01" (35.05 x 50.8 mm) arriba, en su tira de 8 pines.
  - 3 botones táctiles 6x6x4.3 mm abajo (IZQ / OK / DER). Usan INPUT_PULLUP interno de la C3.
  - 1 solo puente de alambre forrado (J-3V3 <-> J-3V3).

Atrás (cobre / capa A):
  - ESP32-C3 SuperMini ACOSTADA al ras del cobre, USB-C hacia la orilla derecha.
  - Divisor de batería R1/R2 (2 x 220 kOhm, 1/4 W axial, paso 9.0 mm).
  - Diodo Schottky D1 (1N5819, paso 10.16 mm, rayita/cátodo D1-K hacia 5V de la C3).
  - Pads despejados para cablear TP4056 (OUT+, OUT-, BAT+), switch SS12D00 (SW1, SW2)
    y sensor de vibración SW-18010P (VIB, GND VIB).

Pines (tft.h / tamaxof.ino):
  SCL->21  SDA->20  RES->10  DC->9  CS->8  BL->7
  PILA->0  IZQ->1  OK->2  DER->3  VIB->5

Genera en esta carpeta:
  cobre_1200dpi.png / cobre_1200dpi.pdf   (1 placa, 100%, SIN espejear)
  hoja_carta_1200dpi.pdf                  (12 placas en Tamaño Carta, láser, guía de corte y regla 100 mm)
  hoja_carta_preview.png                  (vista previa rápida de la hoja carta)
  barrenos.png                            (mapa de barrenos)
  armado.png                              (vista de frente con huellas)
  guia_armado.png                         (armado.png + leyenda clara de polaridad y cableado)

Uso: python -I placa_llavero_v2.py
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path.home() / "Documents" / "CODE" / "ESP32-Home" / "herramientas"))
import pcb_una_cara  # noqa: E402
from pcb_una_cara import Placa, generar, revisar  # noqa: E402

Image.MAX_IMAGE_PIXELS = None

DPI = 1200
PXMM = DPI / 25.4
P = 2.54

pl = Placa("llavero_v2", 36.0, 72.0)
pl.tierra = ""  # sin plano de tierra bajo la antena C3 ni riesgo de puentes al planchar

# ---- 1. Tira de la pantalla TFT 2.01" (vista de frente): GND VCC SCL SDA RES DC CS BL ----
TY = 3.0
TFT = ["GND", "T_VCC", "IO21", "IO20", "IO10", "IO9", "IO8", "IO7"]
TN = ["GND", "VCC", "SCL", "SDA", "RES", "DC", "CS", "BL"]
for i, (r, n) in enumerate(zip(TFT, TN)):
    pl.pad(r, 9.11 + P * i, TY, n, d=1.85, hoyo=0.9)
# Pad dedicado para el único puente frontal de 3V3 (evita compartir hoyo con la tira de pantalla)
pl.pad("T_VCC", 9.8, 6.8, "J-3V3", d=2.0, hoyo=0.9)
pl.pista("T_VCC", 0.8, (9.8, 6.8), (11.65, 4.95), (11.65, TY))
pl.marcos.append((0.47, 0.6, 35.52, 51.4, 'Pantalla 2.01" (frente)'))

# ---- 2. ESP32-C3 SuperMini atrás (cobre), USB-C hacia la derecha (vista de frente) ----
X0, YT, YB = 14.19, 7.0, 22.24
ARRIBA = ["IO21", "IO20", "IO10", "IO9", "IO8", "IO7", "IO6", "IO5"]
ABAJO = ["IO0", "IO1", "IO2", "IO3", "IO4", "3V3", "GND", "5V"]
for i, r in enumerate(ARRIBA):
    pl.pad(r, X0 + P * i, YT, r, d=1.85, hoyo=0.8)
for i, r in enumerate(ABAJO):
    pl.pad(r, X0 + P * i, YB, r, d=1.85, hoyo=0.8)
pl.marcos.append((12.47, YT - 1.4, 34.97, YB + 1.4, "C3 SuperMini ATRAS (USB der.)"))

# 6 pistas rectas pantalla -> C3
for i in range(2, 8):
    pl.pista(TFT[i], 0.75, (9.11 + P * i, TY), (9.11 + P * i, YT))

# Vibración SW-18010P (IO5) y pad puente 3V3
pl.pad("IO5", 31.97, TY, "VIB", d=2.2, hoyo=1.0)
pl.pista("IO5", 0.75, (31.97, YT), (31.97, TY))
pl.pad("3V3", 26.89, 26.5, "J-3V3", d=2.1, hoyo=0.9)
pl.pista("3V3", 0.85, (26.89, YB), (26.89, 26.5))

# ---- 3. Divisor de batería R1/R2 (2 x 220 kOhm 1/4 W axial, paso 9.0 mm, atrás / capa A) ----
# R2: GND -> IO0
pl.pad("GND", 6.5, 27.5, "R2 220k", d=2.2, hoyo=0.9)
pl.pad("IO0", 6.5, 36.5, "", d=2.2, hoyo=0.9)
pl.pista("GND", 0.9, (6.5, 27.5), (6.5, 23.0), (2.0, 23.0))
pl.marcos.append((5.1, 28.8, 7.9, 35.2, "R2"))

# R1: IO0 -> BAT+
pl.pad("IO0", 11.0, 27.5, "R1 220k", d=2.2, hoyo=0.9)
pl.pad("BAT+", 11.0, 36.5, "", d=2.2, hoyo=0.9)
pl.marcos.append((9.6, 28.8, 12.4, 35.2, "R1"))

# Ruteo IO0 (punto medio del divisor hacia pin IO0 de la C3) y pad de cable BAT+
pl.pista("IO0", 0.75, (14.19, YB), (14.19, 27.5), (11.0, 27.5), (8.75, 29.75), (8.75, 36.5), (6.5, 36.5))
pl.pad("BAT+", 11.0, 41.2, "BAT+", d=2.4, hoyo=1.0)
pl.pista("BAT+", 0.85, (11.0, 36.5), (11.0, 41.2))

# Zona reservada para switch SS12D00 y sus topes en la carcasa v2
pl.marcos.append((0.3, 25.0, 3.8, 35.6, "SW"))

# ---- 4. Diodo Schottky D1 1N5819 (paso 10.16 mm, atrás / capa A) + Switch y TP4056 ----
pl.pad("5V", 31.97, 28.0, "D1-K", d=2.3, hoyo=1.0)
pl.pista("5V", 1.0, (31.97, YB), (31.97, 28.0))
pl.pad("SW_RET", 31.97, 38.16, "D1-A", d=2.3, hoyo=1.0)
pl.marcos.append((30.5, 29.5, 33.4, 36.7, "D1"))

pl.pad("SW_RET", 31.97, 42.5, "SW2", d=2.4, hoyo=1.0)
pl.pista("SW_RET", 1.0, (31.97, 38.16), (31.97, 42.5))

pl.pad("TP_OUTP", 31.97, 47.5, "SW1", d=2.4, hoyo=1.0)
pl.pad("TP_OUTP", 31.97, 51.8, "OUT+", d=2.4, hoyo=1.0)
pl.pista("TP_OUTP", 1.0, (31.97, 47.5), (31.97, 51.8))

# ---- 5. 3 botones táctiles 6x6x4.3 mm (frente). Patas de arriba señal, abajo GND ----
BY = 60.0
for cx, red, n in ((9.0, "IO1", "IZQ"), (18.0, "IO2", "OK"), (27.0, "IO3", "DER")):
    pl.pad(red, cx - 3.25, BY - 2.25, n, d=1.9, hoyo=1.0)
    pl.pad(red + "b", cx + 3.25, BY - 2.25, "", d=1.9, hoyo=1.0)  # unida internamente por el botón
    pl.pad("GND", cx - 3.25, BY + 2.25, "", d=1.9, hoyo=1.0)
    pl.pad("GND", cx + 3.25, BY + 2.25, "", d=1.9, hoyo=1.0)

pl.pista("IO1", 0.75, (16.73, YB), (16.73, 46.0), (5.75, 46.0), (5.75, BY - 2.25))
pl.pista("IO2", 0.75, (19.27, YB), (19.27, 49.0), (14.75, 49.0), (14.75, BY - 2.25))
pl.pista("IO3", 0.75, (21.81, YB), (21.81, 52.0), (23.75, 52.0), (23.75, BY - 2.25))

for x in (5.75, 12.25, 14.75, 21.25, 23.75, 30.25):
    pl.pista("GND", 1.0, (x, BY + 2.25), (x, 66.0))

# ---- 6. Anillo completo de cobre GND (elimina el antiguo puente T_GND) ----
pl.pista("GND", 0.9, (29.43, YB), (29.43, 29.0))
pl.pista("GND", 1.0, (29.43, 29.0), (28.0, 30.5), (28.0, 54.9), (34.0, 54.9),
         (34.0, 66.0), (2.0, 66.0), (2.0, TY), (9.11, TY))

for x, etq in ((9.0, "GND VIB"), (18.0, "GND"), (27.0, "OUT-")):
    pl.pad("GND", x, 69.2, etq, d=2.4, hoyo=1.0)
    pl.pista("GND", 1.0, (x, 66.0), (x, 69.2))

# Único puente de alambre forrado (por el frente)
pl.puentes = [("3V3", (9.8, 6.8), (26.89, 26.5))]
pl.textos = [
    (1.0, 52.8, "1 puente rojo (frente): J-3V3 <-> J-3V3"),
    (1.0, 70.7, "TamaXOF v2 - 36x72 mm (ver guia_armado.png)"),
]


def cargar_fuente(tam):
    for ruta in (
        r"C:\Windows\Fonts\arial.ttf",
        r"C:\Windows\Fonts\consola.ttf",
        r"C:\Windows\Fonts\segoeui.ttf",
    ):
        p = Path(ruta)
        if p.exists():
            return ImageFont.truetype(str(p), tam)
    return ImageFont.load_default()


def cargar_fuente_bold(tam):
    for ruta in (
        r"C:\Windows\Fonts\arialbd.ttf",
        r"C:\Windows\Fonts\consolab.ttf",
        r"C:\Windows\Fonts\segoeuib.ttf",
    ):
        p = Path(ruta)
        if p.exists():
            return ImageFont.truetype(str(p), tam)
    return cargar_fuente(tam)


def linea_punteada(draw, p1, p2, paso_px, lleno_px, ancho_px=2):
    x1, y1 = p1
    x2, y2 = p2
    dx, dy = x2 - x1, y2 - y1
    dist = (dx * dx + dy * dy) ** 0.5
    if dist == 0:
        return
    ux, uy = dx / dist, dy / dist
    t = 0.0
    while t < dist:
        t_fin = min(t + lleno_px, dist)
        draw.line(
            [(x1 + ux * t, y1 + uy * t), (x1 + ux * t_fin, y1 + uy * t_fin)],
            fill=0,
            width=ancho_px,
        )
        t += paso_px


def generar_hoja_carta(carpeta: Path):
    """Genera hoja Tamaño Carta (215.9 x 279.4 mm) a 1200 DPI con 12 PCBs (4x3)."""
    cobre_im = Image.open(carpeta / "cobre_1200dpi.png").convert("1")
    pw, ph = cobre_im.size

    ancho_mm, alto_mm = 215.9, 279.4
    W = int(round(ancho_mm * PXMM))
    H = int(round(alto_mm * PXMM))

    cols, filas = 4, 3
    pcb_w, pcb_h = pl.ancho, pl.alto
    gap_x, gap_y = 10.0, 12.0
    total_w = cols * pcb_w + (cols - 1) * gap_x
    x0_mm = (ancho_mm - total_w) / 2.0  # 20.95 mm
    y0_mm = 24.0                         # 15.4 mm abajo

    hoja = Image.new("1", (W, H), 1)
    draw = ImageDraw.Draw(hoja)

    # Pegar las 12 placas
    for r in range(filas):
        for c in range(cols):
            x_px = int(round((x0_mm + c * (pcb_w + gap_x)) * PXMM))
            y_px = int(round((y0_mm + r * (pcb_h + gap_y)) * PXMM))
            hoja.paste(cobre_im, (x_px, y_px))

    # Guías punteadas de corte en la mitad de cada margen (borde blanco ~5-6 mm por pieza)
    paso = int(round(3.0 * PXMM))
    lleno = int(round(1.5 * PXMM))
    x_ini_corte = int(round((x0_mm - gap_x / 2.0) * PXMM))
    x_fin_corte = int(round((x0_mm + total_w + gap_x / 2.0) * PXMM))
    y_ini_corte = int(round((y0_mm - gap_y / 2.0) * PXMM))
    y_fin_corte = int(round((y0_mm + filas * pcb_h + (filas - 1) * gap_y + gap_y / 2.0) * PXMM))

    for c in range(cols + 1):
        xg = int(round((x0_mm - gap_x / 2.0 + c * (pcb_w + gap_x)) * PXMM))
        linea_punteada(draw, (xg, y_ini_corte), (xg, y_fin_corte), paso, lleno, ancho_px=3)

    for r in range(filas + 1):
        yg = int(round((y0_mm - gap_y / 2.0 + r * (pcb_h + gap_y)) * PXMM))
        linea_punteada(draw, (x_ini_corte, yg), (x_fin_corte, yg), paso, lleno, ancho_px=3)

    # Encabezado y barra de calibración de exactamente 100.0 mm
    f_txt = cargar_fuente_bold(115)
    f_sub = cargar_fuente(85)
    tx = int(round(x0_mm * PXMM))
    draw.text(
        (tx, int(round(4.5 * PXMM))),
        "TamaXOF v2 (36x72 mm) x12 | ESCALA 100% (Tamano real), SIN espejear, LASER | Barra = 100.0 mm",
        fill=0,
        font=f_txt,
    )

    bx0 = int(round(x0_mm * PXMM))
    bx1 = int(round((x0_mm + 100.0) * PXMM))
    by0 = int(round(11.0 * PXMM))
    by1 = int(round(14.0 * PXMM))
    draw.rectangle([bx0, by0, bx1, by1], outline=0, width=8)
    for mm in range(0, 101, 10):
        mx = int(round((x0_mm + mm) * PXMM))
        if mm % 50 == 0:
            draw.line([(mx, by0 - int(round(1.0 * PXMM))), (mx, by1 + int(round(1.0 * PXMM)))], fill=0, width=8)
        else:
            draw.line([(mx, by0), (mx, by1 + int(round(0.6 * PXMM)))], fill=0, width=6)
        if mm in (0, 50, 100):
            draw.text((mx + 15, by1 + 8), f"{mm} mm", fill=0, font=f_sub)

    pdf_path = carpeta / "hoja_carta_1200dpi.pdf"
    hoja.save(pdf_path, resolution=DPI)

    # Vista previa ligera para inspección visual
    prev_w = 1200
    prev_h = int(round(H * prev_w / W))
    prev = hoja.convert("L").resize((prev_w, prev_h), Image.Resampling.BOX)
    prev.save(carpeta / "hoja_carta_preview.png")
    return pdf_path, cols * filas, (W, H)


def generar_guia_armado(carpeta: Path):
    """Combina armado.png con un panel lateral legible de montaje y cableado."""
    arm = Image.open(carpeta / "armado.png").convert("RGB")
    panel_w = 660
    pad_x = 28
    canvas = Image.new("RGB", (arm.width + panel_w, arm.height), (255, 255, 255))
    canvas.paste(arm, (0, 0))
    d = ImageDraw.Draw(canvas)
    d.line([(arm.width, 0), (arm.width, arm.height)], fill=(180, 180, 180), width=3)

    f_tit = cargar_fuente_bold(24)
    f_sec = cargar_fuente_bold(18)
    f_body = cargar_fuente(16)
    f_small = cargar_fuente(14)

    x = arm.width + pad_x
    y = 20
    w_max = panel_w - 2 * pad_x

    def escribir(texto, fuente, color=(20, 20, 20), espacio=4):
        nonlocal y
        for linea in texto.split("\n"):
            d.text((x, y), linea, fill=color, font=fuente)
            bb = d.textbbox((x, y), linea, font=fuente)
            y = bb[3] + espacio

    def separador():
        nonlocal y
        y += 6
        d.line([(x, y), (x + w_max, y)], fill=(210, 210, 210), width=2)
        y += 10

    escribir("GUIA DE ARMADO - TamaXOF v2", f_tit, (15, 70, 140), 3)
    escribir("PCB 36 x 72 mm  |  1 cara  |  Planchado laser", f_small, (90, 90, 90), 5)
    separador()

    escribir("1. LADO DE MONTAJE", f_sec, (0, 0, 0), 6)
    escribir(
        "FRENTE (sin cobre):\n"
        "  • Pantalla TFT 2.01\" (tira 8 pines arriba)\n"
        "    Orden izq->der: GND VCC SCL SDA RES DC CS BL\n"
        "  • 3 botones 6x6x4.3 mm: IZQ / OK / DER\n"
        "  • 1 puente de alambre forrado: J-3V3 <-> J-3V3\n\n"
        "ATRAS (lado del cobre / capa A):\n"
        "  • ESP32-C3 SuperMini AL RAS del cobre\n"
        "    (sin pines largos; USB-C hacia la DERECHA)\n"
        "  • R1 y R2 (220 kOhm, 1/4 W axial, paso 9 mm)\n"
        "  • D1 (1N5819 Schottky, paso 10.16 mm)",
        f_body,
        espacio=4,
    )
    separador()

    escribir("2. POLARIDAD DEL DIODO D1 (1N5819)", f_sec, (180, 30, 30), 6)
    escribir(
        "• Rayita / catodo  -> pad D1-K (arriba, hacia 5V C3)\n"
        "• Lado sin rayita  -> pad D1-A (abajo, hacia SW2)",
        f_body,
        (40, 40, 40),
        4,
    )
    separador()

    escribir("3. CONEXION TP4056 Y BATERIA", f_sec, (0, 0, 0), 6)
    escribir(
        "• Pila LiPo (+)   -> TP4056 B+\n"
        "• Pila LiPo (-)   -> TP4056 B-\n"
        "• Cable fino B+   -> pad BAT+ (alimenta R1 220k)\n"
        "• TP4056 OUT+     -> pad OUT+\n"
        "• TP4056 OUT-     -> pad OUT- (tierra comun)",
        f_body,
        espacio=4,
    )
    separador()

    escribir("4. SWITCH SS12D00 (ARRIBA = ENCENDIDO)", f_sec, (15, 110, 45), 6)
    escribir(
        "• Pad SW1 -> pin CENTRAL del switch\n"
        "• Pad SW2 -> pin de ARRIBA del switch\n"
        "  (El pin de abajo queda libre)\n"
        "  Resultado: ARRIBA = ON  |  ABAJO = OFF",
        f_body,
        espacio=4,
    )
    separador()

    escribir("5. SENSOR DE VIBRACION SW-18010P", f_sec, (0, 0, 0), 6)
    escribir(
        "• Una pata  -> pad VIB (IO5, arriba derecha)\n"
        "• Otra pata -> pad GND VIB (abajo izquierda)\n"
        "  (Sin polaridad)",
        f_body,
        espacio=4,
    )
    separador()

    escribir("6. ¿NECESITA RESISTENCIAS EN BOTONES?", f_sec, (15, 70, 140), 6)
    escribir(
        "NO. En tamaxof.ino los pines IO1, IO2, IO3 y IO5\n"
        "activan INPUT_PULLUP interno (tambien en deep sleep)\n"
        "y despiertan en nivel LOW al tocar GND.\n"
        "No pongas pull-down (rompen los botones).",
        f_body,
        espacio=4,
    )
    separador()

    escribir("7. PLANCHADO E IMPRESION LASER", f_sec, (0, 0, 0), 6)
    escribir(
        "• Imprimir hoja_carta_1200dpi.pdf al 100% real\n"
        "  (SIN ajustar a pagina, SIN espejear).\n"
        "• Verificar con regla: barra superior = 100.0 mm.\n"
        "• Separacion minima entre cobres: >= 0.55 mm.\n"
        "• Pistas: 0.75 mm (senal) | 0.9 - 1.0 mm (energia).\n"
        "• Antes de planchar, prueba la pantalla, C3 y\n"
        "  botones encima de una copia en papel blanco.\n"
        "• Zona SW (izq, Y=25..35.6): dejar libre para\n"
        "  el switch SS12D00 y los topes de la carcasa v2.",
        f_body,
        espacio=4,
    )
    separador()

    escribir("8. BARRENOS SUGERIDOS", f_sec, (0, 0, 0), 6)
    escribir(
        "• 0.8 mm: C3 SuperMini (opcional si se suelda al ras)\n"
        "• 0.9 mm: TFT 2.01\", R1/R2, J-3V3\n"
        "• 1.0 mm: Botones, D1, VIB, BAT+, SW1/SW2, OUT+/OUT-",
        f_body,
        espacio=4,
    )

    out = carpeta / "guia_armado.png"
    canvas.save(out)
    return out


def filtrar_errores_botones(errs):
    # las patas "b" de los botones son la misma red por dentro del interruptor
    return [e for e in errs if not ("b toca a" in e or "b se" in e)]


if __name__ == "__main__":
    carpeta = Path(__file__).resolve().parent
    err_050, tam = generar(pl, carpeta)
    err_050 = filtrar_errores_botones(err_050)

    # Revisión estricta de margen para planchado láser (>= 0.55 mm)
    sep_orig = pcb_una_cara.SEP
    try:
        pcb_una_cara.SEP = 0.55
        err_055, _ = revisar(pl)
        err_055 = filtrar_errores_botones(err_055)
    finally:
        pcb_una_cara.SEP = sep_orig

    pdf_carta, n_placas, dim_px = generar_hoja_carta(carpeta)
    guia_path = generar_guia_armado(carpeta)

    print("Barrenos:", tam, "mm")
    print("Revisión 0.50 mm:", "SIN ERRORES" if not err_050 else "\n  " + "\n  ".join(err_050))
    print("Revisión 0.55 mm:", "SIN ERRORES" if not err_055 else "\n  " + "\n  ".join(err_055))
    print(f"Hoja Carta: {n_placas} placas -> {pdf_carta.name} ({dim_px[0]}x{dim_px[1]} px, {pdf_carta.stat().st_size} B)")
    print(f"Guía armada: {guia_path.name} ({guia_path.stat().st_size} B)")
    if err_050 or err_055:
        sys.exit(1)
