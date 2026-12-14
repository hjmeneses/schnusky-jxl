"""Genera las imágenes de prueba de tests/data con cjxl (libjxl).

uso: python make_data.py <ruta de cjxl>

Cada imagen es una fila de parches grises de 8x8 con valores conocidos, codificada sin pérdida
(-d 0) para que el valor esperado sea exacto:

- pq.jxl:   Rec.2020 PQ; parches de 100, 203, 1000 y 4000 nits.
- hlg.jxl:  Rec.2020 HLG; señal 0.75 (blanco de referencia: ~203 nits en pantalla de 1000) y 1.0.
- srgb-alpha.jxl: sRGB de 8 bits con alfa; gris 128 con alfa 255 y 128.
- p3.jxl:   Display P3 sRGB-transfer, rojo puro (fuera de sRGB: debe dar un valor negativo en G/B).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data")
P = 8  # lado de cada parche


def pq_encode(nits):
    m1, m2 = 2610 / 16384, 2523 / 4096 * 128
    c1, c2, c3 = 3424 / 4096, 2413 / 4096 * 32, 2392 / 4096 * 32
    y = (nits / 10000) ** m1
    return ((c1 + c2 * y) / (1 + c3 * y)) ** m2


def write_pam(path, patches, maxval, alpha=False):
    """patches: lista de (r, g, b[, a]) en 0..1"""
    w, h = P * len(patches), P
    depth = 4 if alpha else 3
    tupl = "RGB_ALPHA" if alpha else "RGB"
    nbytes = 2 if maxval > 255 else 1
    row = bytearray()
    for px in patches:
        vals = [round(v * maxval) for v in px[:depth]]
        cell = b"".join(v.to_bytes(nbytes, "big") for v in vals)
        row += cell * P
    with open(path, "wb") as f:
        f.write(f"P7\nWIDTH {w}\nHEIGHT {h}\nDEPTH {depth}\nMAXVAL {maxval}\nTUPLTYPE {tupl}\nENDHDR\n".encode())
        f.write(bytes(row) * h)


def cjxl(exe, src, dst, color_space=None):
    cmd = [exe, src, dst, "-d", "0", "--quiet"]
    if color_space:
        cmd += ["-x", f"color_space={color_space}"]
    subprocess.run(cmd, check=True)
    os.remove(src)


def main():
    exe = sys.argv[1]
    os.makedirs(DATA, exist_ok=True)

    pq = [pq_encode(n) for n in (100, 203, 1000, 4000)]
    write_pam(os.path.join(DATA, "pq.pam"), [(v, v, v) for v in pq], 65535)
    cjxl(exe, os.path.join(DATA, "pq.pam"), os.path.join(DATA, "pq.jxl"), "RGB_D65_202_Rel_PeQ")

    write_pam(os.path.join(DATA, "hlg.pam"), [(0.75, 0.75, 0.75), (1.0, 1.0, 1.0)], 65535)
    cjxl(exe, os.path.join(DATA, "hlg.pam"), os.path.join(DATA, "hlg.jxl"), "RGB_D65_202_Rel_HLG")

    g = 128 / 255
    write_pam(os.path.join(DATA, "srgb-alpha.pam"), [(g, g, g, 1.0), (g, g, g, 128 / 255)], 255, alpha=True)
    cjxl(exe, os.path.join(DATA, "srgb-alpha.pam"), os.path.join(DATA, "srgb-alpha.jxl"))

    write_pam(os.path.join(DATA, "p3.pam"), [(1.0, 0.0, 0.0)], 255)
    cjxl(exe, os.path.join(DATA, "p3.pam"), os.path.join(DATA, "p3.jxl"), "RGB_D65_DCI_Rel_SRG")

    for name in sorted(os.listdir(DATA)):
        print(name, os.path.getsize(os.path.join(DATA, name)))


if __name__ == "__main__":
    main()
