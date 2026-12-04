#include "mic.h"

#include <math.h>

#define MIN_SPAN_DB 15.0f /* a roar must stand this far above the quiet room */

void mic_init(Mic *m)
{
    m->dc = 0;
    m->acc = 0;
    m->n = 0;
    m->raw_db = m->db = MIC_MIN_DB;
    m->clip = 0;
    m->readings = 0;
    m->floor_db = -50.0f;
    m->roar_db = -10.0f;
    m->calibrated = 0;
}

void mic_feed(Mic *m, const int16_t *s, int n)
{
    for (int i = 0; i < n; i++) {
        float v = (float)s[i];
        float rms;

        if (s[i] >= 32000 || s[i] <= -32000)
            m->clip = 25;
        m->dc += (v - m->dc) * 0.002f;
        v -= m->dc;
        m->acc += (double)v * v;
        if (++m->n < MIC_FRAME)
            continue;

        rms = (float)sqrt(m->acc / MIC_FRAME) / 32768.0f;
        m->raw_db = rms > 0 ? 20.0f * log10f(rms) : MIC_MIN_DB;
        if (m->raw_db < MIC_MIN_DB)
            m->raw_db = MIC_MIN_DB;
        if (m->readings++ == 0)
            m->db = m->raw_db;
        else
            m->db += (m->raw_db - m->db) * (m->raw_db > m->db ? 0.6f : 0.25f);
        if (m->clip > 0)
            m->clip--;
        m->acc = 0;
        m->n = 0;
    }
}

float mic_level_of(const Mic *m, float db)
{
    /* A little above the quiet room counts as silence, and the top is
     * reached a little before a full roar, so nobody has to scream. */
    float lo = m->floor_db + 6.0f, hi = m->roar_db - 4.0f, t;

    if (hi < lo + 5.0f)
        hi = lo + 5.0f;
    t = (db - lo) / (hi - lo);
    return t < 0 ? 0 : t > 1 ? 1 : t;
}

float mic_level(const Mic *m) { return mic_level_of(m, m->db); }

int mic_calibrate(Mic *m, float floor_db, float roar_db)
{
    if (roar_db - floor_db < MIN_SPAN_DB)
        return 0;
    m->floor_db = floor_db;
    m->roar_db = roar_db;
    m->calibrated = 1;
    return 1;
}

int mic_check(const Mic *m, float room_db)
{
    if (mic_level_of(m, room_db) > 0.05f)
        return MIC_TOO_NOISY;
    if (room_db < m->floor_db - 15.0f)
        return MIC_TOO_QUIET;
    return MIC_FITS;
}
