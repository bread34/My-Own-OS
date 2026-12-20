#ifndef KERNEL_FBCON_H
#define KERNEL_FBCON_H
#include <kernel/types.h>
int  fbcon_init_text(void);                     
int  fbcon_init_fb(uint64_t phys, uint32_t width, uint32_t height, uint32_t pitch,
                   uint32_t bpp);               
bool fbcon_ready(void);
void fbcon_putc(char c);
void fbcon_write(const char *s, size_t n);
void fbcon_clear(void);
void fbcon_set_colors(uint32_t fg, uint32_t bg);   
void fbcon_get_size(uint32_t *cols, uint32_t *rows);
#endif 
