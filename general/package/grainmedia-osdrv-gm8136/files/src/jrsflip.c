/*
 * JRS_P08GM1SXN: the sensor is mounted so that the picture comes out mirrored,
 * and the sensor's own mirror gives a purple line and noise. Flip horizontally
 * in the capture unit instead, as the vendor firmware does. Preloaded into
 * majestic, which has no working mirror setting on this SoC.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>

void jrsaudio_start(void);	/* jrsaudio.c */

#define CAP_FLIP_H 2	/* 0 none, 1 vertical, 2 horizontal, 3 both */

int gm_apply(void *group)
{
	static int (*apply)(void *);
	static int (*set_flip)(int, int);
	int rc;

	if (!apply) {
		apply = (int (*)(void *))dlsym(RTLD_NEXT, "gm_apply");
		set_flip = (int (*)(int, int))dlsym(RTLD_DEFAULT, "pif_set_cap_flip");
	}
	if (!apply)
		return -1;
	rc = apply(group);
	if (rc >= 0 && (!set_flip || set_flip(0, CAP_FLIP_H) < 0))
		fprintf(stderr, "jrsflip: could not flip the capture channel\n");
	if (rc >= 0)
		jrsaudio_start();
	return rc;
}
