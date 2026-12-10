# =============================================================================
#  H2: wspolny uklad pulpitu ER75 (kabina A) - uzywany przez generator tekstur (PIL)
#  i przez budowe geometrii w Blenderze. Czysty Python (bez bpy).
#  Panele: wspolrzedne (a, b) w metrach: a = w prawo wzdluz gornej krawedzi panelu,
#  b = w dol po panelu od gornej krawedzi. Polki: wspolrzedne swiata Blendera (x, y).
#  Kabina A: przod = -X, prawa reka maszynisty = +Y, podloga Z = 1.12.
# =============================================================================
import math

ZF = 1.12
EYE = (-34.86, 0.0, ZF + 1.23)

# ---------------------------------------------------------------- panele pionowe
PANELS = {
    # srodkowy: TFT1, predkosciomierz, manometry, wskazniki krawedziowe (nachylenie 62 st.)
    "C": dict(W=0.96, H=0.38, poly=[(0, 0), (0.96, 0), (0.96, 0.38), (0.42, 0.30), (0, 0.30)],
              tex="H2_panel_srodek", px=(2048, 811)),
    # prawe skrzydlo: TFT2 PIXY + kasety (obrot 40 st., nachylenie 65 st.)
    "R": dict(W=0.665, H=0.355, poly=[(0, 0), (0.665, 0), (0.665, 0.24), (0.632, 0.355), (0, 0.355)],
              tex="H2_panel_prawy", px=(1536, 820)),
    # lewe skrzydlo: terminal PIS, radio, STADLER (obrot 30 st., nachylenie 75 st.)
    "L": dict(W=0.82, H=0.315, poly=[(0, 0), (0.82, 0), (0.82, 0.315), (0.06, 0.315), (0, 0.245)],
              tex="H2_panel_lewy", px=(1792, 688)),
}

# ---------------------------------------------------------------- atlas klawiszy (16 x 16 komorek po 128 px)
# nazwa -> (tlo RGB, symbol, kolor symbolu, swieci(0..1))
# symbol: tekst (DejaVu) albo "@nazwa" = piktogram rysowany
KEYS = {}
def _k(name, bg, sym="", fg=(20, 20, 20), lit=0.0, size=0.55):
    KEYS[name] = dict(bg=bg, sym=sym, fg=fg, lit=lit, size=size)

OR = (236, 132, 40); ORL = (250, 170, 70); RD = (200, 30, 34); RDD = (150, 26, 30); GN = (40, 160, 72)
WH = (226, 226, 220); GY = (88, 90, 96); BK = (26, 27, 30); YE = (244, 196, 36); PK = (214, 96, 128)
BL = (40, 86, 190); BR = (150, 92, 48); PU = (124, 52, 168); SA = (236, 120, 96); DG = (34, 92, 50)
# lewa kaseta (polka lewa), rzad tylny i przedni
_k("pant_gora", WH, "@panto_up", BK)
_k("pant_dol", RD, "@panto_down", WH)
_k("lw_zal", GN, "@ws_on", WH)
_k("lw_wyl", RD, "@ws_off", WH)
_k("przetw", BL, "@conv", WH)
_k("sprez", WH, "@compr", BK)
_k("ham_post", RD, "@park", WH, lit=0.9)
_k("drzwi_l", WH, "@door_l", BK)
_k("piasek", WH, "@sand", BK)
_k("drzwi_zam", RDD, "@door_close", WH)
_k("test_lamp", GY, "@lamp", WH)
_k("pusty", (40, 41, 45), "", WH)
# srodkowy panel: kolumna 5, blok 2x3, 3 czerwone
_k("c_awaria", RD, "@bell", WH, lit=0.25)
_k("c_kasuj", WH, "@reset", BK)
_k("c_ogrz", PK, "@heat", WH)
_k("c_klima", PK, "@fan", WH)
_k("c_odm", SA, "@snow", WH, lit=0.8)
_k("c_y1", ORL, "@warn", BK, lit=0.9)
_k("c_p1", PK, "@pant_sym", WH)
_k("c_g1", (205, 205, 200), "@lamp", BK)
_k("c_b1", BR, "@brake", WH)
_k("c_o1", OR, "@sand", BK, lit=0.4)
_k("c_r1", RD, "SHP", WH, size=0.34)
_k("c_r2", RD, "CA", WH, size=0.38)
_k("c_r3", RD, "RS", WH, size=0.38)
# prawy panel: kasety
_k("r_wyc1", OR, "@wiper", BK, lit=0.8)
_k("r_wyc2", OR, "@washer", BK, lit=0.8)
_k("r_wyc3", OR, "@wiper2", BK, lit=0.8)
_k("r_szyba1", WH, "@heat_ws", BK)
_k("r_szyba2", WH, "@heat_mir", BK)
_k("ws_zal", GN, "@ws_on", WH, lit=0.35)
_k("ws_wyl", RD, "@ws_off", WH, lit=0.35)
_k("r_tri", OR, "@warn", BK, lit=0.9)
_k("r_d", OR, "@d_circ", BK, lit=0.6)
_k("r_o", YE, "@o_circ", BK, lit=0.5)
_k("r_door", DG, "@door_l", WH)
_k("r_horn_x", PK, "@horn_x", BK)
_k("r_t", RD, "@t_sym", WH, lit=0.5)
_k("r_dg", DG, "@brake", WH)
_k("r_p", PU, "P", WH, lit=0.5, size=0.5)
_k("r_res", GY, "R", WH, size=0.5)
_k("r_x", GY, "@ws_off", WH)
_k("drzwi_p", WH, "@door_r", BK)
_k("drzwi_p_zam", RDD, "@door_close", WH)
# klawisze TFT (membranowe: czarne z bialym obrysem)
for s in ["●●", "@talk", "i", "△", "", "V>0", "V=0", "☀", "◐", "F", "C", "↑", "↓", "E", "●", "1", "2", "3", "4", "5",
          "6", "7", "8", "9", "0", "@home", "@train", "@list", "⚙", "◀", "▶", "@brake"]:
    _k("tft_" + s.replace("@", "s_"), BK, s, (235, 235, 235), size=0.45 if len(s) <= 2 else 0.30)
