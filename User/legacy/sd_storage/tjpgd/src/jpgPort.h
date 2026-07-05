#ifndef __JPGPORT_H
#define __JPGPORT_H

#include "ff.h"

int jpgDisplay(char *pic_name);
int mjpegPlay(const char *path, uint8_t fps);

#endif
