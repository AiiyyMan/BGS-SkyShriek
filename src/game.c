#include "game.h"

#define FIRST_GATE 320.0f
#define SPACING 150.0f
#define SINK 1.7f   /* pixels per frame, falling when quiet */
#define CLIMB 2.6f  /* pixels per frame, rising at a full roar */

void game_start(Game *g, int level)
{
    unsigned seed = 12345u + (unsigned)level * 7919u;
    int gap_h = 86 - 6 * level;  /* 86 down to 56 */
    int spread = 14 + 6 * level; /* how far a gap may sit from the middle */
    int mid = (PLAY_TOP + GROUND_Y) / 2;
    int lo = PLAY_TOP + 10 + gap_h / 2, hi = GROUND_Y - 8 - gap_h / 2;

    g->level = level;
    g->speed = 1.5f + 0.2f * (float)level;
    g->scroll = 0;
    g->y = (float)mid;
    g->vy = 0;
    g->n_gates = 8 + 2 * (level / 2);
    g->stars = g->bonk = g->cheer = g->done = g->frame = 0;
    for (int i = 0; i < g->n_gates; i++) {
        int c;
        seed = seed * 1103515245u + 12345u;
        c = mid - spread + (int)((seed >> 16) % (unsigned)(2 * spread + 1));
        g->gates[i].x = FIRST_GATE + SPACING * (float)i;
        g->gates[i].gap_y = c < lo ? lo : c > hi ? hi : c;
        g->gates[i].gap_h = gap_h;
        g->gates[i].state = GATE_AHEAD;
    }
    g->finish_x = FIRST_GATE + SPACING * (float)g->n_gates;
}

void game_step(Game *g, float loud)
{
    float want, bx;

    if (g->done)
        return;
    if (loud < 0) loud = 0;
    if (loud > 1) loud = 1;
    g->frame++;
    g->scroll += g->speed;

    /* Voice is lift: quiet sinks, loud climbs, somewhere between hovers. */
    want = SINK - (SINK + CLIMB) * loud;
    g->vy += (want - g->vy) * 0.25f;
    g->y += g->vy;
    if (g->y < PLAY_TOP + BIRD_HH + 1) {
        g->y = PLAY_TOP + BIRD_HH + 1;
        g->vy = 0;
    }
    if (g->y > GROUND_Y - BIRD_HH) {
        g->y = GROUND_Y - BIRD_HH;
        g->vy = 0;
    }
    if (g->bonk > 0) g->bonk--;
    if (g->cheer > 0) g->cheer--;

    bx = g->scroll + BIRD_X;
    for (int i = 0; i < g->n_gates; i++) {
        Gate *t = &g->gates[i];
        if (t->state != GATE_AHEAD)
            continue;
        if (bx + BIRD_HW <= t->x || bx - BIRD_HW >= t->x + GATE_W)
            continue;
        if (g->y - BIRD_HH < (float)(t->gap_y - t->gap_h / 2) ||
            g->y + BIRD_HH > (float)(t->gap_y + t->gap_h / 2)) {
            /* A bump costs this gate's star and nothing else. */
            t->state = GATE_BONK;
            g->bonk = 24;
        } else if (bx >= t->x + GATE_W / 2) {
            t->state = GATE_STAR;
            g->stars++;
            g->cheer = 12;
        }
    }
    if (bx >= g->finish_x)
        g->done = 1;
}

int game_rating(const Game *g)
{
    if (g->stars >= g->n_gates)
        return 3;
    if (g->stars * 5 >= g->n_gates * 3)
        return 2;
    return 1;
}
