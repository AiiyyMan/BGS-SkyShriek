/* Tests for the loudness maths and the flight rules. */
#include <math.h>
#include <stdio.h>

#include "../src/game.h"
#include "../src/mic.h"

static int fails;
#define CHECK(c) \
    do { \
        if (!(c)) { \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
            fails++; \
        } \
    } while (0)

static void tone(Mic *m, double amp, double offset, int samples)
{
    static long t;
    int16_t buf[160];

    while (samples > 0) {
        int n = samples < 160 ? samples : 160;
        for (int i = 0; i < n; i++, t++)
            buf[i] = (int16_t)(offset + amp * sin((double)t * 0.1178));
        mic_feed(m, buf, n);
        samples -= n;
    }
}

static void test_mic(void)
{
    Mic m;

    /* a sine at a tenth of full scale is 23 dB down */
    mic_init(&m);
    tone(&m, 3276.8, 0, MIC_RATE);
    CHECK(fabsf(m.db - -23.0f) < 0.5f);
    CHECK(!m.clip);

    /* an offset on the microphone must not read as sound */
    mic_init(&m);
    tone(&m, 0, 4000, MIC_RATE * 2);
    CHECK(m.db < -60.0f);

    /* a full-scale signal is flagged as too loud for the mic */
    mic_init(&m);
    tone(&m, 32767, 0, MIC_FRAME * 4);
    CHECK(m.clip > 0);

    /* loudness falls back quickly once the shout stops */
    mic_init(&m);
    tone(&m, 10000, 0, MIC_RATE);
    tone(&m, 10, 0, MIC_RATE / 4);
    CHECK(m.db < -50.0f);

    /* a saved tuning is checked against the room as it is now */
    mic_init(&m);
    CHECK(mic_calibrate(&m, -60, -20));
    CHECK(mic_check(&m, -60) == MIC_FITS);
    CHECK(mic_check(&m, -57) == MIC_FITS);       /* a slightly busier room */
    CHECK(mic_check(&m, -70) == MIC_FITS);       /* a slightly quieter one */
    CHECK(mic_check(&m, -45) == MIC_TOO_NOISY);  /* would fly by itself */
    CHECK(mic_level_of(&m, -45) > 0);
    CHECK(mic_check(&m, -80) == MIC_TOO_QUIET);  /* mic turned down */

    /* quiet room and roar map to 0 and 1, and rise in between */
    mic_init(&m);
    CHECK(!mic_calibrate(&m, -40, -30)); /* too close together */
    CHECK(!m.calibrated);
    CHECK(mic_calibrate(&m, -55, -10));
    CHECK(mic_level_of(&m, -55) == 0);
    CHECK(mic_level_of(&m, -10) == 1);
    CHECK(mic_level_of(&m, -14) == 1); /* no need for a full roar */
    CHECK(mic_level_of(&m, -30) > mic_level_of(&m, -40));
    CHECK(mic_level_of(&m, -40) > 0);
}

/* A player with perfect control: shout when below the next gap's middle. */
static float pilot(const Game *g)
{
    float bx = g->scroll + BIRD_X;
    for (int i = 0; i < g->n_gates; i++)
        if (g->gates[i].x + GATE_W > bx - BIRD_HW)
            return g->y > (float)g->gates[i].gap_y ? 1.0f : 0.0f;
    return 0.4f;
}

static void test_game(void)
{
    Game g;

    /* quiet sinks to the ground, a roar climbs to the top, neither ends
     * the flight */
    game_start(&g, 0);
    for (int i = 0; i < 90; i++)
        game_step(&g, 0);
    CHECK(g.y == GROUND_Y - BIRD_HH);
    for (int i = 0; i < 90; i++)
        game_step(&g, 1);
    CHECK(g.y == PLAY_TOP + BIRD_HH + 1);
    CHECK(!g.done);

    for (int lv = 0; lv < N_LEVELS; lv++) {
        int frames = 0;

        /* every gap fits on the screen */
        game_start(&g, lv);
        CHECK(g.n_gates <= MAX_GATES);
        for (int i = 0; i < g.n_gates; i++) {
            CHECK(g.gates[i].gap_y - g.gates[i].gap_h / 2 > PLAY_TOP + 8);
            CHECK(g.gates[i].gap_y + g.gates[i].gap_h / 2 < GROUND_Y - 4);
        }

        /* every level can be flown clean */
        while (!g.done && frames < 30 * 120) {
            game_step(&g, pilot(&g));
            frames++;
        }
        CHECK(g.done);
        CHECK(g.stars == g.n_gates);
        CHECK(game_rating(&g) == 3);
        CHECK(frames < 30 * 60); /* a round is under a minute */
        printf("level %d: %d gates, %.0f seconds\n", lv + 1, g.n_gates,
               frames / 30.0);

        /* and a silent player still reaches the end, with one big star */
        game_start(&g, lv);
        for (frames = 0; !g.done && frames < 30 * 120; frames++)
            game_step(&g, 0);
        CHECK(g.done);
        CHECK(g.stars < g.n_gates);
        CHECK(game_rating(&g) == 1);
    }
}

int main(void)
{
    test_mic();
    test_game();
    if (fails)
        printf("%d checks failed\n", fails);
    else
        printf("all checks passed\n");
    return fails != 0;
}
