/*
 * JRS_P08GM1SXN: microphone and speaker. majestic has no audio input or output
 * for this SoC, so run both here, inside majestic, which already owns gmlib.
 *
 * Raw PCM, 8000 Hz, mono, signed 16 bit little endian, one client at a time,
 * on 127.0.0.1 only because there is no login:
 *   port 8001  connect and read: microphone
 *   port 8002  connect and write: speaker
 *
 * Object ids, attribute names, sizes and offsets are the ones the vendor's
 * application and libgm.so use; there is no gmlib.h in this tree. Sizes must
 * match the libgm.so on the camera (pif_get_attr_size), not the vendor's.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MIC_PORT	8001
#define SPK_PORT	8002

#define OBJ_FILE	((int)0xfefe0004)
#define OBJ_AU_GRAB	((int)0xfefe0005)
#define OBJ_AU_ENC	((int)0xfefe0006)
#define OBJ_AU_RENDER	((int)0xfefe0007)

#define ATTR_VERSION	52
#define RATE		8000
#define BITS		16
#define MONO		1
#define PCM		1
#define FRAME_SAMPLES	320
#define FRAME_BYTES	(FRAME_SAMPLES * 2)
#define POLL_READ	1

static void *(*new_group)(void);
static int (*delete_group)(void *);
static void *(*new_obj)(int);
static int (*delete_obj)(void *);
static void (*init_attr)(void *, const char *, int, int);
static int (*set_attr)(void *, void *);
static void *(*bind_objs)(void *, void *, void *);
static int (*unbind_objs)(void *);
static int (*apply)(void *);
static int (*poll_fds)(void *, int, int);
static int (*recv_bs)(void *, int);
static int (*send_bs)(void *, int, int);

/* Setup and teardown of the two directions must not overlap. */
static pthread_mutex_t setup_lock = PTHREAD_MUTEX_INITIALIZER;

struct path {
	void *group, *in, *out, *bind;
};

static int resolve(void)
{
	*(void **)&new_group = dlsym(RTLD_DEFAULT, "gm_new_groupfd");
	*(void **)&delete_group = dlsym(RTLD_DEFAULT, "gm_delete_groupfd");
	*(void **)&new_obj = dlsym(RTLD_DEFAULT, "gm_new_obj");
	*(void **)&delete_obj = dlsym(RTLD_DEFAULT, "gm_delete_obj");
	*(void **)&init_attr = dlsym(RTLD_DEFAULT, "gm_init_attr");
	*(void **)&set_attr = dlsym(RTLD_DEFAULT, "gm_set_attr");
	*(void **)&bind_objs = dlsym(RTLD_DEFAULT, "gm_bind");
	*(void **)&unbind_objs = dlsym(RTLD_DEFAULT, "gm_unbind");
	/* Not this library's own gm_apply, which flips the picture. */
	*(void **)&apply = dlsym(RTLD_NEXT, "gm_apply");
	*(void **)&poll_fds = dlsym(RTLD_DEFAULT, "gm_poll");
	*(void **)&recv_bs = dlsym(RTLD_DEFAULT, "gm_recv_multi_bitstreams");
	*(void **)&send_bs = dlsym(RTLD_DEFAULT, "gm_send_multi_bitstreams");
	return new_group && delete_group && new_obj && delete_obj &&
	       init_attr && set_attr && bind_objs && unbind_objs && apply &&
	       poll_fds && recv_bs && send_bs;
}

static void path_close(struct path *p)
{
	pthread_mutex_lock(&setup_lock);
	if (p->bind) {
		unbind_objs(p->bind);
		apply(p->group);
	}
	if (p->in)
		delete_obj(p->in);
	if (p->out)
		delete_obj(p->out);
	if (p->group)
		delete_group(p->group);
	pthread_mutex_unlock(&setup_lock);
	memset(p, 0, sizeof(*p));
}

