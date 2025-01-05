#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "chip8.h"

#define ROM_LOAD_ADDR 0x200
#define FONT_ADDR 0x50
#define INSTS_PER_SEC 700
#define USECS_IN_SEC 1000000

// Font data from https://tobiasvl.github.io/blog/write-a-chip-8-emulator/
uint8_t builtin_font_data[] = {
    0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
    0x20, 0x60, 0x20, 0x20, 0x70, // 1
    0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
    0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
    0x90, 0x90, 0xF0, 0x10, 0x10, // 4
    0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
    0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
    0xF0, 0x10, 0x20, 0x40, 0x40, // 7
    0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
    0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
    0xF0, 0x90, 0xF0, 0x90, 0x90, // A
    0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
    0xF0, 0x80, 0x80, 0x80, 0xF0, // C
    0xE0, 0x90, 0x90, 0x90, 0xE0, // D
    0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
    0xF0, 0x80, 0xF0, 0x80, 0x80  // F
};

void chip8_state_init(struct chip8 *chip8) {
  memset(chip8, 0, sizeof(*chip8));
  memcpy(chip8->ram + FONT_ADDR, builtin_font_data, sizeof(builtin_font_data));
  chip8->pc = ROM_LOAD_ADDR;
}

int chip8_load_rom(struct chip8 *chip8, char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp) {
    return -1;
  }

  struct stat buf;
  if (fstat(fileno(fp), &buf) < 0) {
    return -1;
  }
  fread(chip8->ram + ROM_LOAD_ADDR, 1, buf.st_size, fp);
  fclose(fp);
  return 0;
}

void chip8_update_timers(struct chip8 *chip8) {
  if (chip8->regs.dt) {
    chip8->regs.dt--;
  }
  if (chip8->regs.st) {
    chip8->regs.st--;
    // TODO: play a sound with SDL
    printf("\a");
    fflush(stdout);
  }
}

static uint8_t bit_get(uint8_t bitmap, int i) {
  return (bitmap >> (7 - i)) & 0x1;
}

