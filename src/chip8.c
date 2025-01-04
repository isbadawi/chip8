#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <SDL2/SDL.h>

#define SCREEN_WIDTH 64
#define SCREEN_HEIGHT 32
#define ROM_LOAD_ADDR 0x200
#define FONT_ADDR 0x50
#define INSTS_PER_SEC 700
#define USECS_IN_SEC 1000000
#define DT_UPDATE_INTERVAL_MSECS (1000/60) // 60 times per second

#define PIXEL_OFF 0x808080ff
#define PIXEL_ON  0xffffffff
#define PIXEL_SIZE 10

struct chip8_state {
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
  uint8_t pixels[SCREEN_WIDTH * SCREEN_HEIGHT];

  struct {
    uint8_t (*wait_for_key)(void);
  } callbacks;
} chip8;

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

void chip8_state_init(void) {
  memset(&chip8, 0, sizeof(chip8));
  memcpy(chip8.ram + FONT_ADDR, builtin_font_data, sizeof(builtin_font_data));
  chip8.pc = ROM_LOAD_ADDR;
}

int chip8_load_rom(char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp) {
    return -1;
  }

  struct stat buf;
  if (fstat(fileno(fp), &buf) < 0) {
    return -1;
  }
  fread(chip8.ram + ROM_LOAD_ADDR, 1, buf.st_size, fp);
  fclose(fp);
  return 0;
}

// SDL timer callback to implement the delay timer register.
Uint32 chip8_update_timers(Uint32 interval, void *param) {
  if (chip8.regs.dt) {
    chip8.regs.dt--;
  }
  if (chip8.regs.st) {
    chip8.regs.st--;
    // TODO: play a sound with SDL
    printf("\a");
    fflush(stdout);
  }
  return DT_UPDATE_INTERVAL_MSECS;
}

static uint8_t bit_get(uint8_t bitmap, int i) {
  return (bitmap >> (7 - i)) & 0x1;
}

