/* Screens, drawing and the save file. The flight rules are in game.c and
 * the loudness maths in mic.c. */
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "gfx.h"
#include "mic.h"
#include "plat.h"

enum { S_TITLE, S_SETUP, S_CAL, S_PLAY, S_RESULT };
enum { CAL_QUIET, CAL_ROAR, CAL_OK, CAL_FAIL };

#define CAL_QUIET_FRAMES 75
#define CAL_ROAR_FRAMES 100
#define REC_SECONDS 5

static int state = S_TITLE, running = 1, tick;
static Mic mic;
static Game game;
static int mic_ok;
static float kb;    /* loudness faked from the keyboard */
static float loud;  /* what the game flies on, 0 to 1 */
static int sel, unlocked, best[N_LEVELS];
static int cal_phase, cal_t, cal_then_play;
static float cal_floor, cal_roar;
static float title_scroll;

/* A saved tuning is checked each time the game starts: the title screen
 * listens to the room for a moment, and if the tuning no longer fits it, or
 * the game is hearing a different microphone, the player is asked to tune
 * again before flying. */
#define CHECK_FROM 15  /* frames to let the microphone settle first */
#define CHECK_UNTIL 60 /* about two seconds at 30 fps */
#define CHECK_GIVE_UP 150
enum { CHK_NONE, CHK_LISTEN, CHK_DONE };
static int chk = CHK_NONE, chk_t, chk_heard, chk_then_play;
static float chk_room;
static int retune;    /* the saved tuning was set aside */
static int keys_only; /* tuning failed and the player chose to fly by keys */
static char mic_dev[48]; /* the microphone the tuning was made on */

static int16_t rec_buf[MIC_RATE * REC_SECONDS];
static int rec_n = -1; /* -1 = not recording */
static char rec_msg[64];

#define C_INK RGB(24, 26, 44)
#define C_WHITE RGB(255, 255, 255)
#define C_YELLOW RGB(255, 214, 64)
#define C_ORANGE RGB(245, 140, 40)
#define C_RED RGB(230, 70, 60)
#define C_GREEN RGB(90, 190, 80)
#define C_PANEL RGB(20, 40, 80)

/* ---- save file ---- */

static const char *save_path(void)
{
    static char path[512];
    const char *e = getenv("SKYSHRIEK_SAVE");

    if (e && *e)
        return e;
    e = getenv("HOME");
    snprintf(path, sizeof path, "%s/.skyshriek_save", e ? e : ".");
    return path;
}

static void save(void)
{
    FILE *f = fopen(save_path(), "w");

    if (!f)
        return;
    fprintf(f, "SS2 %d %.1f %.1f %d", mic.calibrated, (double)mic.floor_db,
            (double)mic.roar_db, unlocked);
    for (int i = 0; i < N_LEVELS; i++)
        fprintf(f, " %d", best[i]);
    fprintf(f, " %s\n", mic_dev[0] ? mic_dev : "-");
    fclose(f);
}

static void load(void)
{
    FILE *f = fopen(save_path(), "r");
    char tag[8];
    int cal, unl, b[N_LEVELS];
    float fl, ro;

    unlocked = 1;
    if (!f)
        return;
    if (fscanf(f, "%7s %d %f %f %d", tag, &cal, &fl, &ro, &unl) == 5 &&
        (!strcmp(tag, "SS1") || !strcmp(tag, "SS2"))) {
        int ok = 1;
        for (int i = 0; i < N_LEVELS; i++)
            if (fscanf(f, "%d", &b[i]) != 1 || b[i] < 0 || b[i] > 3)
                ok = 0;
        if (ok && unl >= 1 && unl <= N_LEVELS) {
            unlocked = unl;
            memcpy(best, b, sizeof best);
            if (cal)
                mic_calibrate(&mic, fl, ro);
            /* SS1 files, from before the microphone was noted, have none */
            if (!strcmp(tag, "SS2") && fscanf(f, "%47s", mic_dev) == 1 &&
                !strcmp(mic_dev, "-"))
                mic_dev[0] = 0;
        }
    }
    fclose(f);
}

