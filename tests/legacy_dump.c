/* A minimal VST2 host that records what the RELEASED Acid-303 1.0.2 binary does, for the port's tests:
 *
 *   legacy_dump <released acid303.so> <out dir>
 *
 *   released-1.0.2.tsv           identity and the parameter table: names, units, defaults, ranges and option labels
 *   legacy-1.0.2-<case>.chunk    the saved state (effGetChunk), byte for byte
 *   legacy-1.0.2-<case>.expect.tsv   every parameter's value and text after that chunk is loaded into a new instance
 *
 * The keys in the table are read from the saved state itself ("key=value;..." in parameter order).
 * Run by tests/make_legacy_chunks.sh on both CPUs. */
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
	void (*processDoubleReplacing)(AEffect *, double **, double **, int32_t);
	char future[56];
};
enum {
	effOpen = 0, effClose = 1, effGetParamLabel = 6, effGetParamDisplay = 7, effGetParamName = 8,
	effGetChunk = 23, effSetChunk = 24, effGetPlugCategory = 35, effGetEffectName = 45, effGetVendorString = 47,
};

#define MAXP 64
#define MAXCHUNK 8192

typedef AEffect *(*entry_t)(audioMasterCallback);
static entry_t entry;

static intptr_t master(AEffect *e, int32_t op, int32_t i, intptr_t v, void *p, float o)
{
	(void)e, (void)op, (void)i, (void)v, (void)p, (void)o;
	return 0;
}

static AEffect *open_one(void)
{
	AEffect *e = entry(master);
	if (!e) {
		fprintf(stderr, "VSTPluginMain failed\n");
		exit(1);
	}
	e->dispatcher(e, effOpen, 0, 0, 0, 0);
	return e;
}

static void close_one(AEffect *e) { e->dispatcher(e, effClose, 0, 0, 0, 0); }

static void run_block(AEffect *e)
{
	float l[128], r[128], *out[2] = {l, r};
	e->processReplacing(e, NULL, out, 128);
}

static void text(AEffect *e, int op, int i, char *buf)
{
	buf[0] = 0;
	e->dispatcher(e, op, i, 0, buf, 0);
}

static FILE *create(const char *dir, const char *name)
{
	char path[1024];
	snprintf(path, sizeof path, "%s/%s", dir, name);
	FILE *f = fopen(path, "wb");
	if (!f) {
		perror(path);
		exit(1);
	}
	return f;
}

static int get_chunk(AEffect *e, char *out)
{
	void *p = NULL;
	const intptr_t n = e->dispatcher(e, effGetChunk, 0, 0, &p, 0);
	if (n <= 0 || n > MAXCHUNK || !p) {
		fprintf(stderr, "effGetChunk returned %ld\n", (long)n);
		exit(1);
	}
	memcpy(out, p, (size_t)n);
	return (int)n;
}

/* the keys, in order, from "key=value;key=value;..." */
static int keys_of(const char *s, char keys[MAXP][48])
{
	int n = 0;
	while (*s && n < MAXP) {
		const char *eq = strchr(s, '='), *semi = strchr(s, ';');
		if (!eq || !semi || eq > semi)
			break;
		snprintf(keys[n++], 48, "%.*s", (int)(eq - s), s);
		s = semi + 1;
	}
	return n;
}

static void table(const char *dir)
{
	AEffect *e = open_one();
	char chunk[MAXCHUNK], keys[MAXP][48], name[256], vendor[256];
	get_chunk(e, chunk);
	if (keys_of(chunk, keys) != e->numParams) {
		fprintf(stderr, "the saved state does not list every parameter\n");
		exit(1);
	}
	FILE *f = create(dir, "released-1.0.2.tsv");
	text(e, effGetEffectName, 0, name);
	text(e, effGetVendorString, 0, vendor);
	const unsigned u = (unsigned)e->uniqueID;
	fprintf(f, "# name=%s\tvendor=%s\tuid=%c%c%c%c\tversion=%d\tparams=%d\tprograms=%d\tinputs=%d\toutputs=%d\tflags=0x%x\tcategory=%ld\n",
	        name, vendor, u >> 24, (u >> 16) & 255, (u >> 8) & 255, u & 255, e->version, e->numParams, e->numPrograms,
	        e->numInputs, e->numOutputs, (unsigned)e->flags, (long)e->dispatcher(e, effGetPlugCategory, 0, 0, 0, 0));
	fprintf(f, "index\tkey\tname\tunit\tdefault\tdefault_text\tmin_text\tmax_text\toptions\n");
	const int np = e->numParams;
	close_one(e);
	for (int i = 0; i < np; ++i) {
		e = open_one();
		char nm[256], unit[256], def[256], lo[256], hi[256], d[256], opts[8][64];
		text(e, effGetParamName, i, nm);
		text(e, effGetParamLabel, i, unit);
		const float dv = e->getParameter(e, i);
		text(e, effGetParamDisplay, i, def);
		int no = 0, many = 0;
		for (int k = 0; k <= 1000 && !many; ++k) {
			e->setParameter(e, i, k / 1000.0f);
			text(e, effGetParamDisplay, i, d);
			int j = 0;
			while (j < no && strcmp(opts[j], d))
				++j;
			if (j == no) {
				if (no == 8)
					many = 1;
				else
					snprintf(opts[no++], 64, "%.63s", d);
			}
		}
		e->setParameter(e, i, 0.0f);
		text(e, effGetParamDisplay, i, lo);
		e->setParameter(e, i, 1.0f);
		text(e, effGetParamDisplay, i, hi);
		fprintf(f, "%d\t%s\t%s\t%s\t%.6f\t%s\t%s\t%s\t", i, keys[i], nm, unit, dv, def, lo, hi);
		for (int j = 0; !many && j < no; ++j)
			fprintf(f, "%s%s", j ? "|" : "", opts[j]);
		fprintf(f, "\n");
		close_one(e);
	}
	fclose(f);
}

