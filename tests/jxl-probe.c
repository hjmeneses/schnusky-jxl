/*
 * jxl-probe: decodifica un .jxl como lo hace la fuente y muestra lo que OBS recibiría.
 *
 * Uso: jxl-probe archivo.jxl [x y ...]
 *   Imprime tamaño, transferencia, si es HDR, intensity_target, pico en nits y el valor
 *   (half → float, ya escalado y premultiplicado) de los píxeles pedidos.
 */

#include "jxl-decode.h"

#include <stdio.h>
#include <stdlib.h>

static const char *transfer_name(enum sjxl_transfer t)
{
	switch (t) {
	case SJXL_TRANSFER_PQ:
		return "PQ";
	case SJXL_TRANSFER_HLG:
		return "HLG";
	default:
		return "SDR";
	}
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "uso: jxl-probe archivo.jxl [x y ...]\n");
		return 2;
	}
	struct sjxl_image img;
	char err[256] = "";
	if (!sjxl_decode_file(argv[1], &img, err, sizeof(err))) {
		fprintf(stderr, "error: %s\n", err);
		return 1;
	}
	printf("libjxl %s\n", sjxl_library_version());
	printf("%ux%u  %u bits  alfa=%d  animada=%d  icc_only=%d\n", img.width, img.height, img.bits_per_sample,
	       img.has_alpha, img.animated, img.icc_only);
	printf("transfer=%s  hdr=%d  intensity_target=%.1f  espacio OBS=%s\n", transfer_name(img.transfer), img.hdr,
	       img.intensity_target, img.hdr ? "GS_CS_709_SCRGB" : "GS_CS_SRGB_16F");
	if (img.hdr)
		printf("pico=%.1f nits\n", img.peak_nits);
	for (int i = 2; i + 1 < argc; i += 2) {
		unsigned x = (unsigned)atoi(argv[i]), y = (unsigned)atoi(argv[i + 1]);
		if (x >= img.width || y >= img.height)
			continue;
		const uint16_t *p = img.pixels + ((size_t)y * img.width + x) * 4;
		float v[4];
		for (int c = 0; c < 4; c++)
			v[c] = sjxl_float_from_half(p[c]);
		printf("(%u,%u) = %.5f %.5f %.5f a=%.4f", x, y, v[0], v[1], v[2], v[3]);
		if (img.hdr)
			printf("  -> %.1f %.1f %.1f nits", v[0] * 80, v[1] * 80, v[2] * 80);
		printf("\n");
	}
	sjxl_image_free(&img);
	return 0;
}