/* ---- recording, for tuning the game to a real voice ---- */

static void put32(FILE *f, unsigned v)
{
    for (int i = 0; i < 4; i++)
        fputc((int)((v >> (8 * i)) & 255), f);
}

static void rec_finish(void)
{
    char path[512];
    const char *home = getenv("HOME");
    FILE *f = NULL;
    int i;

    rec_n = -1;
    for (i = 1; i < 100; i++) {
        snprintf(path, sizeof path, "%s/skyshriek-%02d.wav",
                 home ? home : ".", i);
        f = fopen(path, "rb");
        if (!f)
            break;
        fclose(f);
    }
    f = i < 100 ? fopen(path, "wb") : NULL;
    if (!f) {
        snprintf(rec_msg, sizeof rec_msg, "COULD NOT SAVE");
        return;
    }
    fwrite("RIFF", 1, 4, f);
    put32(f, 36 + sizeof rec_buf);
    fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16);
    put32(f, 1 | (1 << 16)); /* PCM, one channel */
    put32(f, MIC_RATE);
    put32(f, MIC_RATE * 2);
    put32(f, 2 | (16 << 16)); /* 2 bytes a sample, 16 bits */
    fwrite("data", 1, 4, f);
    put32(f, sizeof rec_buf);
    for (unsigned k = 0; k < sizeof rec_buf / sizeof rec_buf[0]; k++) {
        fputc(rec_buf[k] & 255, f);
        fputc((rec_buf[k] >> 8) & 255, f);
    }
    fclose(f);
    snprintf(rec_msg, sizeof rec_msg, "SAVED SKYSHRIEK-%02d.WAV", i);
}

/* ---- flow ---- */

/* Which microphone the game is hearing, as a single word for the save file:
 * the device after "LISTENING ON ", or "" if none. */
static const char *heard_dev(void)
{
    static char dev[48];
    const char *info = plat_audio_info(), *pre = "LISTENING ON ";
    size_t i;

    dev[0] = 0;
    if (strncmp(info, pre, strlen(pre)))
        return dev;
    snprintf(dev, sizeof dev, "%s", info + strlen(pre));
    for (i = 0; dev[i]; i++)
        if (dev[i] == ' ')
            dev[i] = '_';
    return dev;
}

static void start_cal(int then_play);
static void start_play(void);

/* Enter on the title screen. */
static void title_go(void)
{
    if (chk == CHK_LISTEN) {
        chk_then_play = 1; /* go as soon as the listen is over */
        return;
    }
    if (mic_ok && !mic.calibrated && !keys_only)
        start_cal(1);
    else
        start_play();
}

static void finish_check(void)
{
    const char *dev = heard_dev();

    chk = CHK_DONE;
    if (chk_heard && (mic_check(&mic, chk_room) != MIC_FITS ||
                      (mic_dev[0] && dev[0] && strcmp(mic_dev, dev)))) {
        mic.calibrated = 0; /* the stars are kept; only the tuning goes */
        retune = 1;
    }
    if (chk_then_play) {
        chk_then_play = 0;
        if (state == S_TITLE)
            title_go();
    }
}

static void update_check(void)
{
    if (chk != CHK_LISTEN)
        return;
    if (state != S_TITLE) { /* the player went to tune it by hand */
        chk = CHK_DONE;
        return;
    }
    chk_t++;
    if (mic_ok && chk_t > CHECK_FROM) {
        if (!chk_heard || mic.db < chk_room)
            chk_room = mic.db; /* the quietest moment: talking can't hide it */
        chk_heard++;
    }
    if (chk_heard >= CHECK_UNTIL - CHECK_FROM || chk_t >= CHECK_GIVE_UP)
        finish_check();
}

