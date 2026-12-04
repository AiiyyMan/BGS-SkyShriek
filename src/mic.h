/* Turns microphone samples into "how loud is the player", from 0 to 1. */
#ifndef MIC_H
#define MIC_H

#include <stdint.h>

#define MIC_RATE 16000
#define MIC_FRAME 320 /* samples per loudness reading: 20 ms */
#define MIC_MIN_DB (-90.0f)

typedef struct {
    float dc;       /* slow average of the signal, to remove any offset */
    double acc;     /* sum of squares in the reading being built */
    int n;          /* samples in the reading being built */
    float raw_db;   /* the last reading, in dB below full scale */
    float db;       /* the same, smoothed: quick to rise, slower to fall */
    int clip;       /* readings left to show "too loud for the mic" */
    long readings;  /* readings made so far */
    float floor_db; /* the room when the player is quiet */
    float roar_db;  /* the player's loudest */
    int calibrated;
} Mic;

void mic_init(Mic *m);
void mic_feed(Mic *m, const int16_t *s, int n);
float mic_level_of(const Mic *m, float db); /* 0 = quiet, 1 = roar */
float mic_level(const Mic *m);
/* 0 if the two are too close together to play with. */
int mic_calibrate(Mic *m, float floor_db, float roar_db);

/* Whether a saved tuning still fits a quiet room that now reads room_db
 * (the quietest moment of a short listen): */
enum {
    MIC_FITS,      /* it still fits */
    MIC_TOO_NOISY, /* the room alone would fly the bird */
    MIC_TOO_QUIET  /* far quieter than when tuned: the mic may be turned down
                      and the old roar out of reach */
};
int mic_check(const Mic *m, float room_db);

#endif
