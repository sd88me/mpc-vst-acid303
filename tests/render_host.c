/* Plays fixed note and knob sequences on a VST2 build and writes the left channel (float32), to compare the port with
 * the released 1.0.2 binary (tests/compare_release.sh):  render_host <plugin.so> <out dir>
 * Everything happens on 128-frame block boundaries, where 1.0.2 (MIDI applied at block start) and the port agree on
 * timing. Notes leave a gap or overlap (a slide); one sequence has back-to-back notes, where the port differs. */
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct AEffect AEffect;
typedef intptr_t (*audioMasterCallback)(AEffect *, int32_t, int32_t, intptr_t, void *, float);
struct AEffect {
	int32_t magic;
	intptr_t (*dispatcher)(AEffect *, int32_t, int32_t, intptr_t, void *, float);
	void (*process)(AEffect *, float **, float **, int32_t);
	void (*setParameter)(AEffect *, int32_t, float);
	float (*getParameter)(AEffect *, int32_t);
	int32_t numPrograms, numParams, numInputs, numOutputs, flags;
	intptr_t resvd1, resvd2;
	int32_t initialDelay, realQualities, offQualities;
	float ioRatio;
	void *object, *user;
	int32_t uniqueID, version;
	void (*processReplacing)(AEffect *, float **, float **, int32_t);
};
typedef struct {
	int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset;
	unsigned char midiData[4];
	char detune, noteOffVelocity, reserved1, reserved2;
} VstMidiEvent;
typedef struct { int32_t numEvents; intptr_t reserved; VstMidiEvent *events[8]; } VstEvents;

static intptr_t master(AEffect *e, int32_t op, int32_t i, intptr_t v, void *p, float o)
{
	(void)e, (void)i, (void)v, (void)p, (void)o;
	return op == 1 /* audioMasterVersion */ ? 2400 : 0;
}

enum { TUNE, CUTOFF, RESO, ENVMOD, DECAY, ACCENT, VOLUME, WAVE, HOLD, QUALITY, DF, SOFT, NDECAY, ADECAY, TRACK, OD, SLIDE, FM,
       SWSPEED, ACSWEEP, MUFFLER, SUB, SUBLVL, VCO, SUBKNOB };
typedef struct { int p; float v; } set_t;
typedef struct { const char *name; set_t set[16]; int sweep, backToBack; } seq_t;

static const seq_t SEQS[] = {
	{"default", {{-1, 0}}, 0, 0},
	{"square_res", {{WAVE, 1}, {CUTOFF, .35f}, {RESO, .95f}, {ENVMOD, .8f}, {ACCENT, 1}, {DECAY, .3f}, {-1, 0}}, 0, 0},
	{"hq", {{QUALITY, 0}, {CUTOFF, .6f}, {RESO, .8f}, {-1, 0}}, 0, 0},
	{"eco", {{QUALITY, 1}, {CUTOFF, .6f}, {RESO, .8f}, {-1, 0}}, 0, 0},
	{"devil_fish", {{DF, 1}, {CUTOFF, .4f}, {RESO, .8f}, {OD, .45f}, {FM, .4f}, {TRACK, .5f}, {SUB, 1}, {SUBLVL, 0}, {MUFFLER, .5f},
	                {ACSWEEP, .5f}, {SWSPEED, 1}, {SLIDE, .5f}, {SOFT, .5f}, {-1, 0}}, 0, 0},
	{"sweep", {{RESO, .85f}, {-1, 0}}, 1, 0},
	{"back_to_back", {{DECAY, .3f}, {-1, 0}}, 0, 1},
};

#define BLOCKS 2756 /* 8 s at 44.1 kHz */
#define STEP 43     /* blocks: a 16th at about 120 BPM */

int main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: render_host <plugin.so> <out dir>\n");
		return 2;
	}
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	AEffect *(*entry)(audioMasterCallback) = h ? (AEffect * (*)(audioMasterCallback)) dlsym(h, "VSTPluginMain") : NULL;
	if (!entry) {
		fprintf(stderr, "%s\n", dlerror());
		return 1;
	}
	static const int notes[16] = {36, 36, 48, 39, 36, 43, 46, 36, 41, 36, 48, 51, 36, 34, 36, 46};
	static float out[BLOCKS * 128];
	for (size_t s = 0; s < sizeof SEQS / sizeof SEQS[0]; ++s) {
		const seq_t *q = &SEQS[s];
		AEffect *e = entry(master);
		e->dispatcher(e, 0, 0, 0, 0, 0);
		e->dispatcher(e, 10, 0, 0, 0, 44100.0f);
		e->dispatcher(e, 11, 0, 128, 0, 0);
		e->dispatcher(e, 12, 0, 1, 0, 0);
		for (int i = 0; q->set[i].p >= 0; ++i) {
			e->setParameter(e, q->set[i].p, q->set[i].v);
			if (q->set[i].p == SUBLVL && e->numParams > SUBKNOB) /* 2.x: the knob at the old switches' level (all ON here) */
				e->setParameter(e, SUBKNOB, q->set[i].v < .25f ? 1.f : q->set[i].v < .75f ? .5f : .25f);
		}
		struct timespec a, b;
		double spent = 0;
		for (int blk = 0; blk < BLOCKS; ++blk) {
			VstMidiEvent ev[8];
			VstEvents list = {0, 0, {0}};
			const int step = blk / STEP, in = blk % STEP, n = step % 16;
#define MIDI(st, d1, d2) do { VstMidiEvent *m = &ev[list.numEvents]; memset(m, 0, sizeof *m); m->type = 1; m->byteSize = sizeof *m; \
	m->midiData[0] = st; m->midiData[1] = (unsigned char)(d1); m->midiData[2] = (unsigned char)(d2); list.events[list.numEvents++] = m; } while (0)
			const int slide = !q->backToBack && step % 5 == 2; /* this step slides into the next */
			if (in == 0) {
				if (q->backToBack && step > 0)
					MIDI(0x80, notes[(step - 1) % 16], 0);
				if (step < 56)
					MIDI(0x90, notes[n], step % 3 == 0 ? 120 : 80);
			}
			if (!q->backToBack) {
				if (in == STEP / 2 && !slide && step < 56)
					MIDI(0x80, notes[n], 0);
				if (in == 5 && step > 0 && (step - 1) % 5 == 2 && notes[(step - 1) % 16] != notes[n])
					MIDI(0x80, notes[(step - 1) % 16], 0);
				if (in == STEP - 8 && slide && notes[n] == notes[(step + 1) % 16])
					MIDI(0x80, notes[n], 0);
			}
			if (q->sweep)
				e->setParameter(e, CUTOFF, 0.5f + 0.5f * sinf(blk * 0.007f));
			if (list.numEvents)
				e->dispatcher(e, 25, 0, 0, &list, 0);
			float l[128], r[128], *ch[2] = {l, r};
			clock_gettime(CLOCK_MONOTONIC, &a);
			e->processReplacing(e, NULL, ch, 128);
			clock_gettime(CLOCK_MONOTONIC, &b);
			spent += (b.tv_sec - a.tv_sec) + 1e-9 * (b.tv_nsec - a.tv_nsec);
			memcpy(out + blk * 128, l, sizeof l);
		}
		e->dispatcher(e, 1, 0, 0, 0, 0);
		char path[1024];
		snprintf(path, sizeof path, "%s/%s.f32", argv[2], q->name);
		FILE *f = fopen(path, "wb");
		if (!f || fwrite(out, sizeof out, 1, f) != 1) {
			perror(path);
			return 1;
		}
		fclose(f);
		printf("time %s %.3f\n", q->name, spent);
	}
	return 0;
}