static void start_cal(int then_play)
{
    state = S_CAL;
    cal_phase = CAL_QUIET;
    cal_t = 0;
    cal_floor = cal_roar = MIC_MIN_DB;
    cal_then_play = then_play;
}

static void start_play(void)
{
    game_start(&game, sel);
    state = S_PLAY;
}

void app_init(void)
{
    mic_init(&mic);
    load();
    sel = unlocked - 1;
    if (mic.calibrated)
        chk = CHK_LISTEN;
}

int app_running(void) { return running; }

void app_key(int k)
{
    if (k == K_QUIT) {
        running = 0;
        return;
    }
    switch (state) {
    case S_TITLE:
        if (k == K_ESC)
            running = 0;
        else if (k == K_ENTER || k == ' ')
            title_go();
        else if ((k == K_LEFT || k == ',') && sel > 0)
            sel--;
        else if ((k == K_RIGHT || k == '/') && sel < unlocked - 1)
            sel++;
        else if (k == 'M') {
            state = S_SETUP;
            rec_msg[0] = 0;
        }
        break;
    case S_SETUP:
        if (k == K_ESC)
            state = S_TITLE;
        else if (k == K_ENTER) {
            if (mic_ok)
                start_cal(0);
            else
                plat_audio_restart();
        } else if (k == 'R' && mic_ok && rec_n < 0) {
            rec_n = 0;
            rec_msg[0] = 0;
        }
        break;
    case S_CAL:
        if (k == K_ESC)
            state = cal_then_play ? S_TITLE : S_SETUP;
        else if (k == K_ENTER && cal_phase == CAL_OK) {
            if (cal_then_play)
                start_play();
            else
                state = S_SETUP;
        } else if (k == K_ENTER && cal_phase == CAL_FAIL)
            start_cal(cal_then_play);
        else if (k == ' ' && cal_phase == CAL_FAIL) {
            /* never stuck: a room or mic that won't tune still plays */
            keys_only = 1;
            if (cal_then_play)
                start_play();
            else
                state = S_SETUP;
        }
        break;
    case S_PLAY:
        if (k == K_ESC)
            state = S_TITLE;
        else
            kb = 1.0f; /* any other key is a shout */
        break;
    case S_RESULT:
        if (k == K_ESC)
            state = S_TITLE;
        else if (k == 'R')
            start_play();
        else if (k == K_ENTER || k == ' ') {
            if (sel < unlocked - 1)
                sel++;
            start_play();
        }
        break;
    }
}

static void pump_audio(void)
{
    int16_t buf[1024];
    int n = 0;

    for (int i = 0; i < 64 && (n = plat_audio_read(buf, 1024)) > 0; i++) {
        mic_feed(&mic, buf, n);
        for (int j = 0; j < n && rec_n >= 0; j++) {
            rec_buf[rec_n++] = buf[j];
            if (rec_n == MIC_RATE * REC_SECONDS)
                rec_finish();
        }
    }
    mic_ok = n >= 0;
    if (!mic_ok && rec_n >= 0)
        rec_n = -1;
    kb *= 0.86f;
    loud = mic_ok && !keys_only && mic.calibrated ? mic_level(&mic) : 0;
    if (kb > loud)
        loud = kb;
}

