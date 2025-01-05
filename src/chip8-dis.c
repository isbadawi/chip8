#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>

#include "chip8.h"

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

  size_t rom_size = statbuf.st_size;

  uint8_t *rom = mmap(NULL, rom_size, PROT_READ, MAP_SHARED, fd, 0);
  if (rom == MAP_FAILED) {
    perror("mmap");
    return 1;
  }

  char instbuf[32];
  for (size_t offset = 0; offset < rom_size; offset += 2) {
    uint8_t *instdata = rom + offset;
    chip8_dis_one(instdata, instbuf, sizeof(instbuf));

    printf("%04zx: %02x %02x    %s\n",
        0x200 + offset, instdata[0], instdata[1], instbuf);
  }

  return 0;
}