# klawiatura terminala PIS i radia
for s in "1234567890":
    _k("pis_" + s, (20, 22, 26), s, (230, 230, 230), size=0.62)
_k("pis_blue", (40, 92, 200), "", WH)
_k("pis_flag", (40, 92, 200), "@flag", WH)
_k("pis_moon", (40, 92, 200), "◐", WH, size=0.5)
_k("pis_i", (40, 92, 200), "i", WH, size=0.55)
_k("pis_ent", (40, 92, 200), "E↵", WH, size=0.36)
_k("pis_back", (40, 92, 200), "←", WH, size=0.55)
_k("pis_esc", (30, 32, 36), "Esc", WH, size=0.40)
_k("pis_clear", (30, 32, 36), "Clear", WH, size=0.30)
for s in "1234567890*#":
    _k("rad_" + s, (36, 38, 42), s, (225, 225, 225), size=0.55)
_k("rad_red", (190, 30, 30), "", WH)
_k("rad_x", (36, 38, 42), "✕", (230, 60, 60), size=0.5)
_k("rad_ok", (36, 38, 42), "✓", (80, 200, 90), size=0.5)
_k("rad_btn", (36, 38, 42), "", WH)
_k("czuwak", YE, "", BK)

KEY_ORDER = list(KEYS.keys())
ATLAS_N = 16          # komorek w rzedzie
ATLAS_PX = 2048

def key_cell(name):
    """(u0, v0, u1, v1) komorki w atlasie (v w gore, jak w Blenderze)"""
    i = KEY_ORDER.index(name)
    cx, cy = i % ATLAS_N, i // ATLAS_N
    s = 1.0 / ATLAS_N
    return (cx * s, 1.0 - (cy + 1) * s, (cx + 1) * s, 1.0 - cy * s)

# ---------------------------------------------------------------- elementy na panelach (a, b w m)
# panel C (srodkowy)
TFT1 = dict(a0=0.012, a1=0.292, b0=0.022, b1=0.268)              # obudowa
TFT1_SCR = dict(ac=0.150, bc=0.130, w=0.2112, h=0.1584)           # 10.4" 4:3
TFT1_KEYS_L = [("tft_s_home", 0.0265, 0.062 + 0.026 * i) for i in range(1)] + \
              [(k, 0.0265, 0.062 + 0.026 * i) for i, k in enumerate(["tft_s_home", "tft_s_train", "tft_s_list", "tft_⚙", "tft_s_brake", "tft_◀"])][1:]
