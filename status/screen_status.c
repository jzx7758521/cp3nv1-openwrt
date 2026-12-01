// CP3NV1 信息屏状态页：直接往 /dev/fb0 画，不依赖 X/Wayland/SurfaceFlinger。
// 原厂是 Android 侧的信息屏服务（依赖 SurfaceFlinger），搬到 OpenWrt 不现实；
// 这里用原厂 sprd-drm 提供的 framebuffer，按原厂排版复刻同一块屏的观感。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <linux/fb.h>

#include "font8x16.h"

#define MAXLINES 24
#define LOGLINES 8

static struct fb_var_screeninfo vinfo;
static struct fb_fix_screeninfo finfo;
static unsigned char *shadow;
static int fb = -1;

static void putpx(int x, int y, unsigned char r, unsigned char g, unsigned char b)
{
	if (x < 0 || y < 0 || x >= (int)vinfo.xres || y >= (int)vinfo.yres)
		return;
	// 32bpp：按 fb_var 的偏移写，兼容 BGR/RGB
	unsigned char *p = shadow + (size_t)y * finfo.line_length + (size_t)x * (vinfo.bits_per_pixel / 8);
	p[(vinfo.red.offset) / 8] = r;
	p[(vinfo.green.offset) / 8] = g;
	p[(vinfo.blue.offset) / 8] = b;
}

static void fill(unsigned char r, unsigned char g, unsigned char b)
{
	int x, y;
	for (y = 0; y < (int)vinfo.yres; y++)
		for (x = 0; x < (int)vinfo.xres; x++)
		putpx(x, y, r, g, b);
}

static void rect(int x0, int y0, int w, int h, unsigned char r, unsigned char g, unsigned char b)
{
	int x, y;
	for (y = y0; y < y0 + h; y++)
		for (x = x0; x < x0 + w; x++)
		putpx(x, y, r, g, b);
}

// 字号：scale 倍放大，基准 8x16
static void glyph(int x, int y, unsigned char c, int scale, unsigned char r, unsigned char g, unsigned char b)
{
	if (c < 32 || c > 126)
		c = '?';
	const unsigned char *g8 = font8x16[c - 32];
	int col, row, sy, sx;
	for (row = 0; row < 16; row++) {
		unsigned char bits = g8[row];
		for (col = 0; col < 8; col++) {
			if (!(bits & (0x80 >> col)))
				continue;
			for (sy = 0; sy < scale; sy++)
				for (sx = 0; sx < scale; sx++)
					putpx(x + col * scale + sx, y + row * scale + sy, r, g, b);
		}
	}
}

static void text(int x, int y, const char *s, int scale, unsigned char r, unsigned char g, unsigned char b)
{
	while (*s) {
		glyph(x, y, (unsigned char)*s, scale, r, g, b);
		x += 8 * scale;
		s++;
	}
}

static void flush_fb(void)
{
	if (fb < 0)
		return;
	ssize_t n = write(fb, shadow, (size_t)finfo.line_length * vinfo.yres);
	(void)n;
}

static int open_fb(void)
{
	fb = open("/dev/fb0", O_RDWR);
	if (fb < 0)
		return -1;
	if (ioctl(fb, FBIOGET_VSCREENINFO, &vinfo) < 0 ||
	    ioctl(fb, FBIOGET_FSCREENINFO, &finfo) < 0) {
		close(fb);
		fb = -1;
		return -1;
	}
	shadow = calloc((size_t)finfo.line_length * vinfo.yres, 1);
	if (!shadow) {
		close(fb);
		fb = -1;
		return -1;
	}
	printf("fb: %ux%u %ubpp stride %u\n", vinfo.xres, vinfo.yres,
	       vinfo.bits_per_pixel, finfo.line_length);
	return 0;
}

static long uptime_sec(void)
{
	FILE *f = fopen("/proc/uptime", "r");
	double up = 0;
	if (f) {
		if (fscanf(f, "%lf", &up) != 1)
			up = 0;
		fclose(f);
	}
	return (long)up;
}