void app_update(void)
{
    tick++;
    pump_audio();
    update_check();
    switch (state) {
    case S_TITLE:
        title_scroll += 0.8f;
        break;
    case S_CAL:
        if (!mic_ok) {
            state = S_SETUP;
            break;
        }
        cal_t++;
        if (cal_phase == CAL_QUIET) {
            /* the first moments still hold whatever came before */
            if (cal_t > 20 && mic.db > cal_floor)
                cal_floor = mic.db;
            if (cal_t >= CAL_QUIET_FRAMES) {
                cal_phase = CAL_ROAR;
                cal_t = 0;
            }
        } else if (cal_phase == CAL_ROAR) {
            if (mic.db > cal_roar)
                cal_roar = mic.db;
            if (cal_t >= CAL_ROAR_FRAMES) {
                if (mic_calibrate(&mic, cal_floor, cal_roar)) {
                    cal_phase = CAL_OK;
                    keys_only = retune = 0;
                    snprintf(mic_dev, sizeof mic_dev, "%s", heard_dev());
                    save();
                } else
                    cal_phase = CAL_FAIL;
                cal_t = 0;
            }
        }
        break;
    case S_PLAY:
        game_step(&game, loud);
        if (game.done) {
            int r = game_rating(&game);
            if (r > best[game.level])
                best[game.level] = r;
            if (game.level + 2 > unlocked && game.level + 1 < N_LEVELS)
                unlocked = game.level + 2;
            save();
            state = S_RESULT;
        }
        break;
    default:
        break;
    }
}

/* ---- drawing ---- */

static void sprite(int x, int y, const char *const *rows, int n, int scale,
                   const char *keys, const uint16_t *cols)
{
    for (int r = 0; r < n; r++)
        for (int c = 0; rows[r][c]; c++) {
            const char *k = strchr(keys, rows[r][c]);
            if (k)
                gfx_rect(x + c * scale, y + r * scale, scale, scale,
                         cols[k - keys]);
        }
}

static const char *const STAR[] = {
    "....#....", "....#....", "...###...", "#########", ".#######.",
    "..#####..", "..#####..", ".###.###.", ".#.....#.",
};

static void star(int x, int y, int scale, uint16_t c)
{
    sprite(x, y, STAR, 9, scale, "#", &c);
}

static const char *const BIRD[] = {
    "....KKKKKK...", "..KKYYYYYYKK.", ".KYYYYYYWWWWK", ".KYYYYYYWWKWK",
    "KYYYYYYYWWKWK", "KYYYYYYYYWWWK", "KYYYYYYYYYYYK", "KYYYYYYYYYYK.",
    ".KYYYYYYYYK..", "..KKYYYYKK...", "....KKKK.....",
};

/* cx, cy is the bird's middle; shout 0..1 opens the beak. */
static void draw_bird(int cx, int cy, int s, float shout, int asleep)
{
    static const uint16_t cols[] = { C_INK, C_YELLOW, C_WHITE };
    int x = cx - 7 * s, y = cy - 5 * s;
    int fast = shout > 0.3f ? 2 : 5;
    int flap = asleep ? 1 : ((tick / fast) & 1) ? -2 : 1;

    sprite(x, y, BIRD, 11, s, "KYW", cols);
    if (asleep) {
        gfx_rect(x + 9 * s, y + 3 * s, 3 * s, 2 * s, C_YELLOW);
        gfx_rect(x + 9 * s, y + 4 * s, 3 * s, s, C_INK);
    }
    gfx_rect(x + 2 * s, y + (5 + flap) * s, 6 * s, 3 * s, C_ORANGE);
    gfx_rect(x + 2 * s, y + (8 + flap) * s, 6 * s, s, C_INK);
    if (shout > 0.3f) {
        int rings = shout > 0.75f ? 3 : shout > 0.5f ? 2 : 1;
        gfx_rect(x + 12 * s, y + 4 * s, 5 * s, 2 * s, C_ORANGE);
        gfx_rect(x + 12 * s, y + 6 * s, 3 * s, 2 * s, C_RED);
        gfx_rect(x + 12 * s, y + 8 * s, 4 * s, 2 * s, C_ORANGE);
        for (int i = 0; i < rings; i++) {
            int rx = x + (20 + i * 4) * s, h = (5 + i * 4) * s;
            int top = y + 7 * s - h / 2;
            gfx_rect(rx, top, s, h, C_WHITE);
            gfx_rect(rx - s, top - s, s, s, C_WHITE);
            gfx_rect(rx - s, top + h, s, s, C_WHITE);
        }
    } else {
        gfx_rect(x + 12 * s, y + 5 * s, 5 * s, 3 * s, C_ORANGE);
        gfx_rect(x + 12 * s, y + 6 * s, 4 * s, s, C_INK);
    }
}

