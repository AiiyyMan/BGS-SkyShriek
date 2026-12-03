/* The rules of a flight, with no drawing and no microphone: each step takes
 * how loud the player is (0 to 1) and moves the world on by one frame. */
#ifndef GAME_H
#define GAME_H

#define N_LEVELS 6
#define MAX_GATES 12

#define PLAY_TOP 0     /* the sky starts here */
#define GROUND_Y 152   /* and the ground here */
#define BIRD_X 64      /* the bird stays at this screen column */
#define BIRD_HW 10     /* half the bird's width and height, for bumping */
#define BIRD_HH 7
#define GATE_W 26

enum { GATE_AHEAD, GATE_STAR, GATE_BONK };

typedef struct {
    float x;      /* left edge, in world pixels */
    int gap_y;    /* middle of the gap */
    int gap_h;
    int state;
} Gate;

typedef struct {
    int level;    /* 0 .. N_LEVELS-1 */
    float speed;  /* pixels per frame */
    float scroll; /* world pixel at the left edge of the screen */
    float y, vy;  /* the bird's middle */
    Gate gates[MAX_GATES];
    int n_gates;
    float finish_x;
    int stars;
    int bonk;     /* frames of dizziness left */
    int cheer;    /* frames left of the sparkle after a star */
    int done;
    int frame;
} Game;

void game_start(Game *g, int level);
void game_step(Game *g, float loud);
int game_rating(const Game *g); /* 1 to 3 big stars; there is no way to fail */

#endif