/* Save what `e` holds, load it into a new instance, and record what that instance reports. */
static void record(const char *dir, const char *cs, const char *chunk, int len)
{
	char name[96];
	snprintf(name, sizeof name, "legacy-1.0.2-%s.chunk", cs);
	FILE *f = create(dir, name);
	fwrite(chunk, 1, (size_t)len, f);
	fclose(f);

	AEffect *e = open_one();
	char copy[MAXCHUNK];
	memcpy(copy, chunk, (size_t)len);
	e->dispatcher(e, effSetChunk, 0, len, copy, 0);
	run_block(e);
	snprintf(name, sizeof name, "legacy-1.0.2-%s.expect.tsv", cs);
	f = create(dir, name);
	fprintf(f, "index\tvalue\ttext\n");
	for (int i = 0; i < e->numParams; ++i) {
		char d[256];
		const float v = e->getParameter(e, i);
		text(e, effGetParamDisplay, i, d);
		fprintf(f, "%d\t%.6f\t%s\n", i, v, d);
	}
	fclose(f);
	close_one(e);
}

static void save_case(const char *dir, const char *cs, const float *values)
{
	AEffect *e = open_one();
	for (int i = 0; i < e->numParams; ++i)
		if (values && values[i] >= 0)
			e->setParameter(e, i, values[i]);
	run_block(e);
	char chunk[MAXCHUNK];
	const int len = get_chunk(e, chunk);
	close_one(e);
	record(dir, cs, chunk, len);
}

int main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: legacy_dump <released .so> <out dir>\n");
		return 2;
	}
	void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) {
		fprintf(stderr, "%s\n", dlerror());
		return 1;
	}
	entry = (entry_t)dlsym(h, "VSTPluginMain");
	if (!entry) {
		fprintf(stderr, "no VSTPluginMain\n");
		return 1;
	}
	const char *dir = argv[2];
	table(dir);

	float v[MAXP];
	save_case(dir, "default", NULL);

	/* "edited": a Devil Fish patch a user might save. Index: 0 tune 1 cutoff 2 resonance 3 env_mod 4 decay 5 accent
	 * 6 volume 7 waveform 8 accent_hold 9 quality 10 devil_fish 11 soft_attack 12 normal_decay 13 accent_decay
	 * 14 filter_tracking 15 overdrive 16 slide_time 17 filter_fm 18 sweep_speed 19 accent_sweep 20 muffler
	 * 21 sub_osc 22 sub_level 23 vco */
	for (int i = 0; i < MAXP; ++i)
		v[i] = -1;
	v[0] = 0.5857f, v[1] = 0.31f, v[2] = 0.87f, v[3] = 0.73f, v[4] = 0.22f, v[5] = 0.91f, v[6] = 0.64f;
	v[7] = 1.0f, v[9] = 0.0f, v[10] = 1.0f, v[15] = 0.45f, v[16] = 0.33f, v[19] = 0.5f, v[21] = 1.0f, v[22] = 1.0f;
	save_case(dir, "edited", v);

	/* "all": every parameter away from its default */
	const float all[24] = {0.123f, 0.911f, 0.077f, 0.333f, 0.999f, 0.0f,   0.42f, 1.0f, 1.0f, 1.0f, 1.0f,  0.81f,
	                       0.66f,  0.05f,  1.0f,   0.71f,  0.58f,  0.1234f, 0.0f,  1.0f, 0.0f, 1.0f, 0.0f,  1.0f};
	save_case(dir, "all", all);

	/* "factory": the empty state in the release's Presets/0000-Default.xpl (one NUL byte) */
	record(dir, "factory", "", 1);
	return 0;
}
