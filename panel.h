#include "build/font.h"
// GLUT bitmap text in JenTest, positioned by the guest's raster transform.
static U newRaster=1,glyphCount,glyphColor;
static int glyphX,glyphY;
static struct {int x,y;U color,c;} glyphs[4096];
static void drawGlyphs(void){
  for(U g=0;g<glyphCount;g++){
    for(int j=0;j<24;j++)for(int i=0;i<10;i++){
      U x=glyphs[g].x+i,y=glyphs[g].y+j;
      if(x<VIDEO_W && y<VIDEO_H && (font[glyphs[g].c][j]&(3<<(i*3/2))))
        pixels[y*VIDEO_W+x]=glyphs[g].color;
    }
  }
  glyphCount=0;newRaster=1;
}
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