static void draw_sky(float scroll)
{
    static const uint8_t band[6][3] = {
        { 70, 150, 230 },  { 90, 168, 236 },  { 112, 186, 240 },
        { 136, 202, 244 }, { 164, 218, 246 }, { 196, 232, 248 },
    };
    int bh = (GROUND_Y + 5) / 6;

    for (int i = 0; i < 6; i++)
        gfx_rect(0, i * bh, SW, bh, RGB(band[i][0], band[i][1], band[i][2]));
    /* far clouds drift slowly */
    for (int i = 0; i < 4; i++) {
        int x = (int)(i * 110 + 40 - scroll * 0.15f) % 440;
        int y = 22 + (i * 37) % 50;
        if (x < 0)
            x += 440;
        x -= 60;
        gfx_disc(x, y, 7, C_WHITE);
        gfx_disc(x + 10, y - 4, 9, C_WHITE);
        gfx_disc(x + 22, y, 7, C_WHITE);
        gfx_rect(x, y, 22, 8, C_WHITE);
    }
    /* hills, then the ground */
    for (int x = 0; x < SW; x += 2) {
        int wx = x + (int)(scroll * 0.4f);
        int t = wx % 160;
        int h;
        if (t > 80)
            t = 160 - t;
        h = 8 + t * t / 260;
        gfx_rect(x, GROUND_Y - h, 2, h, RGB(120, 196, 150));
    }
    gfx_rect(0, GROUND_Y, SW, SH - GROUND_Y, RGB(84, 168, 72));
    gfx_rect(0, GROUND_Y, SW, 2, RGB(58, 128, 52));
    for (int x = -((int)scroll % 24); x < SW; x += 24)
        gfx_rect(x, GROUND_Y + 7, 10, 2, RGB(66, 142, 58));
}

static void draw_gate(const Gate *t, float scroll)
{
    int sx = (int)(t->x - scroll);
    int top = t->gap_y - t->gap_h / 2, bot = t->gap_y + t->gap_h / 2;
    uint16_t cloud = RGB(84, 88, 120), cloud_hi = RGB(112, 116, 150);
    uint16_t stone = RGB(150, 138, 130), stone_hi = RGB(186, 174, 164);

    if (sx > SW || sx + GATE_W < 0)
        return;
    /* storm cloud hanging from the top */
    gfx_rect(sx, PLAY_TOP, GATE_W, top - 6, cloud);
    gfx_rect(sx + 3, PLAY_TOP, 4, top - 8, cloud_hi);
    for (int i = 0; i < 3; i++)
        gfx_disc(sx + 5 + i * 8, top - 7, 6, cloud);
    gfx_disc(sx + 6, top - 9, 3, cloud_hi);
    /* tower standing on the ground */
    gfx_rect(sx + 2, bot + 5, GATE_W - 4, GROUND_Y - bot - 5, stone);
    gfx_rect(sx + 4, bot + 5, 3, GROUND_Y - bot - 5, stone_hi);
    gfx_rect(sx, bot, GATE_W, 6, stone_hi);
    for (int i = 0; i < 3; i++)
        gfx_rect(sx + 5 + i * 8, bot, 3, 3, RGB(112, 186, 240));
    for (int y = bot + 14; y < GROUND_Y - 10; y += 22)
        gfx_rect(sx + GATE_W / 2 - 2, y, 4, 7, C_INK);

    if (t->state == GATE_AHEAD)
        star(sx + GATE_W / 2 - 4, t->gap_y - 4 + ((tick / 8) & 1), 1,
             C_YELLOW);
}

