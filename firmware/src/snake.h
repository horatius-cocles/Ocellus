/* snake.h - the game. Pure logic (test/test_logic.c). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define SNAKE_W 30
#define SNAKE_H 17
typedef enum { DIR_UP = 0, DIR_RIGHT, DIR_DOWN, DIR_LEFT } snake_dir_t;
typedef struct {
    uint8_t x[SNAKE_W * SNAKE_H], y[SNAKE_W * SNAKE_H];   /* head first */
    int len, score;
    uint8_t food_x, food_y;
    snake_dir_t dir, next;
    bool over, started;
    uint32_t rng;
} snake_t;
void snake_new(snake_t *s, uint32_t seed);
void snake_turn(snake_t *s, snake_dir_t d);
void snake_step(snake_t *s);
int  snake_period_ms(const snake_t *s);