void chip8_exec_one(void) {
  uint8_t *instdata = chip8.ram + chip8.pc;
  chip8.pc += 2;

  uint16_t inst = ((instdata[0]) << 8) + instdata[1];

  uint16_t addr = inst & 0x0fff;
  uint8_t x = (inst & 0x0f00) >> 8;
  uint8_t y = (inst & 0x00f0) >> 4;
  uint8_t kk = inst & 0x00ff;
  uint8_t n = inst & 0x000f;

#define TODO(op) assert(0 && "Not implemented: " op);
  if (inst == 0x00E0) {
    // CLS
    memset(chip8.pixels, 0, sizeof(chip8.pixels));
  } else if (inst == 0x00EE) {
    // RET
    chip8.pc = chip8.stack[--chip8.sp];
  } else if ((inst & 0xf000) == 0) {
    TODO("SYS addr");
  } else if ((inst & 0xf000) == 0x1000) {
    // JP addr
    chip8.pc = addr;
  } else if ((inst & 0xf000) == 0x2000) {
    // CALL addr
    chip8.stack[chip8.sp++] = chip8.pc;
    chip8.pc = addr;
  } else if ((inst & 0xf000) == 0x3000) {
    // SE Vx, byte
    if (chip8.regs.gpr[x] == kk) {
      chip8.pc += 2;
    }
  } else if ((inst & 0xf000) == 0x4000) {
    // SNE Vx, byte
    if (chip8.regs.gpr[x] != kk) {
      chip8.pc += 2;
    }
  } else if ((inst & 0xf00f) == 0x5000) {
    // SE Vx, Vy
    if (chip8.regs.gpr[x] == chip8.regs.gpr[y]) {
      chip8.pc += 2;
    }
  } else if ((inst & 0xf000) == 0x6000) {
    // LD Vx, byte
    chip8.regs.gpr[x] = kk;
  } else if ((inst & 0xf000) == 0x7000) {
    // ADD Vx, byte
    chip8.regs.gpr[x] += kk;
    // n.b. intentionally not setting VF on overflow.
  } else if ((inst & 0xf00f) == 0x8000) {
    // LD Vx, Vy
    chip8.regs.gpr[x] = chip8.regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8001) {
    TODO("OR Vx, Vy");
  } else if ((inst & 0xf00f) == 0x8002) {
    // AND Vx, Vy
    chip8.regs.gpr[x] &= chip8.regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8003) {
    // XOR Vx, Vy
    chip8.regs.gpr[x] ^= chip8.regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8004) {
    // ADD Vx, Vy
    uint16_t sum = chip8.regs.gpr[x] + chip8.regs.gpr[y];
    chip8.regs.gpr[0xf] = sum > 255;
    chip8.regs.gpr[x] = sum & 0xff;
  } else if ((inst & 0xf00f) == 0x8005) {
    // SUB Vx, Vy
    chip8.regs.gpr[0xf] = chip8.regs.gpr[x] > chip8.regs.gpr[y];
    chip8.regs.gpr[x] -= chip8.regs.gpr[y];
  } else if ((inst & 0xf00f) == 0x8006) {
    // SHR Vx {, Vy}
    chip8.regs.gpr[0xf] = chip8.regs.gpr[x] & 0x1;
    chip8.regs.gpr[x] >>= 1;
  } else if ((inst & 0xf00f) == 0x8007) {
    TODO("SUBN Vx, Vy");
  } else if ((inst & 0xf00f) == 0x800E) {
    // SHL Vx {, Vy}
    chip8.regs.gpr[0xf] = (chip8.regs.gpr[x] & 0x80) != 0;
    chip8.regs.gpr[x] <<= 1;
  } else if ((inst & 0xf00f) == 0x9000) {
    // SNE Vx, Vy
    if (chip8.regs.gpr[x] != chip8.regs.gpr[y]) {
      chip8.pc += 2;
    }
  } else if ((inst & 0xf000) == 0xA000) {
    // LD I, addr
    chip8.regs.addr = addr;
  } else if ((inst & 0xf000) == 0xB000) {
    TODO("JP V0, addr");
  } else if ((inst & 0xf000) == 0xC000) {
    // RND Vx, byte
    chip8.regs.gpr[x] = (rand() % 256) & kk;
  } else if ((inst & 0xf000) == 0xD000) {
    // DRW Vx, Vy, nibble
    uint8_t vx = chip8.regs.gpr[x] % SCREEN_WIDTH;
    uint8_t vy = chip8.regs.gpr[y] % SCREEN_HEIGHT;
    chip8.regs.gpr[0xf] = 0;

    for (uint8_t row = vy; row < vy + n; ++row) {
      if (row >= SCREEN_HEIGHT) {
        break;
      }
      uint8_t sprite_row = chip8.ram[chip8.regs.addr + row - vy];
      for (uint8_t col = vx; col < vx + 8; ++col) {
        if (col >= SCREEN_WIDTH) {
          break;
        }
        uint8_t *screen_pixel = &chip8.pixels[row * SCREEN_WIDTH + col];
        uint8_t sprite_pixel = bit_get(sprite_row, col - vx);
        if (sprite_pixel) {
          if (*screen_pixel) {
            *screen_pixel = 0;
            chip8.regs.gpr[0xf] = 1;
          } else {
            *screen_pixel = 1;
          }
        }
      }
    }

  } else if ((inst & 0xf0ff) == 0xE09E) {
    // SKP Vx
    if (chip8.keypad[chip8.regs.gpr[x]]) {
      chip8.pc += 2;
    }
  } else if ((inst & 0xf0ff) == 0xE0A1) {
    // SKNP Vx
    if (!chip8.keypad[chip8.regs.gpr[x]]) {
      chip8.pc += 2;
    }
  } else if ((inst & 0xf0ff) == 0xF007) {
    // LD Vx, DT
    chip8.regs.gpr[x] = chip8.regs.dt;
  } else if ((inst & 0xf0ff) == 0xF00A) {
    // LD Vx, K
    chip8.regs.gpr[x] = chip8.callbacks.wait_for_key();
  } else if ((inst & 0xf0ff) == 0xF015) {
    // LD DT, Vx
    chip8.regs.dt = chip8.regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF018) {
    // LD ST, Vx
    chip8.regs.st = chip8.regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF01E) {
    // ADD I, Vx
    chip8.regs.addr += chip8.regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF029) {
    // LD F, Vx
    chip8.regs.addr = FONT_ADDR + 5 * chip8.regs.gpr[x];
  } else if ((inst & 0xf0ff) == 0xF033) {
    // LD B, Vx
    uint8_t val = chip8.regs.gpr[x];
    uint8_t mem[3] = {(val / 100) % 10, (val / 10) % 10, val % 10};
    memcpy(chip8.ram + chip8.regs.addr, mem, sizeof(mem));
  } else if ((inst & 0xf0ff) == 0xF055) {
    // LD [I], Vx
    memcpy(chip8.ram + chip8.regs.addr, chip8.regs.gpr, x + 1);
  } else if ((inst & 0xf0ff) == 0xF065) {
    // LD Vx, [I]
    memcpy(chip8.regs.gpr, chip8.ram + chip8.regs.addr, x + 1);
  }

  usleep((1.0 / INSTS_PER_SEC) * USECS_IN_SEC);
}