static void ipv4_of(char *out, size_t n)
{
	out[0] = 0;
	FILE *f = popen("/sbin/ip -4 -o addr show scope global 2>/dev/null | "
			"awk '{print $2\" \"$4}' | head -3", "r");
	if (!f)
		return;
	char buf[160];
	size_t used = 0;
	while (fgets(buf, sizeof(buf), f)) {
		// "eth0 192.168.66.1/24" -> 去掩码
		char *slash = strchr(buf, '/');
		if (slash)
			*slash = 0;
		size_t add = strlen(buf);
		if (used + add + 1 >= n)
			break;
		memcpy(out + used, buf, add);
		used += add;
		out[used] = 0;
	}
	(void)pclose(f);
}

static void battery_of(char *out, size_t n)
{
	out[0] = 0;
	FILE *f = popen("for c in /sys/class/power_supply/*/capacity; do "
			"[ -r \"$c\" ] && cat \"$c\"; done 2>/dev/null | head -1", "r");
	if (!f)
		return;
	if (fgets(out, (int)n, f)) {
		char *nl = strchr(out, '\n');
		if (nl)
			*nl = 0;
	}
	(void)pclose(f);
}

static void render(int beat)
{
	int W = (int)vinfo.xres, H = (int)vinfo.yres;
	int margin = W / 32;
	int s1 = H / 200 < 2 ? 2 : H / 200;      // 标题
	int s2 = H / 320 < 1 ? 1 : H / 320;      // 正文

	fill(10, 14, 18);

	// 顶栏
	rect(0, 0, W, margin * 3, 22, 34, 44);
	text(margin, margin / 2, "CP3NV1  OPENWRT", s1, 90, 220, 160);
	rect(margin, margin * 3 - 3, W - margin * 2, 3, 40, 90, 120);

	int y = margin * 5;
	char line[160];

	// 运行时长
	long up = uptime_sec();
	snprintf(line, sizeof(line), "UPTIME  %ldh%02ldm%02lds", up / 3600, (up / 60) % 60, up % 60);
	text(margin, y, line, s2, 220, 220, 220);
	y += 20 * s2;

	// 内核
	text(margin, y, "KERNEL  5.4.210 GKI (stock)", s2, 140, 160, 170);
	y += 20 * s2;

	// IP
	char ips[420];
	ipv4_of(ips, sizeof(ips));
	char *save = NULL;
	char *tok = strtok_r(ips, "\n", &save);
	int first = 1;
	while (tok) {
		const char *label = first ? "NET     " : "        ";
		snprintf(line, sizeof(line), "%s%s", label, tok);
		text(margin, y, line, s2, 190, 200, 210);
		y += 20 * s2;
		tok = strtok_r(NULL, "\n", &save);
		first = 0;
	}
	if (first)
		text(margin, y, "NET     no link", s2, 190, 120, 120);

	// 电量
	char bat[16];
	battery_of(bat, sizeof(bat));
	snprintf(line, sizeof(line), "BATTERY %s%%", bat[0] ? bat : "--");
	text(margin, y, line, s2, 190, 200, 210);
	y += 24 * s2;

	// 启动日志（调试用，屏幕上直接看）
	rect(margin, y, W - margin * 2, 2, 60, 80, 90);
	y += margin;
	text(margin, y, "BOOT LOG", s2, 90, 170, 140);
	y += 20 * s2;

	FILE *lf = fopen("/tmp/screen.msg", "r");
	if (lf) {
		char log[LOGLINES][160];
		int cnt = 0, i;
		while (fgets(log[cnt % LOGLINES], sizeof(log[0]), lf))
			cnt++;
		int start = cnt > LOGLINES ? cnt - LOGLINES : 0;
		int show = cnt > LOGLINES ? LOGLINES : cnt;
		for (i = 0; i < show; i++) {
			int idx = (start + i) % LOGLINES;
			log[idx][120] = 0;
			char *nl2 = strchr(log[idx], '\n');
			if (nl2)
				*nl2 = 0;
			if (y + 18 * s2 > H - margin)
				break;
			text(margin, y, log[idx], s2, 150, 160, 165);
			y += 18 * s2;
		}
		fclose(lf);
	}

	// 心跳方块（证明进程还活着）
	rect(W - margin * 3, H - margin * 3, margin * 2, margin * 2,
	     beat ? 90 : 30, beat ? 220 : 90, beat ? 160 : 60);
	flush_fb();
}

int main(void)
{
	if (open_fb() < 0) {
		printf("no /dev/fb0, screen not ready\n");
		return 1;
	}
	int beat = 0;
	for (;;) {
		render(beat);
		beat = !beat;
		sleep(3);
	}
	return 0;
}