static void draw_meter(void)
{
    int h = 110, y0 = 24, fill = (int)(loud * (float)(h - 2));
    int hover = (int)(0.4f * (float)(h - 2));

    gfx_rect(3, y0, 7, h, C_INK);
    gfx_rect(4, y0 + h - 1 - fill, 5, fill,
             loud > 0.85f ? C_RED : loud > 0.4f ? C_YELLOW : C_GREEN);
    gfx_rect(2, y0 + h - 1 - hover, 9, 1, C_WHITE);
}

static void draw_world(const Game *g)
{
    draw_sky(g->scroll);
    for (int i = 0; i < g->n_gates; i++)
        draw_gate(&g->gates[i], g->scroll);
    {
        int fx = (int)(g->finish_x - g->scroll);
        gfx_rect(fx, 20, 3, GROUND_Y - 20, C_WHITE);
        for (int i = 0; i < 12; i++)
            gfx_rect(fx + 3 + (i % 4) * 5, 20 + (i / 4) * 5, 5, 5,
                     (i + i / 4) & 1 ? C_INK : C_WHITE);
    }
    if (!(g->bonk > 0 && (g->frame / 3) & 1))
        draw_bird(BIRD_X, (int)g->y, 2, loud, 0);
    if (g->bonk > 0)
        for (int i = 0; i < 3; i++)
            star(BIRD_X - 12 + i * 9, (int)g->y - 26 - ((g->frame + i * 3) & 3),
                 1, C_WHITE);
    if (g->cheer > 0)
        star(BIRD_X - 4, (int)g->y - 24 - (12 - g->cheer), 1, C_YELLOW);
}

static void bar(int x, int y, int w, int h, float t, uint16_t c)
{
    gfx_rect(x, y, w, h, C_INK);
    gfx_rect(x + 1, y + 1, (int)((float)(w - 2) * (t < 0 ? 0 : t > 1 ? 1 : t)),
             h - 2, c);
}

static void shadow_text(int cx, int y, const char *s, uint16_t c, int scale)
{
    gfx_text_center(cx + scale, y + scale, s, C_INK, scale);
    gfx_text_center(cx, y, s, c, scale);
}

static void render_title(void)
{
    char line[32];

    draw_sky(title_scroll);
    shadow_text(SW / 2, 14, "SKY SHRIEK", C_YELLOW, 3);
    draw_bird(SW / 2 - 4, 62 - (int)(loud * 8.0f) + ((tick / 10) & 1), 2, loud, 0);

    snprintf(line, sizeof line, "%s LEVEL %d %s", sel > 0 ? "<" : " ",
             sel + 1, sel < unlocked - 1 ? ">" : " ");
    shadow_text(SW / 2, 84, line, C_WHITE, 2);
    for (int i = 0; i < 3; i++)
        star(SW / 2 - 34 + i * 25, 104, 2,
             i < best[sel] ? C_YELLOW : RGB(60, 110, 170));

    if (!mic_ok)
        gfx_text_center(SW / 2, 130, "NO MICROPHONE: TAP SPACE TO FLY", C_INK,
                        1);
    else if (chk == CHK_LISTEN && chk_then_play)
        gfx_text_center(SW / 2, 130, "LISTENING...", C_INK, 1);
    else if (keys_only)
        gfx_text_center(SW / 2, 130, "TAP ANY KEY TO FLY. M: TRY THE MIC", C_INK,
                        1);
    else if (retune)
        gfx_text_center(SW / 2, 130, "THE MIC SOUNDS NEW: LET'S LISTEN AGAIN",
                        C_INK, 1);
    else if (!mic.calibrated)
        gfx_text_center(SW / 2, 130, "FIRST WE LISTEN TO YOUR ROAR", C_INK, 1);
    else
        gfx_text_center(SW / 2, 130, "SHOUT TO FLY UP. HUSH TO GLIDE DOWN.",
                        C_INK, 1);
    gfx_text_center(SW / 2, 157, "ENTER: PLAY     M: MICROPHONE", C_WHITE, 1);
    draw_meter();
}