// hex -> qwerty keyboard layout
// 1 2 3 c    1 2 3 4
// 4 5 6 d    q w e r
// 7 8 9 e    a s d f
// a 0 b f    z x c v
SDL_Scancode hex_to_qwerty_keys[16] = {
  SDL_SCANCODE_X,
  SDL_SCANCODE_1,
  SDL_SCANCODE_2,
  SDL_SCANCODE_3,
  SDL_SCANCODE_Q,
  SDL_SCANCODE_W,
  SDL_SCANCODE_E,
  SDL_SCANCODE_A,
  SDL_SCANCODE_S,
  SDL_SCANCODE_D,
  SDL_SCANCODE_Z,
  SDL_SCANCODE_C,
  SDL_SCANCODE_4,
  SDL_SCANCODE_R,
  SDL_SCANCODE_F,
  SDL_SCANCODE_V,
};

static SDL_Scancode hex_to_qwerty_key(uint8_t hex_key) {
  assert(hex_key <= 0xf);
  return hex_to_qwerty_keys[hex_key];
}

static uint8_t qwerty_to_hex_key(SDL_Scancode qwerty_key) {
  for (uint8_t i = 0; i < 16; ++i) {
    if (hex_to_qwerty_keys[i] == qwerty_key) {
      return i;
    }
  }
  return 255;
}

static uint8_t wait_for_key(void) {
  SDL_Event event;
  while (true) {
    SDL_WaitEvent(&event);
    if (event.type == SDL_KEYDOWN) {
      uint8_t key = qwerty_to_hex_key(event.key.keysym.scancode);
      if (key != 255) {
        return key;
      }
    }
  }
}

int main(int argc, char* argv[]) {
  if (argc != 2) {
    fprintf(stderr, "usage: ./chip8 rom.ch8\n");
    return 1;
  }

  // TODO: set a deterministic seed for testing
  srand(time(NULL));

  chip8_state_init();
  if (chip8_load_rom(argv[1]) < 0) {
    perror("failed to load rom");
  }

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) {
    fprintf(stderr, "could not initialize sdl2: %s\n", SDL_GetError());
    return 1;
  }

  SDL_Window *window;
  SDL_Renderer *renderer;
  if (SDL_CreateWindowAndRenderer(
        SCREEN_WIDTH * PIXEL_SIZE,
        SCREEN_HEIGHT * PIXEL_SIZE,
        0, &window, &renderer) < 0) {
    fprintf(stderr, "could not create window: %s\n", SDL_GetError());
    return 1;
  }

  SDL_SetRenderDrawColor(renderer, 128, 128, 128, 255);
  SDL_RenderClear(renderer);
  SDL_RenderPresent(renderer);

  SDL_Texture *texture = SDL_CreateTexture(
      renderer,
      SDL_PIXELFORMAT_RGBA8888,
      SDL_TEXTUREACCESS_STREAMING,
      SCREEN_WIDTH,
      SCREEN_HEIGHT);
  if (!texture) {
    fprintf(stderr, "could not create texture: %s\n", SDL_GetError());
    return 1;
  }

  bool quit = false;

  Uint32 sdl_pixels[SCREEN_WIDTH * SCREEN_HEIGHT];

  SDL_AddTimer(DT_UPDATE_INTERVAL_MSECS, chip8_update_timers, NULL);

  chip8.callbacks.wait_for_key = wait_for_key;

  while (!quit) {
    const uint8_t *keyboard = SDL_GetKeyboardState(NULL);
    for (uint8_t i = 0; i < 16; ++i) {
      chip8.keypad[i] = keyboard[hex_to_qwerty_key(i)];
    }
    chip8_exec_one();

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      switch (event.type) {
      case SDL_QUIT:
        quit = true;
      }
    }

    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; ++i) {
      sdl_pixels[i] = chip8.pixels[i] ? PIXEL_ON : PIXEL_OFF;
    }

    SDL_UpdateTexture(texture, NULL, sdl_pixels, SCREEN_WIDTH * 4);
    SDL_RenderClear(renderer);
    // n.b. SDL_RenderCopy stretches the texture to fit the screen
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
  }

  SDL_Quit();

  return 0;
}
