/* Pruebas del decodificador: conversión a half y, más abajo, archivos de tests/data. */

#include "jxl-decode.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, ...)                                  \
	do {                                              \
		if (!(cond)) {                            \
			failures++;                       \
			printf("FALLA %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__);              \
			printf("\n");                     \
		}                                         \
	} while (0)

static void test_half(void)
{
	CHECK(sjxl_half_from_float(0.0f) == 0x0000, "0");
	CHECK(sjxl_half_from_float(-0.0f) == 0x8000, "-0");
	CHECK(sjxl_half_from_float(1.0f) == 0x3c00, "1");
	CHECK(sjxl_half_from_float(-2.0f) == 0xc000, "-2");
	CHECK(sjxl_half_from_float(0.5f) == 0x3800, "0.5");
	CHECK(sjxl_half_from_float(65504.0f) == 0x7bff, "max");
	CHECK(sjxl_half_from_float(1e9f) == 0x7bff, "satura");
	CHECK(sjxl_half_from_float(INFINITY) == 0x7bff, "inf");
	CHECK(sjxl_half_from_float(NAN) == 0x0000, "nan");
	CHECK(sjxl_half_from_float(5.9604645e-8f) == 0x0001, "subnormal mínimo");
	CHECK(sjxl_half_from_float(6.1035156e-5f) == 0x0400, "normal mínimo");
	/* 1 + 2^-11 está justo a la mitad entre 1 y 1+2^-10: redondea al par (1) */
	CHECK(sjxl_half_from_float(1.00048828125f) == 0x3c00, "par");
	CHECK(sjxl_half_from_float(1.00146484375f) == 0x3c02, "par arriba");

	/* ida y vuelta: todos los half finitos */
	for (uint32_t h = 0; h < 0x10000u; h++) {
		if (((h >> 10) & 0x1fu) == 31)
			continue;
		const float f = sjxl_float_from_half((uint16_t)h);
		const uint16_t back = sjxl_half_from_float(f);
		CHECK(back == h || (f == 0.0f && (back & 0x7fffu) == 0), "ida y vuelta 0x%04x -> %g -> 0x%04x", h,
		      (double)f, back);
		if (failures > 20)
			return;
	}
}

static float px(const struct sjxl_image *img, unsigned x, unsigned y, int c)
{
	return sjxl_float_from_half(img->pixels[((size_t)y * img->width + x) * 4 + c]);
}

/* tolerancia relativa: half tiene ~3 cifras decimales */
static int near_rel(float got, float want, float tol)
{
	return fabsf(got - want) <= tol * fmaxf(fabsf(want), 1e-3f);
}

static int load(const char *name, struct sjxl_image *img)
{
	char path[1024], err[256] = "";
	snprintf(path, sizeof(path), "%s/%s", SJXL_TEST_DATA, name);
	if (!sjxl_decode_file(path, img, err, sizeof(err))) {
		failures++;
		printf("FALLA: %s: %s\n", name, err);
		return 0;
	}
	return 1;
}

static void test_pq(void)
{
	struct sjxl_image img;
	if (!load("pq.jxl", &img))
		return;
	CHECK(img.hdr && img.transfer == SJXL_TRANSFER_PQ, "pq: HDR PQ");
	const float nits[] = {100.0f, 203.0f, 1000.0f, 4000.0f};
	for (unsigned i = 0; i < 4; i++) {
		const float got = px(&img, i * 8 + 4, 4, 1) * 80.0f;
		CHECK(near_rel(got, nits[i], 0.003f), "pq: parche %u: %.2f nits, se esperaba %.0f", i, (double)got,
		      (double)nits[i]);
	}
	CHECK(near_rel(img.peak_nits, 4000.0f, 0.003f), "pq: pico %.1f", (double)img.peak_nits);
	sjxl_image_free(&img);
}

static void test_hlg(void)
{
	struct sjxl_image img;
	if (!load("hlg.jxl", &img))
		return;
	CHECK(img.hdr && img.transfer == SJXL_TRANSFER_HLG, "hlg: HDR HLG");
	/* BT.2100 con pantalla de 1000 nits: señal 0.75 = 203 nits; 1.0 = 1000 nits */
	CHECK(near_rel(px(&img, 4, 4, 1) * 80.0f, 203.0f, 0.005f), "hlg: 0.75 -> %.1f nits",
	      (double)(px(&img, 4, 4, 1) * 80.0f));
	CHECK(near_rel(px(&img, 12, 4, 1) * 80.0f, 1000.0f, 0.005f), "hlg: 1.0 -> %.1f nits",
	      (double)(px(&img, 12, 4, 1) * 80.0f));
	sjxl_image_free(&img);
}

static void test_srgb_alpha(void)
{
	struct sjxl_image img;
	if (!load("srgb-alpha.jxl", &img))
		return;
	CHECK(!img.hdr && img.has_alpha, "srgb-alpha: SDR con alfa");
	const float lin = 0.2158605f; /* sRGB 128/255 en lineal */
	CHECK(near_rel(px(&img, 4, 4, 0), lin, 0.002f), "srgb: gris %.5f", (double)px(&img, 4, 4, 0));
	CHECK(near_rel(px(&img, 4, 4, 3), 1.0f, 0.001f), "srgb: alfa 1");
	/* premultiplicado en lineal */
	CHECK(near_rel(px(&img, 12, 4, 3), 128.0f / 255.0f, 0.002f), "srgb: alfa 128");
	CHECK(near_rel(px(&img, 12, 4, 0), lin * 128.0f / 255.0f, 0.003f), "srgb: premultiplicado %.5f",
	      (double)px(&img, 12, 4, 0));
	sjxl_image_free(&img);
}

static void test_p3(void)
{
	struct sjxl_image img;
	if (!load("p3.jxl", &img))
		return;
	/* rojo puro de Display P3 en Rec.709 lineal: fuera de gama, G y B negativos */
	CHECK(near_rel(px(&img, 4, 4, 0), 1.2249f, 0.003f), "p3: R %.4f", (double)px(&img, 4, 4, 0));
	CHECK(near_rel(px(&img, 4, 4, 1), -0.0420f, 0.02f), "p3: G %.4f", (double)px(&img, 4, 4, 1));
	CHECK(near_rel(px(&img, 4, 4, 2), -0.0197f, 0.02f), "p3: B %.4f", (double)px(&img, 4, 4, 2));
	sjxl_image_free(&img);
}

static void test_errors(void)
{
	struct sjxl_image img;
	char err[256] = "";
	const uint8_t png[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
	CHECK(!sjxl_decode_memory(png, sizeof(png), &img, err, sizeof(err)) && img.pixels == NULL, "un PNG no es JXL");
	const uint8_t cut[] = {0xff, 0x0a, 0x00};
	CHECK(!sjxl_decode_memory(cut, sizeof(cut), &img, err, sizeof(err)) && img.pixels == NULL,
	      "codestream truncado");
	CHECK(!sjxl_decode_file(SJXL_TEST_DATA "/no-existe.jxl", &img, err, sizeof(err)), "archivo inexistente");
}

int main(void)
{
	test_half();
	test_pq();
	test_hlg();
	test_srgb_alpha();
	test_p3();
	test_errors();
	if (failures)
		printf("%d fallas\n", failures);
	else
		printf("todo bien\n");
	return failures ? 1 : 0;
}
