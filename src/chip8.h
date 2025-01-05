#pragma once

#include <stdint.h>
#include <stdbool.h>

#define CHIP8_SCREEN_WIDTH 64
#define CHIP8_SCREEN_HEIGHT 32
#define CHIP8_TIMER_UPDATE_INTERVAL_MSECS (1000 / 60) // 60 times per second

struct chip8 {
  uint8_t ram[4096];
  struct {
    uint16_t addr;
    uint8_t gpr[16];
    uint8_t dt;
    uint8_t st;
  } regs;

  uint8_t sp;
  uint16_t pc;
  uint16_t stack[16];

  uint8_t keypad[16];

  // 64 x 32 pixels, each pixel either 0 or 1.
  // TODO: store as a bitmap?
  uint8_t pixels[CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT];

  struct {
    uint8_t (*wait_for_key)(void);
  } callbacks;
} chip8;

void chip8_state_init(struct chip8 *chip8);
int chip8_load_rom(struct chip8 *chip8, char *path);

// Caller should arrange to invoke this function every
// CHIP8_TIMER_UPDATE_INTERVAL_MSECS milliseconds.
void chip8_update_timers(struct chip8 *chip8);

void chip8_exec_one(struct chip8 *chip8);

void chip8_dis_one(uint8_t *instdata, char *buf, size_t buflen);