TFT1_KEYS_L = [(k, 0.0265, 0.064 + 0.0265 * i) for i, k in enumerate(["tft_s_home", "tft_s_train", "tft_s_list", "tft_⚙", "tft_s_brake", "tft_◀"])]
TFT1_KEYS_R = [(k, 0.2735, 0.064 + 0.0265 * i) for i, k in enumerate(["tft_C", "tft_↑", "tft_↓", "tft_E", "tft_▶", "tft_●"])]
C_COL5 = [("c_awaria", 0.3155, 0.060), ("c_kasuj", 0.3155, 0.090), ("c_ogrz", 0.3155, 0.120),
          ("c_klima", 0.3155, 0.150), ("c_odm", 0.3155, 0.180)]
SPD = dict(a0=0.336, a1=0.516, b0=0.026, b1=0.210, ac=0.426, bc=0.106, r=0.066)  # obudowa kwadratowa, tarcza
SPD_LAMPS = [("lamp_r", 0.372, 0.190), ("lamp_y", 0.398, 0.190), ("lcd", 0.426, 0.190), ("lamp_g", 0.454, 0.190), ("lamp_r", 0.480, 0.190)]
C_BLOCK = [("c_y1", 0.360, 0.236), ("c_p1", 0.398, 0.236), ("pusty", 0.436, 0.236),
           ("c_g1", 0.360, 0.270), ("c_b1", 0.398, 0.270), ("c_o1", 0.436, 0.270)]
C_RED3 = [("c_r1", 0.553, 0.246), ("c_r2", 0.600, 0.252), ("c_r3", 0.647, 0.258)]
GAUGE_PG = dict(ac=0.740, bc=0.118, r=0.056)       # manometr podwojny PG/ZG
GAUGE_CH = dict(ac=0.880, bc=0.128, r=0.056)       # manometr CH
EDGE_KV = dict(a0=0.700, a1=0.784, b0=0.212, b1=0.346)
EDGE_A = dict(a0=0.796, a1=0.880, b0=0.220, b1=0.354)
LABEL_ER = dict(a=0.600, b=0.080)                  # nadruk "ER 06"
STICKER_P = dict(a0=0.775, a1=0.905, b0=0.012, b1=0.040)  # naklejka p max

# panel R (prawe skrzydlo)
TFT2 = dict(a0=0.004, a1=0.343, b0=0.022, b1=0.316)
TFT2_SCR = dict(ac=0.170, bc=0.166, w=0.2112, h=0.1584)
TFT2_KEYS_T = [(k, 0.052 + 0.0262 * i, 0.054) for i, k in enumerate(["tft_●●", "tft_s_talk", "tft_i", "tft_△", "tft_", "tft_V>0", "tft_V=0", "tft_☀", "tft_◐", "tft_F"])]
TFT2_KEYS_B = [(k, 0.052 + 0.0262 * i, 0.281) for i, k in enumerate(["tft_1", "tft_2", "tft_3", "tft_4", "tft_5", "tft_6", "tft_7", "tft_8", "tft_9", "tft_0"])]
TFT2_KEYS_R = [(k, 0.312, 0.094 + 0.0262 * i) for i, k in enumerate(["tft_C", "tft_↑", "tft_↓", "tft_E", "tft_●"])]
R_CAS1 = dict(a0=0.362, a1=0.478, b0=0.016, b1=0.144)   # kaseta 3x4 gorna
R_CAS1_KEYS = [["r_wyc1", "r_wyc2", "r_wyc3"], ["pusty", "pusty", "pusty"], ["pusty", "pusty", "pusty"], ["ws_zal", "ws_wyl", "pusty"]]
R_CAS2 = dict(a0=0.496, a1=0.574, b0=0.016, b1=0.080)   # kaseta 2x2
R_CAS2_KEYS = [["r_szyba1", "r_szyba2"], ["pusty", "pusty"]]
R_CAS3 = dict(a0=0.362, a1=0.478, b0=0.182, b1=0.310)   # kaseta 3x4 dolna
R_CAS3_KEYS = [["r_tri", "pusty", "pusty"], ["pusty", "r_d", "pusty"], ["r_o", "r_door", "r_horn_x"], ["r_t", "r_dg", "r_p"]]
R_THERMO = dict(a=0.531, b=0.128, r=0.022)
R_MANUAL = dict(a=0.628, b=0.126, r=0.014)
R_FAN = dict(a=0.518, b=0.205)
R_BAT = dict(a=0.606, b=0.212)                     # CTL_Bateria (przelacznik dzwigienkowy)
R_RESET = [("r_res", 0.640, 0.198), ("r_x", 0.640, 0.232)]