static void render_play(void)
{
    char line[24];

    draw_world(&game);
    draw_meter();
    gfx_rect(SW - 66, 2, 48, 13, C_INK);
    star(SW - 62, 4, 1, C_YELLOW);
    snprintf(line, sizeof line, "%d/%d", game.stars, game.n_gates);
    gfx_text(SW - 49, 5, line, C_WHITE, 1);
    if (game.frame < 60 && (game.frame / 8) & 1)
        shadow_text(SW / 2, 40, mic_ok && !keys_only ? "SHOUT TO FLY!"
                                                     : "TAP SPACE TO FLY!",
                    C_WHITE, 2);
}

static void render_result(void)
{
    char line[40];
    int r = game_rating(&game);

    draw_sky(game.scroll);
    shadow_text(SW / 2, 14, "YOU DID IT!", C_YELLOW, 3);
    for (int i = 0; i < 3; i++)
        star(SW / 2 - 68 + i * 50, 48 + (i == 1 ? -6 : 0), 4,
             i < r ? C_YELLOW : RGB(60, 110, 170));
    snprintf(line, sizeof line, "%d OF %d STARS", game.stars, game.n_gates);
    shadow_text(SW / 2, 96, line, C_WHITE, 2);
    draw_bird(SW / 2 - 4, 134 - (int)(loud * 6.0f), 2, loud, 0);
    gfx_text_center(SW / 2, 157,
                    game.level + 1 < N_LEVELS
                        ? "ENTER: NEXT LEVEL     R: AGAIN"
                        : "ENTER OR R: AGAIN",
                    C_WHITE, 1);
}

/* Where a loudness in dB sits on the setup screen's bar: -80 .. 0 dB. */
static int db_x(float db, int x, int w)
{
    float t = (db + 80.0f) / 80.0f;
    return x + (int)((float)(w - 1) * (t < 0 ? 0 : t > 1 ? 1 : t));
}

static void render_setup(void)
{
    char line[64];
    int x = 20, w = 280, y = 44;

    gfx_clear(C_PANEL);
    gfx_text_center(SW / 2, 8, "MICROPHONE", C_YELLOW, 2);
    gfx_text_center(SW / 2, 28, plat_audio_info(), C_WHITE, 1);

    bar(x, y, w, 18, mic_ok ? (mic.db + 80.0f) / 80.0f : 0,
        mic.clip ? C_RED : C_GREEN);
    if (mic.calibrated) {
        gfx_rect(db_x(mic.floor_db, x, w), y - 3, 2, 24, RGB(120, 190, 255));
        gfx_rect(db_x(mic.roar_db, x, w), y - 3, 2, 24, C_ORANGE);
    }
    if (mic_ok) {
        snprintf(line, sizeof line, "NOW %d DB%s", (int)mic.db,
                 mic.clip ? "   TOO LOUD FOR THE MIC!" : "");
        gfx_text(x, y + 26, line, C_WHITE, 1);
        if (mic.calibrated)
            snprintf(line, sizeof line, "QUIET %d DB   ROAR %d DB",
                     (int)mic.floor_db, (int)mic.roar_db);
        else
            snprintf(line, sizeof line, "QUIET AND ROAR NOT SET YET");
        gfx_text(x, y + 38, line, C_WHITE, 1);
        gfx_text(x, y + 54, "FLYING POWER", C_WHITE, 1);
        bar(x + 84, y + 52, w - 84, 11, mic_level(&mic), C_YELLOW);
    } else {
        gfx_text(x, y + 26, "NO SOUND IS ARRIVING.", C_WHITE, 1);
        gfx_text(x, y + 38, "THE GAME STILL WORKS: TAP SPACE TO FLY.", C_WHITE,
                 1);
    }

    if (rec_n >= 0) {
        snprintf(line, sizeof line, "RECORDING... %d",
                 REC_SECONDS - rec_n / MIC_RATE);
        gfx_text(x, 118, line, C_RED, 1);
    } else if (rec_msg[0])
        gfx_text(x, 118, rec_msg, C_YELLOW, 1);

    gfx_text(x, 134, mic_ok ? "ENTER: SET QUIET AND ROAR" : "ENTER: TRY AGAIN",
             C_WHITE, 1);
    if (mic_ok)
        gfx_text(x, 146, "R: RECORD 5 SECONDS TO A FILE", C_WHITE, 1);
    gfx_text(x, 158, "ESC: BACK", C_WHITE, 1);
}

