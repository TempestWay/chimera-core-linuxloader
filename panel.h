#include "build/font.h"
static void text(int x, int y, const char *s, U color) {
  while (*s && x <= 624) {
    U c = (B)*s++;
    if (c < 128)
      for (int j = 0; j < 24; j++)
        for (int i = 0; i < 15; i++)
          if (font[c][j] & (1 << i))
            pixels[(y + j) * VIDEO_W + x + i] = color;
    x += 15;
  }
}
static void value(int y, const char *label, U v) {
  char buf[9] = {0};
  for (int i = 7; i >= 0; i--) {
    buf[i] = "0123456789ABCDEF"[v & 15];
    v >>= 4;
  }
  text(44, y, label, 0xffb8c9db);
  text(449, y, buf, 0xffffffff);
}
static void panel(void) {
  for (U i = 0; i < VIDEO_W * VIDEO_H; i++)
    pixels[i] = i < VIDEO_W * 6 ? 0xff62dfc1 : 0xff101c2a;
  text(44, 35, "LINDBERGH  /  BOOT DIAGNOSTICS", 0xff62dfc1);
  text(44, 78, ghost?"Ghost Squad Evolution":rambo?"Rambo (1.0)":gunGame?"The House of the Dead 4":"After Burner Climax   Rev B", 0xffffffff);
  value(139, "LinuxLoader CRC", boot.crc);
  value(174, "ELF entry", boot.entry);
  value(209, "PLT imports", boot.imports);
  value(244, "Program counter", boot.pc);
  value(279, "Instructions", boot.steps);
  value(314, "Input mask", keys);
  text(44, 383, "Startup interrupted", 0xffffc472);
  text(44, 422, "Diagnostic build  /  No gameplay", 0xffb8c9db);
}