# panel L (lewe skrzydlo)
PIS = dict(a0=0.024, a1=0.330, b0=0.030, b1=0.172)
PIS_SCR = dict(a0=0.146, a1=0.268, b0=0.046, b1=0.140)
PIS_KEYS = [[("pis_1", 0), ("pis_2", 0), ("pis_3", 0), ("pis_blue", 1)],
            [("pis_4", 0), ("pis_5", 0), ("pis_6", 0), ("pis_blue", 1)],
            [("pis_7", 0), ("pis_8", 0), ("pis_9", 0), ("pis_blue", 1)],
            [("pis_flag", 0), ("pis_0", 0), ("pis_back", 0), ("pis_blue", 1)],
            [("pis_moon", 0), ("pis_i", 0), ("pis_ent", 0), ("pis_blue", 1)]]
HOOK = dict(a=0.385, b=0.060)
RADIO = dict(a0=0.432, a1=0.632, b0=0.034, b1=0.138)
STADLER = dict(a0=0.070, a1=0.400, b0=0.205, b1=0.262)

# ---------------------------------------------------------------- polki (x, y swiata, kabina A)
SHELF_L_Z = (1.938, 1.915)     # z przy tylnej krawedzi (x=-35.90) i przy przedniej (x=-35.15)
SHELF_R_Z = (1.915, 1.895)
SHELF_X = (-35.90, -35.15)
def zshelf(x, zz):
    t = (x - SHELF_X[0]) / (SHELF_X[1] - SHELF_X[0])
    return zz[0] + (zz[1] - zz[0]) * t

# lewa polka
L_CASSETTE = dict(x=-35.670, y=-0.470, rows=[  # rzad tylny (x=-35.685) i przedni (x=-35.655)
    [("pant_gora", "CTL_PantografGora"), ("pant_dol", "CTL_PantografDol"), ("piasek", None), ("test_lamp", None),
     ("przetw", "CTL_Przetwornica"), ("sprez", "CTL_Sprezarka")],
    [("ham_post", "CTL_HamPostojowy"), ("drzwi_l", "CTL_DrzwiL"), ("pusty", None), ("drzwi_zam", "CTL_DrzwiZamknij"),
     ("pusty", None), ("pusty", None)]])
L_MUSHROOM = (-35.742, -0.615)        # CTL_Czuwak (zolty grzybek z kolnierzem)
L_TOGGLE = (-35.780, -0.565)          # CTL_Oswietlenie
L_ROTARY = (-35.700, -0.725)          # CTL_Swiatla
L_MIC = (-35.845, -0.455)             # gesia szyja mikrofonu
L_BALL = (-35.540, -0.560)            # dzwignia hamulca dodatkowego z kula (statyczna)
# prawa polka
R_KEY = (-35.660, 0.600)              # CTL_KluczKabiny
R_LEV1 = (-35.570, 0.720)             # CTL_Kierunek
R_LEV2 = (-35.450, 0.860)             # CTL_Wycieraczki
R_JOY = (-35.360, 0.660)              # CTL_Syrena (dzwignia syreny)
R_SLOT = (-35.735, 0.500)             # mala pionowa dzwignia w szczelinie (statyczna)
R_MC = (-35.520, 0.370)               # CTL_Nastawnik
R_DOORS = (-35.250, 1.090)            # mini-kaseta: CTL_DrzwiP + zamkniecie prawe
# obrys podlokietnika nastawnika (x, y)
PAD_R = [(-35.665, 0.285), (-35.400, 0.275), (-35.215, 0.300), (-35.175, 0.380), (-35.190, 0.520),
         (-35.300, 0.565), (-35.560, 0.560), (-35.665, 0.520)]
PAD_L = [(-35.500, -0.360), (-35.330, -0.360), (-35.255, -0.420), (-35.235, -0.600), (-35.260, -0.735),
         (-35.380, -0.750), (-35.450, -0.640), (-35.480, -0.470)]

# rama tekstur polek (px na metr) i zakres
SHELF_TEX = {
    "L": dict(x0=-35.96, x1=-35.08, y0=-1.34, y1=-0.30, ppm=1250, tex="H2_polka_lewa"),
    "R": dict(x0=-35.96, x1=-35.06, y0=0.26, y1=1.34, ppm=1250, tex="H2_polka_prawa"),
}
def shelf_px(side, x, y):
    t = SHELF_TEX[side]
    return ((y - t["y0"]) * t["ppm"], (x - t["x0"]) * t["ppm"])
def shelf_size(side):
    t = SHELF_TEX[side]
    return (int(round((t["y1"] - t["y0"]) * t["ppm"])), int(round((t["x1"] - t["x0"]) * t["ppm"])))