void chip8_exec_one(struct chip8 *chip8) {
  uint8_t *instdata = chip8->ram + chip8->pc;
  chip8->pc += 2;

  uint16_t inst = ((instdata[0]) << 8) + instdata[1];

  uint16_t addr = inst & 0x0fff;
  uint8_t x = (inst & 0x0f00) >> 8;
  uint8_t y = (inst & 0x00f0) >> 4;
  uint8_t kk = inst & 0x00ff;
  uint8_t n = inst & 0x000f;

  if (inst == 0x00E0) {
    // CLS
    memset(chip8->pixels, 0, sizeof(chip8->pixels));
  } else if (inst == 0x00EE) {
    // RET
    chip8->pc = chip8->stack[--chip8->sp];
  } else if ((inst & 0xf000) == 0) {
    assert(0 && "Not implemented: SYS addr");
  } else if ((inst & 0xf000) == 0x1000) {
    // JP addr
    chip8->pc = addr;
  } else if ((inst & 0xf000) == 0x2000) {
    // CALL addr
    chip8->stack[chip8->sp++] = chip8->pc;
    chip8->pc = addr;
  } else if ((inst & 0xf000) == 0x3000) {
    // SE Vx, byte
    if (chip8->regs.gpr[x] == kk) {
      chip8->pc += 2;
    }
  } else if ((inst & 0xf000) == 0x4000) {
    // SNE Vx, byte
    if (chip8->regs.gpr[x] != kk) {
      chip8->pc += 2;
    }
  } else if ((inst & 0xf00f) == 0x5000) {
    // SE Vx, Vy
    if (chip8->regs.gpr[x] == chip8->regs.gpr[y]) {
      chip8->pc += 2;
    }
  } else if ((inst & 0xf000) == 0x6000) {
    // LD Vx, byte
    chip8->regs.gpr[x] = kk;
  } else if ((inst & 0xf000) == 0x7000) {
    // ADD Vx, byte
    chip8->regs.gpr[x] += kk;
    // n.b. intentionally not setting VF on overflow.
  } else if ((inst & 0xf00f) == 0x8000) {
    // LD Vx, Vy
    chip8->regs.gpr[x] = chip8->regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8001) {
    // OR Vx, Vy
    chip8->regs.gpr[x] |= chip8->regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8002) {
    // AND Vx, Vy
    chip8->regs.gpr[x] &= chip8->regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8003) {
    // XOR Vx, Vy
    chip8->regs.gpr[x] ^= chip8->regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8004) {
    // ADD Vx, Vy
    uint16_t sum = chip8->regs.gpr[x] + chip8->regs.gpr[y];
    chip8->regs.gpr[0xf] = sum > 255;
    chip8->regs.gpr[x] = sum & 0xff;
  } else if ((inst & 0xf00f) == 0x8005) {
    // SUB Vx, Vy
    chip8->regs.gpr[0xf] = chip8->regs.gpr[x] > chip8->regs.gpr[y];
    chip8->regs.gpr[x] -= chip8->regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8006) {
    // SHR Vx {, Vy}
    chip8->regs.gpr[0xf] = chip8->regs.gpr[x] & 0x1;
    chip8->regs.gpr[x] >>= 1;
  } else if ((inst & 0xf00f) == 0x8007) {
    // SUBN Vx, Vy
    chip8->regs.gpr[0xf] = chip8->regs.gpr[y] > chip8->regs.gpr[x];
    chip8->regs.gpr[x] = chip8->regs.gpr[y] - chip8->regs.gpr[x];
  } else if ((inst & 0xf00f) == 0x800E) {
    // SHL Vx {, Vy}
    chip8->regs.gpr[0xf] = (chip8->regs.gpr[x] & 0x80) != 0;
    chip8->regs.gpr[x] <<= 1;
  } else if ((inst & 0xf00f) == 0x9000) {
    // SNE Vx, Vy
    if (chip8->regs.gpr[x] != chip8->regs.gpr[y]) {
      chip8->pc += 2;
    }
  } else if ((inst & 0xf000) == 0xA000) {
    // LD I, addr
    chip8->regs.addr = addr;
  } else if ((inst & 0xf000) == 0xB000) {
    // JP V0, addr
    chip8->pc = addr + chip8->regs.gpr[0];
  } else if ((inst & 0xf000) == 0xC000) {
    // RND Vx, byte
    chip8->regs.gpr[x] = (rand() % 256) & kk;
  } else if ((inst & 0xf000) == 0xD000) {
    // DRW Vx, Vy, nibble
    uint8_t vx = chip8->regs.gpr[x] % CHIP8_SCREEN_WIDTH;
    uint8_t vy = chip8->regs.gpr[y] % CHIP8_SCREEN_HEIGHT;
    chip8->regs.gpr[0xf] = 0;

    for (uint8_t row = vy; row < vy + n; ++row) {
      if (row >= CHIP8_SCREEN_HEIGHT) {
        break;
      }
      uint8_t sprite_row = chip8->ram[chip8->regs.addr + row - vy];
      for (uint8_t col = vx; col < vx + 8; ++col) {
        if (col >= CHIP8_SCREEN_WIDTH) {
          break;
        }
        uint8_t *screen_pixel = &chip8->pixels[row * CHIP8_SCREEN_WIDTH + col];
        uint8_t sprite_pixel = bit_get(sprite_row, col - vx);
        if (sprite_pixel) {
          if (*screen_pixel) {
            *screen_pixel = 0;
            chip8->regs.gpr[0xf] = 1;
          } else {
            *screen_pixel = 1;
          }
        }
      }
    }

  } else if ((inst & 0xf0ff) == 0xE09E) {
    // SKP Vx
    if (chip8->keypad[chip8->regs.gpr[x]]) {
      chip8->pc += 2;
    }
  } else if ((inst & 0xf0ff) == 0xE0A1) {
    // SKNP Vx
    if (!chip8->keypad[chip8->regs.gpr[x]]) {
      chip8->pc += 2;
    }
  } else if ((inst & 0xf0ff) == 0xF007) {
    // LD Vx, DT
    chip8->regs.gpr[x] = chip8->regs.dt;
  } else if ((inst & 0xf0ff) == 0xF00A) {
    // LD Vx, K
    chip8->regs.gpr[x] = chip8->callbacks.wait_for_key();
  } else if ((inst & 0xf0ff) == 0xF015) {
    // LD DT, Vx
    chip8->regs.dt = chip8->regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF018) {
    // LD ST, Vx
    chip8->regs.st = chip8->regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF01E) {
    // ADD I, Vx
    chip8->regs.addr += chip8->regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF029) {
    // LD F, Vx
    chip8->regs.addr = FONT_ADDR + 5 * chip8->regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF033) {
    // LD B, Vx
    uint8_t val = chip8->regs.gpr[x];
    uint8_t mem[3] = {(val / 100) % 10, (val / 10) % 10, val % 10};
    memcpy(chip8->ram + chip8->regs.addr, mem, sizeof(mem));
  } else if ((inst & 0xf0ff) == 0xF055) {
    // LD [I], Vx
    memcpy(chip8->ram + chip8->regs.addr, chip8->regs.gpr, x + 1);
  } else if ((inst & 0xf0ff) == 0xF065) {
    // LD Vx, [I]
    memcpy(chip8->regs.gpr, chip8->ram + chip8->regs.addr, x + 1);
  }

  usleep((1.0 / INSTS_PER_SEC) * USECS_IN_SEC);
}

