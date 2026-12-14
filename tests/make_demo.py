"""Imágenes de demostración (no van al repo): HDR PQ y SDR con transparencia.

uso: python make_demo.py <cjxl> <carpeta de salida>

- hdr-pq.jxl (1920x1080, Rec.2020 PQ, con pérdida -d 1):
  arriba una rampa de luminancia 0 → 1000 nits; en medio barras de color saturado de Rec.2020
  (fuera de sRGB) a 300 nits; abajo parches grises de 100, 203 (blanco de referencia), 400, 1000
  y 4000 nits, y puntos brillantes de 4000 nits.
- alfa.jxl (800x800, sRGB 8 bits con alfa): círculo con borde suave y degradado de alfa.
"""
import os
import subprocess
import sys

import numpy as np

M1, M2 = 2610 / 16384, 2523 / 4096 * 128
C1, C2, C3 = 3424 / 4096, 2413 / 4096 * 32, 2392 / 4096 * 32


def pq(nits):
    y = np.clip(np.asarray(nits, dtype=np.float64) / 10000, 0, 1) ** M1
    return ((C1 + C2 * y) / (1 + C3 * y)) ** M2


def write_pam(path, img, maxval):
    h, w, d = img.shape
    tupl = {3: "RGB", 4: "RGB_ALPHA"}[d]
    dt = ">u2" if maxval > 255 else "u1"
    data = np.round(np.clip(img, 0, 1) * maxval).astype(dt)
    with open(path, "wb") as f:
        f.write(f"P7\nWIDTH {w}\nHEIGHT {h}\nDEPTH {d}\nMAXVAL {maxval}\nTUPLTYPE {tupl}\nENDHDR\n".encode())
        f.write(data.tobytes())


def hdr(w=1920, h=1080):
    nits = np.zeros((h, w, 3))
    # rampa 0 → 1000 nits
    ramp = np.linspace(0, 1000, w)
    nits[60:300] = ramp[None, :, None]
    # barras Rec.2020 saturadas a ~300 nits de luminancia
    bars = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (0, 1, 1), (1, 0, 1), (1, 1, 0)]
    lum = np.array([0.2627, 0.6780, 0.0593])  # coeficientes de Rec.2020
    bw = w // len(bars)
    for i, c in enumerate(bars):
        c = np.array(c, float)
        nits[380:640, i * bw:(i + 1) * bw] = c * (300 / (c @ lum))
    # parches grises
    levels = [100, 203, 400, 1000, 4000]
    pw = w // len(levels)
    for i, n in enumerate(levels):
        nits[720:1020, i * pw + 20:(i + 1) * pw - 20] = n
    # puntos de 4000 nits sobre el parche de 100
    yy, xx = np.mgrid[0:h, 0:w]
    for k in range(5):
        cx, cy = 60 + k * 70, 870
        nits[(xx - cx) ** 2 + (yy - cy) ** 2 < 14 ** 2] = 4000
    return pq(nits)


def alpha(n=800):
    yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n * 2 - 1
    r = np.sqrt(xx ** 2 + yy ** 2)
    a = np.clip((0.9 - r) / 0.02, 0, 1) * np.clip(0.35 + 0.65 * (1 - (yy + 1) / 2), 0, 1)
    rgb = np.stack([0.95 * np.ones_like(r), 0.55 + 0.4 * (xx + 1) / 2, 0.15 + 0.7 * (yy + 1) / 2], -1)
    return np.concatenate([rgb, a[..., None]], -1)


def main():
    exe, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    p = os.path.join(out, "hdr-pq.pam")
    write_pam(p, hdr(), 65535)
    subprocess.run([exe, p, os.path.join(out, "hdr-pq.jxl"), "-d", "1", "--quiet", "-x",
                    "color_space=RGB_D65_202_Rel_PeQ"], check=True)
    os.remove(p)
    p = os.path.join(out, "alfa.pam")
    write_pam(p, alpha(), 255)
    subprocess.run([exe, p, os.path.join(out, "alfa.jxl"), "-d", "0", "--quiet"], check=True)
    os.remove(p)


if __name__ == "__main__":
    main()
