#include <stdio.h>
#include <stdio.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

// Based on http://devernay.free.fr/hacks/chip8/C8TECH10.HTM
void chip8_dis_one(uint16_t inst, char *buf, size_t buflen) {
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
  }
#undef WRITE
}

void chip8_dis(uint8_t *rom, size_t rom_size) {
  char instbuf[32];
  for (size_t offset = 0; offset < rom_size; offset += 2) {
    uint8_t *instdata = rom + offset;
    uint16_t inst = ((instdata[0]) << 8) + instdata[1];
    chip8_dis_one(inst, instbuf, sizeof(instbuf));

    printf("%04zx: %04x    %s\n", 0x200 + offset, inst, instbuf);
  }
}

int main(int argc, char *argv[]) {
  if (argc != 2) {
    fprintf(stderr, "usage: ./chip8-dis rom.ch8\n");
    return 1;
  }

  int fd = open(argv[1], O_RDONLY);
  if (fd < 0) {
    perror("open");
    return 1;
  }

  struct stat statbuf;
  if (fstat(fd, &statbuf) < 0) {
    perror("fstat");
    return 1;
  }

  uint8_t *rom = mmap(NULL, statbuf.st_size, PROT_READ, MAP_SHARED, fd, 0);
  if (rom == MAP_FAILED) {
    perror("mmap");
    return 1;
  }

  chip8_dis(rom, statbuf.st_size);

  return 0;
}