// Based on http://devernay.free.fr/hacks/chip8/C8TECH10.HTM
void chip8_dis_one(uint8_t *instdata, char *buf, size_t buflen) {
  uint16_t inst = ((instdata[0]) << 8) + instdata[1];

  uint16_t addr = inst & 0x0fff;
  uint16_t x = (inst & 0x0f00) >> 8;
  uint16_t y = (inst & 0x00f0) >> 4;
  uint16_t kk = inst & 0x00ff;
  uint16_t n = inst & 0x000f;
#define WRITE(...) snprintf(buf, buflen, __VA_ARGS__)
  if (inst == 0x00E0) {
    WRITE("CLS");
  } else if (inst == 0x00EE) {
    WRITE("RET");
  } else if ((inst & 0xf000) == 0) {
    WRITE("SYS  0x%x", addr);
  } else if ((inst & 0xf000) == 0x1000) {
    WRITE("JP   0x%x", addr);
  } else if ((inst & 0xf000) == 0x2000) {
    WRITE("CALL 0x%x", addr);
  } else if ((inst & 0xf000) == 0x3000) {
    WRITE("SE   V%x, 0x%x", x, kk);
  } else if ((inst & 0xf000) == 0x4000) {
    WRITE("SNE  V%x, 0x%x", x, kk);
  } else if ((inst & 0xf00f) == 0x5000) {
    WRITE("SNE  V%x, V%x", x, y);
  } else if ((inst & 0xf000) == 0x6000) {
    WRITE("LD   V%x, 0x%x", x, kk);
  } else if ((inst & 0xf000) == 0x7000) {
    WRITE("ADD  V%x, 0x%x", x, kk);
  } else if ((inst & 0xf00f) == 0x8000) {
    WRITE("LD   V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x8001) {
    WRITE("OR   V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x8002) {
    WRITE("AND  V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x8003) {
    WRITE("XOR  V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x8004) {
    WRITE("ADD  V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x8005) {
    WRITE("SUB  V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x8006) {
    WRITE("SHR  V%x {, V%x}", x, y);
  } else if ((inst & 0xf00f) == 0x8007) {
    WRITE("SUBN V%x, V%x", x, y);
  } else if ((inst & 0xf00f) == 0x800E) {
    WRITE("SHL  V%x {, V%x}", x, y);
  } else if ((inst & 0xf00f) == 0x9000) {
    WRITE("SNE  V%x, V%x", x, y);
  } else if ((inst & 0xf000) == 0xA000) {
    WRITE("LD    I, 0x%x", addr);
  } else if ((inst & 0xf000) == 0xB000) {
    WRITE("JP   V0, 0x%x", addr);
  } else if ((inst & 0xf000) == 0xC000) {
    WRITE("RND  V%x, 0x%x", x, kk);
  } else if ((inst & 0xf000) == 0xD000) {
    WRITE("DRW  V%x, V%x, 0x%x", x, y, n);
  } else if ((inst & 0xf0ff) == 0xE09E) {
    WRITE("SKP  V%x", x);
  } else if ((inst & 0xf0ff) == 0xE0A1) {
    WRITE("SKNP V%x", x);
  } else if ((inst & 0xf0ff) == 0xF007) {
    WRITE("LD   V%x, DT", x);
  } else if ((inst & 0xf0ff) == 0xF00A) {
    WRITE("LD   V%x, K", x);
  } else if ((inst & 0xf0ff) == 0xF015) {
    WRITE("LD   DT, V%x", x);
  } else if ((inst & 0xf0ff) == 0xF018) {
    WRITE("LD   ST, V%x", x);
  } else if ((inst & 0xf0ff) == 0xF01E) {
    WRITE("ADD   I, V%x", x);
  } else if ((inst & 0xf0ff) == 0xF029) {
    WRITE("LD   F, V%x", x);
  } else if ((inst & 0xf0ff) == 0xF033) {
    WRITE("LD   B, V%x", x);
  } else if ((inst & 0xf0ff) == 0xF055) {
    WRITE("LD   [I], V%x", x);
  } else if ((inst & 0xf0ff) == 0xF065) {
    WRITE("LD   V%x, [I]", x);
  } else {
    WRITE("<data>");
  }
#undef WRITE
}
