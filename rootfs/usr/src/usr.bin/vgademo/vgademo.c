#include <stdio.h>
#include <string.h>
#include <sys/vga.h>

int main(void)
{
    char pixels[768];
    int row;
    int color;

    if (vga(VGA_ENTER, 0, 0, 0, 0) < 0) {
        puts("vgademo: run in the foreground on ttyv0");
        return 1;
    }
    memset(pixels, 0, 768);
    pixels[3] = 20;
    pixels[4] = 33;
    pixels[5] = 52;
    pixels[6] = 33;
    pixels[7] = 125;
    pixels[8] = 136;
    pixels[9] = 255;
    pixels[10] = 255;
    pixels[11] = 255;
    vga(VGA_PALETTE, pixels, 0, 0, 0);
    row = 0;
    while (row < VGA_HEIGHT) {
        color = 1;
        if (row < 24 || row >= 176)
            color = 2;
        memset(pixels, color, VGA_WIDTH);
        vga(VGA_WRITE, pixels, VGA_WIDTH, row * VGA_WIDTH, 0);
        row = row + 1;
    }
    vga(VGA_TEXT, "286BSD VGA DEMO", 15, 2568, 0x0302);
    vga(VGA_TEXT, "Press a key or click to return", 30, 58888, 0x0302);
    vga(VGA_PRESENT, 0, 0, 0, 0);
    if (vga(VGA_MOUSE_OPEN, 0, 0, 0, 3) < 0) {
        getchar();
        return 0;
    }
    while (vga(VGA_KEY, 0, 0, 0, 0) < 0) {
        if (vga(VGA_MOUSE_READ, pixels, 0, 0, 0) < 0 || pixels[5] != 0)
            return 0;
    }
    return 0;
}