static void render_cal(void)
{
    char line[48];

    if (cal_phase == CAL_QUIET) {
        gfx_clear(RGB(30, 34, 80));
        gfx_text_center(SW / 2, 8, "SHHH...", C_WHITE, 4);
        draw_bird(SW / 2 - 4, 76, 2, 0, 1);
        gfx_text(SW / 2 + 22, 60 - ((tick / 10) % 3) * 3, "Z", C_WHITE, 1);
        gfx_text(SW / 2 + 30, 48 - ((tick / 10) % 3) * 3, "Z", C_WHITE, 2);
        gfx_text_center(SW / 2, 104, "STAY VERY QUIET", C_WHITE, 2);
        bar(60, 136, 200, 10, (float)cal_t / CAL_QUIET_FRAMES,
            RGB(120, 190, 255));
    } else if (cal_phase == CAL_ROAR) {
        float t = (mic.db + 80.0f) / 80.0f;
        gfx_clear(RGB(200, 60, 40));
        gfx_text_center(SW / 2, 12 + ((tick / 3) & 1), "ROAR!", C_YELLOW, 5);
        draw_bird(SW / 2 - 14, 74, 2, 1.0f, 0);
        gfx_text_center(SW / 2, 96, "AS LOUD AS YOU CAN", C_WHITE, 2);
        bar(60, 120, 200, 12, t, mic.clip ? C_WHITE : C_YELLOW);
        bar(60, 140, 200, 8, (float)cal_t / CAL_ROAR_FRAMES, C_WHITE);
    } else if (cal_phase == CAL_OK) {
        gfx_clear(RGB(40, 120, 70));
        gfx_text_center(SW / 2, 22, "GREAT ROAR!", C_YELLOW, 3);
        draw_bird(SW / 2 - 4, 74, 2, loud, 0);
        snprintf(line, sizeof line, "QUIET %d DB   ROAR %d DB",
                 (int)mic.floor_db, (int)mic.roar_db);
        gfx_text_center(SW / 2, 100, line, C_WHITE, 1);
        gfx_text_center(SW / 2, 132, cal_then_play ? "ENTER: FLY!" : "ENTER: OK",
                        C_WHITE, 2);
    } else {
        gfx_clear(C_PANEL);
        gfx_text_center(SW / 2, 22, "TOO QUIET", C_YELLOW, 3);
        gfx_text_center(SW / 2, 62, "I COULD NOT TELL YOUR ROAR", C_WHITE, 1);
        gfx_text_center(SW / 2, 74, "FROM THE ROOM.", C_WHITE, 1);
        snprintf(line, sizeof line, "QUIET %d DB   ROAR %d DB", (int)cal_floor,
                 (int)cal_roar);
        gfx_text_center(SW / 2, 94, line, C_WHITE, 1);
        gfx_text_center(SW / 2, 122, "ENTER: TRY AGAIN", C_WHITE, 2);
        gfx_text_center(SW / 2, 144, "SPACE: FLY WITH KEYS INSTEAD", C_WHITE, 1);
        gfx_text_center(SW / 2, 156, "ESC: BACK", C_WHITE, 1);
    }
}

void app_render(void)
{
    gfx_noclip();
    switch (state) {
    case S_TITLE: render_title(); break;
    case S_SETUP: render_setup(); break;
    case S_CAL: render_cal(); break;
    case S_PLAY: render_play(); break;
    case S_RESULT: render_result(); break;
    }
}
