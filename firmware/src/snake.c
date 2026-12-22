/* snake.c - see snake.h */
#include "snake.h"
#include <string.h>

static uint32_t rnd(snake_t *s) { s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5; return s->rng; }
static bool on_body(const snake_t *s, int x, int y, int n) {
    for (int i = 0; i < n; i++) if (s->x[i] == x && s->y[i] == y) return true;
    return false;
}
static void place_food(snake_t *s) {
    int free_cells = SNAKE_W * SNAKE_H - s->len;
    if (free_cells <= 0) { s->over = true; return; }
    int k = (int)(rnd(s) % (uint32_t)free_cells);          /* k-th free cell: always ends */
    for (int y = 0; y < SNAKE_H; y++) for (int x = 0; x < SNAKE_W; x++)
        if (!on_body(s, x, y, s->len) && k-- == 0) { s->food_x = (uint8_t)x; s->food_y = (uint8_t)y; return; }
}
void snake_new(snake_t *s, uint32_t seed) {
    memset(s, 0, sizeof *s);
    s->rng = seed ? seed : 1;
    s->len = 4;
    for (int i = 0; i < s->len; i++) { s->x[i] = (uint8_t)(SNAKE_W / 2 - i); s->y[i] = SNAKE_H / 2; }
    s->dir = s->next = DIR_RIGHT;
    place_food(s);
}
void snake_turn(snake_t *s, snake_dir_t d) {
    s->started = true;
    if (((int)d + 2) % 4 != (int)s->dir) s->next = d;       /* no U-turn */
}
void snake_step(snake_t *s) {
    static const int8_t DX[] = { 0, 1, 0, -1 }, DY[] = { -1, 0, 1, 0 };
    if (s->over || !s->started) return;
    s->dir = s->next;
    int x = s->x[0] + DX[s->dir], y = s->y[0] + DY[s->dir];
    bool eat = x == s->food_x && y == s->food_y;
    /* the tail leaves its cell during the same step, unless the snake grows */
    if (x < 0 || y < 0 || x >= SNAKE_W || y >= SNAKE_H || on_body(s, x, y, s->len - !eat)) { s->over = true; return; }
    if (eat) s->len++;
    for (int i = s->len - 1; i > 0; i--) { s->x[i] = s->x[i - 1]; s->y[i] = s->y[i - 1]; }
    s->x[0] = (uint8_t)x; s->y[0] = (uint8_t)y;
    if (eat) { s->score++; place_food(s); }
}
int snake_period_ms(const snake_t *s) { int p = 180 - s->score * 4; return p < 70 ? 70 : p; }