static int path_open(struct path *p, int mic)
{
	uint32_t in[32] = { 0 }, out[32] = { 0 };
	int ok = 0;

	memset(p, 0, sizeof(*p));
	if (mic) {
		init_attr(in, "gm_audio_grab_attr_t", 68, ATTR_VERSION);
		in[8] = 0;		/* channel */
		in[9] = RATE;
		in[10] = BITS;
		in[11] = MONO;
		init_attr(out, "gm_audio_enc_attr_t", 60, ATTR_VERSION);
		out[8] = PCM;
		out[10] = FRAME_SAMPLES;
	} else {
		init_attr(in, "gm_file_attr_t", 68, ATTR_VERSION);
		in[12] = RATE | (BITS << 16);
		in[13] = MONO;
		init_attr(out, "gm_audio_render_attr_t", 64, ATTR_VERSION);
		out[8] = 0;		/* channel */
		out[9] = PCM;
		out[10] = 1024;		/* samples per block, as the vendor sets */
	}

	pthread_mutex_lock(&setup_lock);
	p->group = new_group();
	p->in = new_obj(mic ? OBJ_AU_GRAB : OBJ_FILE);
	p->out = new_obj(mic ? OBJ_AU_ENC : OBJ_AU_RENDER);
	if (p->group && p->in && p->out &&
	    set_attr(p->in, in) >= 0 && set_attr(p->out, out) >= 0) {
		p->bind = bind_objs(p->group, p->in, p->out);
		ok = p->bind && apply(p->group) >= 0;
	}
	pthread_mutex_unlock(&setup_lock);
	if (!ok) {
		fprintf(stderr, "jrsaudio: could not start the %s\n",
			mic ? "microphone" : "speaker");
		path_close(p);
	}
	return ok;
}

static void mic_client(int fd)
{
	static char pcm[12800];
	struct path p;
	int idle = 0;

	if (!path_open(&p, 1))
		return;
	while (idle < 10) {
		/* gm_pollfd_t: bindfd, event, returned event, length */
		uintptr_t pfd[16] = { (uintptr_t)p.bind, POLL_READ };
		/* gm_enc_multi_bitstream_t: bindfd, buffer, size; length at 5
		 * (8 is the timestamp in this libgm.so), result at 20 */
		uintptr_t bs[64] = { (uintptr_t)p.bind, (uintptr_t)pcm, sizeof(pcm) };

		if (poll_fds(pfd, 1, 500) < 0 || pfd[2] != POLL_READ) {
			idle++;
			usleep(10000);
			continue;
		}
		if (pfd[3] > sizeof(pcm) || recv_bs(bs, 1) < 0 ||
		    (int)bs[20] < 0 || !bs[5] || bs[5] > sizeof(pcm)) {
			idle++;
			usleep(10000);
			continue;
		}
		idle = 0;
		if (send(fd, pcm, bs[5], MSG_NOSIGNAL) < 0)
			break;
	}
	path_close(&p);
}

static void spk_client(int fd)
{
	static char pcm[FRAME_BYTES];
	struct path p;
	int n;

	if (!path_open(&p, 0))
		return;
	for (;;) {
		/* gm_dec_multi_bitstream_t: bindfd, buffer, length */
		uintptr_t bs[64] = { (uintptr_t)p.bind, (uintptr_t)pcm, sizeof(pcm) };

		n = recv(fd, pcm, sizeof(pcm), MSG_WAITALL);
		if (n <= 0)
			break;
		memset(pcm + n, 0, sizeof(pcm) - n);
		if (send_bs(bs, 1, 1200) < 0)
			break;
	}
	usleep(1000000);	/* up to 896 ms is queued: let it finish */
	path_close(&p);
}

static void *serve(void *arg)
{
	int port = (int)(intptr_t)arg, one = 1, s, fd;
	struct sockaddr_in a = {
		.sin_family = AF_INET,
		.sin_port = htons(port),
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK),
	};

	s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (s < 0)
		return NULL;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s, 1) < 0) {
		fprintf(stderr, "jrsaudio: port %d is not available\n", port);
		close(s);
		return NULL;
	}
	for (;;) {
		fd = accept4(s, NULL, NULL, SOCK_CLOEXEC);
		if (fd < 0) {
			usleep(100000);
			continue;
		}
		if (port == MIC_PORT)
			mic_client(fd);
		else
			spk_client(fd);
		close(fd);
	}
	return NULL;
}

/* Called from gm_apply() in jrsflip.c, so only in majestic and after gm_init. */
void jrsaudio_start(void)
{
	static int started;
	pthread_t t;

	if (started)
		return;
	started = 1;
	if (!resolve()) {
		fprintf(stderr, "jrsaudio: gmlib functions are missing\n");
		return;
	}
	if (!pthread_create(&t, NULL, serve, (void *)(intptr_t)MIC_PORT))
		pthread_detach(t);
	if (!pthread_create(&t, NULL, serve, (void *)(intptr_t)SPK_PORT))
		pthread_detach(t);
}
