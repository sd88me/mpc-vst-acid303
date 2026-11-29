/* The string-key engine interface vst/engine.cpp implements (from mpc-vst-plugins' wrapper/engine.h, the part this
 * engine fills in). The native front end includes that file and drives its Inst directly; this keeps it compiling
 * unchanged for both builds. */
#pragma once
#include <stdint.h>

typedef struct {
	void *(*create)(const char *data_dir);
	void (*destroy)(void *inst);
	void (*midi)(void *inst, const uint8_t *msg, int len);
	void (*set_param)(void *inst, const char *key, const char *val);
	int (*get_param)(void *inst, const char *key, char *buf, int buf_len); /* > 0 on success */
	void (*render)(void *inst, int16_t *out_lr, int frames);
	void (*process)(void *inst, const int16_t *in_lr, int16_t *out_lr, int frames);
	void (*song_pos)(void *inst, double ppq, double bpm, int playing, int frames);
} mpc_engine_t;

#ifdef __cplusplus
extern "C" {
#endif
const mpc_engine_t *mpc_engine(void);
#ifdef __cplusplus
}
#endif
