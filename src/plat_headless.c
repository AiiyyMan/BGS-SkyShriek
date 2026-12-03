/* Test driver: plays a scripted list of keys and a pretend voice, and saves
 * screenshots.
 *   SKYSHRIEK_SCRIPT  keys to press. Special characters:
 *                     $ Enter   # Esc   _ wait 10 frames   @ screenshot
 *                     0-9 how loud the pretend voice is from now on
 *                     ! unplug the pretend microphone
 *   SKYSHRIEK_OUT     directory for shot_NN.ppm files (default ".") */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "gfx.h"
#include "plat.h"

static const char *script = "";
static int wait_frames, want_shot, shots, sent_this_frame, heard_this_frame;
static int voice, unplugged;
static long sample;

int plat_init(void)
{
    const char *s = getenv("SKYSHRIEK_SCRIPT");
    if (s)
        script = s;
    return 0;
}

void plat_shutdown(void) {}

int plat_poll(void)
{
    if (sent_this_frame || wait_frames > 0 || want_shot)
        return 0;
    sent_this_frame = 1;
    for (;;) {
        char c = *script;
        if (!c)
            return K_QUIT;
        script++;
        switch (c) {
        case '$': return K_ENTER;
        case '#': return K_ESC;
        case '_': wait_frames = 10; return 0;
        case '@': want_shot = 1; return 0;
        case '!': unplugged = 1; break;
        default:
            if (c < '0' || c > '9')
                return c;
            voice = c - '0';
            break;
        }
    }
}

/* One video frame's worth of a 300 Hz tone over a little room noise. */
int plat_audio_read(int16_t *buf, int max)
{
    static unsigned noise = 1;
    /* peak amplitude for voice 0..9: silence up to nearly full scale */
    static const double amp[10] = { 0,    60,   150,  400,   1000,
                                    2500, 6000, 12000, 20000, 30000 };
    int n = 16000 / 30;

    if (unplugged)
        return -1;
    if (heard_this_frame)
        return 0;
    heard_this_frame = 1;
    if (n > max)
        n = max;
    for (int i = 0; i < n; i++, sample++) {
        noise = noise * 1103515245u + 12345u;
        buf[i] = (int16_t)(amp[voice] * sin((double)sample * 0.1178) +
                           (double)((int)(noise >> 16) % 41 - 20));
    }
    return n;
}

void plat_audio_restart(void) {}

const char *plat_audio_info(void)
{
    return unplugged ? "NO MICROPHONE" : "LISTENING ON A PRETEND MICROPHONE";
}

void plat_present(const uint16_t *fb)
{
    sent_this_frame = heard_this_frame = 0;
    if (wait_frames > 0)
        wait_frames--;
    if (want_shot) {
        char path[512];
        const char *dir = getenv("SKYSHRIEK_OUT");
        FILE *f;
        snprintf(path, sizeof path, "%s/shot_%02d.ppm", dir ? dir : ".",
                 shots++);
        f = fopen(path, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", SW, SH);
            for (int i = 0; i < SW * SH; i++) {
                uint16_t p = fb[i];
                fputc((p >> 11) << 3, f);
                fputc(((p >> 5) & 63) << 2, f);
                fputc((p & 31) << 3, f);
            }
            fclose(f);
        }
        want_shot = 0;
    }
}

void plat_wait_frame(void) {}
