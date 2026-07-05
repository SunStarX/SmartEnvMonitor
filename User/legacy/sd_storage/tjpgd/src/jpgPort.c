
#include <stdio.h>
#include <string.h>
#include "stdint.h"

#include "stm32f10x.h"
#include "./lcd/bsp_ili9341_lcd.h"
#include "./tjpgd/src/tjpgd.h"
#include "./tjpgd/src/jpgPort.h"
#include "ff.h"

typedef struct {
    FIL *fp;
    BYTE *fbuf;
    UINT wfbuf;
} IODEV;

static BYTE s_jpgWorkBuf[7 * 1024];
static uint8_t s_quietOutput = 0;

static void Delay_ms(volatile uint32_t ms)
{
	volatile uint32_t i;

	while (ms--)
	{
		for (i = 0; i < 8000; i++)
		{
		}
	}
}

static int jpgIsProgressiveFp(FIL *fp)
{
	BYTE hdr[512];
	UINT i, br;
	DWORD pos;

	pos = f_tell(fp);
	if (f_read(fp, hdr, sizeof(hdr), &br) != FR_OK)
	{
		f_lseek(fp, pos);
		return 0;
	}
	f_lseek(fp, pos);

	for (i = 0; i + 1 < br; i++)
	{
		if (hdr[i] == 0xFF && hdr[i + 1] == 0xC2)
			return 1;
	}
	return 0;
}

UINT in_func (JDEC* jd, BYTE* buff, UINT nbyte)
{
	UINT rwb;
	FRESULT res;
	IODEV *dev = (IODEV*)jd->device;

	if (buff) {
		res = f_read(dev->fp, buff, nbyte, &rwb);
		if (res == FR_OK)
			return rwb;
		return 0;
	} else {
		return (f_lseek(dev->fp, f_tell(dev->fp) + nbyte) == FR_OK) ? nbyte : 0;
	}
}

UINT out_func (JDEC* jd, void* bitmap, JRECT* rect)
{
	BYTE *src;
	UINT x, y;

	if (!s_quietOutput && rect->left == 0) {
		printf("\r%lu%%", (rect->top << jd->scale) * 100UL / jd->height);
	}

	src = (BYTE*)bitmap;
	ILI9341_OpenWindow(rect->left, rect->top,
	                 (rect->right - rect->left) + 1,
	                 (rect->bottom - rect->top) + 1);
	ILI9341_Write_Cmd ( CMD_SetPixel );
	for (y = rect->top; y <= rect->bottom; y++)
	{
		for (x = 0; x <= (rect->right - rect->left); x++)
		{
			ILI9341_Write_Data(*(WORD*)src);
			src += 2;
		}
	}

	return 1;
}

static int jpgDecodeFp(FIL *jpgFile)
{
	void *work;
	JDEC jdec;
	JRESULT res;
	IODEV devid;
	int ret = 0;

	if (jpgIsProgressiveFp(jpgFile))
		return 5;

	devid.fp = jpgFile;
	work = s_jpgWorkBuf;

	res = jd_prepare(&jdec, in_func, work, sizeof(s_jpgWorkBuf), &devid);
	if (res == JDR_OK) {
		if (!s_quietOutput)
			printf("Image: %u x %u\r\n", jdec.width, jdec.height);
		res = jd_decomp(&jdec, out_func, 0);
		if (res != JDR_OK) {
			printf("Decompress failed: %d\r\n", res);
			ret = 4;
		}
	} else {
		printf("Prepare failed: %d\r\n", res);
		ret = 3;
	}

	return ret;
}

int jpgDisplay(char *pic_name)
{
	FIL jpgFile;
	FRESULT fres;
	int ret;

	fres = f_open(&jpgFile, pic_name, FA_READ | FA_OPEN_EXISTING);
	if (fres != FR_OK)
	{
		printf("Open JPG failed: %s, err=%d\r\n", pic_name, fres);
		return 1;
	}

	s_quietOutput = 0;
	ret = jpgDecodeFp(&jpgFile);
	f_close(&jpgFile);
	return ret;
}

static int findJpegMarker(FIL *fp, DWORD start, DWORD end, uint8_t marker, DWORD *found)
{
	BYTE buf[512];
	BYTE prev = 0;
	DWORD pos = start;
	UINT br;
	UINT i;

	while (pos < end)
	{
		UINT chunk = (end - pos > sizeof(buf)) ? sizeof(buf) : (UINT)(end - pos);

		if (f_lseek(fp, pos) != FR_OK)
			return 0;
		if (f_read(fp, buf, chunk, &br) != FR_OK || br == 0)
			return 0;

		for (i = 0; i < br; i++)
		{
			if (prev == 0xFF && buf[i] == marker)
			{
				*found = pos + i - 1;
				return 1;
			}
			prev = buf[i];
		}
		pos += br;
	}
	return 0;
}

int mjpegPlay(const char *path, uint8_t fps)
{
	FIL fp;
	FILINFO finfo;
	FRESULT fres;
	DWORD pos;
	DWORD endPos;
	DWORD soiPos;
	DWORD eoiPos;
	int frame = 0;
	int ret;
	uint32_t frameDelayMs;

	if (fps == 0)
		fps = 5;
	frameDelayMs = 1000 / fps;

	fres = f_open(&fp, path, FA_READ | FA_OPEN_EXISTING);
	if (fres != FR_OK)
	{
		printf("Open MJPEG failed: %s, err=%d\r\n", path, fres);
		return -1;
	}

	if (f_stat(path, &finfo) != FR_OK)
	{
		f_close(&fp);
		return -1;
	}

	printf("Play MJPEG: %s, size=%lu\r\n", path, finfo.fsize);
	s_quietOutput = 1;
	pos = 0;

	while (1)
	{
		if (!findJpegMarker(&fp, pos, finfo.fsize, 0xD8, &soiPos))
		{
			if (frame == 0)
			{
				printf("No JPEG frame in file\r\n");
				f_close(&fp);
				return -2;
			}
			f_lseek(&fp, 0);
			pos = 0;
			continue;
		}

		endPos = finfo.fsize;
		if (!findJpegMarker(&fp, soiPos + 2, endPos, 0xD9, &eoiPos))
		{
			printf("Frame %d: missing EOI\r\n", frame);
			break;
		}

		if (f_lseek(&fp, soiPos) != FR_OK)
			break;

		ret = jpgDecodeFp(&fp);
		if (ret != 0)
		{
			printf("Frame %d decode err=%d\r\n", frame, ret);
			pos = eoiPos + 2;
			continue;
		}

		frame++;
		if ((frame % 10) == 0)
			printf("Frame %d\r\n", frame);

		pos = eoiPos + 2;
		Delay_ms(frameDelayMs);
	}

	f_close(&fp);
	return 0;
}
