#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include <getopt.h>

#include <SDL.h>

#include "chip8.h"

#define PIXEL_OFF 0x808080ff
#define PIXEL_ON 0xffffffff
#define PIXEL_SIZE 10

// hex -> qwerty keyboard layout
// 1 2 3 c    1 2 3 4
// 4 5 6 d    q w e r
// 7 8 9 e    a s d f
// a 0 b f    z x c v
SDL_Scancode hex_to_qwerty_keys[16] = {
    SDL_SCANCODE_X, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
    SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_A,
    SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_Z, SDL_SCANCODE_C,
    SDL_SCANCODE_4, SDL_SCANCODE_R, SDL_SCANCODE_F, SDL_SCANCODE_V,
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

Uint32 update_timers(Uint32 interval __attribute__((unused)), void *param) {
  struct chip8 *chip8 = param;
  chip8_update_timers(chip8);
  return CHIP8_TIMER_UPDATE_INTERVAL_MSECS;
}

struct chip8 chip8;

static struct option long_options[] = {
  {"debug", no_argument, NULL, 'd'},
  {NULL, 0, NULL, 0}
};

int main(int argc, char *argv[]) {
  bool debug_flag = false;

  char ch;
  while ((ch = getopt_long(argc, argv, "d", long_options, NULL)) != -1) {
    switch (ch) {
    case 'd': debug_flag = true; break;
    }
  }

  if (optind >= argc) {
    fprintf(stderr, "usage: ./chip8 [--debug] rom.ch8\n");
    return 1;
  }

  // TODO: set a deterministic seed for testing
  srand(time(NULL));

  chip8_state_init(&chip8);
  chip8.callbacks.wait_for_key = wait_for_key;
  if (chip8_load_rom(&chip8, argv[optind]) < 0) {
    perror("failed to load rom");
  }

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) {
    fprintf(stderr, "could not initialize sdl2: %s\n", SDL_GetError());
    return 1;
  }

  SDL_Window *window;
  SDL_Renderer *renderer;
  if (SDL_CreateWindowAndRenderer(CHIP8_SCREEN_WIDTH * PIXEL_SIZE,
                                  CHIP8_SCREEN_HEIGHT * PIXEL_SIZE, 0, &window,
                                  &renderer) < 0) {
    fprintf(stderr, "could not create window: %s\n", SDL_GetError());
    return 1;
  }

  SDL_SetRenderDrawColor(renderer, 128, 128, 128, 255);
  SDL_RenderClear(renderer);
  SDL_RenderPresent(renderer);

  SDL_Texture *texture = SDL_CreateTexture(
      renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING,
      CHIP8_SCREEN_WIDTH, CHIP8_SCREEN_HEIGHT);
  if (!texture) {
    fprintf(stderr, "could not create texture: %s\n", SDL_GetError());
    return 1;
  }

  bool quit = false;

  Uint32 sdl_pixels[CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT];

  SDL_AddTimer(CHIP8_TIMER_UPDATE_INTERVAL_MSECS, update_timers, &chip8);

  enum {
    EXEC_STOPPED,
    EXEC_STEP,
    EXEC_CONTINUE,
  } exec_state = debug_flag ? EXEC_STOPPED : EXEC_CONTINUE;

  while (!quit) {
    if (debug_flag) {
      while (exec_state == EXEC_STOPPED) {
        uint8_t *instdata = chip8.ram + chip8.pc;
        char instbuf[32];
        chip8_dis_one(instdata, instbuf, sizeof(instbuf));
        printf("%04x: %02x %02x    %s\n",
          chip8.pc, instdata[0], instdata[1], instbuf);

        printf("(chip8) ");
        fflush(stdout);

        char *line = NULL;
        size_t len = 0;
        getline(&line, &len, stdin);

        if (!strcmp(line, "continue\n")) {
          exec_state = EXEC_CONTINUE;
        } else if (!strcmp(line, "next\n")) {
          exec_state = EXEC_STEP;
        } else if (!strcmp(line, "info registers\n")) {
          for (uint8_t i = 0; i < 16; ++i) {
            printf("V%X = 0x%x\n", i, chip8.regs.gpr[i]);
          }
          printf("I  = 0x%x\n", chip8.regs.addr);
          printf("PC = 0x%x\n", chip8.pc);
        }
      }
    }

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      switch (event.type) {
      case SDL_KEYDOWN:
        if (debug_flag &&
            exec_state == EXEC_CONTINUE &&
            event.key.keysym.scancode == SDL_SCANCODE_C &&
            (event.key.keysym.mod & KMOD_LCTRL)) {
          exec_state = EXEC_STOPPED;
        }
        break;
      case SDL_QUIT:
        quit = true;
        break;
      }
    }

    if (exec_state == EXEC_STOPPED) {
      continue;
    }

    // Only redraw the screen after DRW instructions.
    bool redraw = (*(chip8.ram + chip8.pc) & 0xf0) == 0xD0;

    const uint8_t *keyboard = SDL_GetKeyboardState(NULL);
    for (uint8_t i = 0; i < 16; ++i) {
      chip8.keypad[i] = keyboard[hex_to_qwerty_key(i)];
    }
    chip8_exec_one(&chip8);

    if (exec_state == EXEC_STEP) {
      exec_state = EXEC_STOPPED;
    }

    if (!redraw) {
      continue;
    }

    for (int i = 0; i < CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT; ++i) {
      sdl_pixels[i] = chip8.pixels[i] ? PIXEL_ON : PIXEL_OFF;
    }

    SDL_UpdateTexture(texture, NULL, sdl_pixels, CHIP8_SCREEN_WIDTH * 4);
    SDL_RenderClear(renderer);
    // n.b. SDL_RenderCopy stretches the texture to fit the screen
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
  }

  SDL_Quit();

  return 0;
}
