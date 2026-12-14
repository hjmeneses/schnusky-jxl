# Pruebas / Testing

[Español](#español) · [English](#english)

---

## Español

Cómo se prueba **Schnusky JXL** antes de publicar una versión. Las herramientas y los detalles de cada revisión están en [Schnusky Plugin Tools](https://github.com/hjmeneses/schnusky-plugin-tools).

### 1. Mientras desarrollas

- Formato: clang-format 19.1.1 y gersemi, las mismas versiones que revisa el CI.
- Prueba visual en un OBS portátil aparte: copiar a mano la DLL y `data/`, y comprobar que la DLL sea del commit actual antes de reportar un bug. Nunca en el OBS de uso diario sin cerrarlo antes.

### 2. Antes de subir: gates
El hook `pre-push` corre `plugin-gates.ps1`; si algo falla, el push no sale (`git push --no-verify` para saltarlo).
- **CI y empaquetado:** el Ubuntu del build coincide con el que se empaqueta, `macos-26`, `AUTOMOC_COMPILER_PREDEFINES OFF` si usa Qt, scripts 100755 y `run-*` como symlinks, correo en `buildspec.json`, tags y versión, imágenes del README en git.

### 3. CI
Cada push compila Windows x64, macOS universal y Ubuntu 26.04, y revisa el formato. Si macOS sale *cancelled* sin pasos fallidos, es falta de runners de GitHub: relanzar con `gh run rerun <id> --failed`.

### 4. Prueba de humo en Linux
`plugin-smoke-wsl.ps1 .` baja el paquete de Ubuntu que el CI compiló para el commit actual, lo instala en un OBS 33 de WSL y revisa: cada filtro/fuente se registra, se crea y dibuja; OBS cierra solo en menos de 20 s; no agrega fugas de memoria.

### 5. macOS
Sin prueba en ejecución: solo compila en el CI. Revisar a mano en una Mac cuando cambie algo de interfaz o de gráficos.

### 6. Versión nueva
1. Subir `version` en `buildspec.json`.
2. Gates, CI en verde y prueba de humo en Linux.
3. Prueba visual en el OBS portátil.
4. Tag `X.Y.Z`: el CI crea el release con `.zip`, `.pkg`, `.deb` y el código fuente.
5. Notas bilingües en el release.

### Lo propio de este plugin
**Decodificador sin OBS** (también corre en el CI, en Windows, macOS y Ubuntu):

```sh
cmake -S tests -B build_tests
cmake --build build_tests --config Release
ctest --test-dir build_tests -C Release
```

`jxl-tests` decodifica los archivos de `tests/data` (hechos con `make_data.py` y `cjxl`, sin pérdida) y compara con valores calculados a mano: PQ de 100, 203, 1000 y 4000 nits; HLG al 75 % = 203 nits en una pantalla de 1000; gris sRGB 128 y su alfa premultiplicado; rojo de Display P3 fuera de sRGB. `jxl-probe archivo.jxl x y` muestra lo que recibiría OBS en cualquier píxel.

**Prueba visual:** `make_demo.py` genera una imagen HDR PQ (rampa 0–1000 nits, barras Rec.2020, parches de 100 a 4000 nits) y una SDR con alfa. Revisar en un canvas SDR y en uno HDR (Rec. 2100 PQ).

**Prueba de humo:**
- fuente `schnusky_jxl_source`
---

## English

How **Schnusky JXL** is tested before a release. The tools and the details of each check live in [Schnusky Plugin Tools](https://github.com/hjmeneses/schnusky-plugin-tools).

### 1. While developing

- Formatting: clang-format 19.1.1 and gersemi, the same versions CI checks.
- Visual test in a separate portable OBS: copy the DLL and `data/` by hand, and make sure the DLL is from the current commit before reporting a bug. Never in the everyday OBS without closing it first.

### 2. Before pushing: gates
The `pre-push` hook runs `plugin-gates.ps1`; if anything fails, the push is blocked (`git push --no-verify` to skip).
- **CI and packaging:** the build's Ubuntu matches the packaged one, `macos-26`, `AUTOMOC_COMPILER_PREDEFINES OFF` with Qt, scripts 100755 and `run-*` as symlinks, an email in `buildspec.json`, tags and version, README images tracked.

### 3. CI
Every push builds Windows x64, macOS universal and Ubuntu 26.04, and checks formatting. If macOS ends *cancelled* with no failed step, GitHub ran out of runners: rerun with `gh run rerun <id> --failed`.

### 4. Linux smoke test
`plugin-smoke-wsl.ps1 .` downloads the Ubuntu package CI built for the current commit, installs it in a WSL OBS 33 and checks: every filter/source registers, can be created and draws; OBS quits on its own within 20 s; no extra memory leaks.

### 5. macOS
No runtime test: it only builds in CI. Check by hand on a Mac when UI or graphics code changes.

### 6. New release
1. Bump `version` in `buildspec.json`.
2. Gates, green CI and the Linux smoke test.
3. Visual test in the portable OBS.
4. Tag `X.Y.Z`: CI creates the release with `.zip`, `.pkg`, `.deb` and the source.
5. Bilingual release notes.

### Specific to this plugin
**Decoder without OBS** (also runs in CI, on Windows, macOS and Ubuntu):

```sh
cmake -S tests -B build_tests
cmake --build build_tests --config Release
ctest --test-dir build_tests -C Release
```

`jxl-tests` decodes the files in `tests/data` (made with `make_data.py` and `cjxl`, lossless) and compares them with hand-computed values: PQ at 100, 203, 1000 and 4000 nits; HLG at 75 % = 203 nits on a 1000-nit display; sRGB gray 128 and its premultiplied alpha; a Display P3 red outside sRGB. `jxl-probe file.jxl x y` shows what OBS would get at any pixel.

**Visual test:** `make_demo.py` makes an HDR PQ image (0–1000 nit ramp, Rec.2020 bars, patches from 100 to 4000 nits) and an SDR one with alpha. Check on an SDR canvas and on an HDR one (Rec. 2100 PQ).

**Smoke test:**
- source `schnusky_jxl_source`