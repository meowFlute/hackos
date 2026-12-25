/* snake.c -- the game, in cells of 16 by 16 pixels. */
#include "os.h"

enum { COLUMNS = 32, ROWS = 15, LONGEST = 200 };

static const unsigned body[16] = {
	0x0000, 0x3ffc, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe,
	0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x3ffc, 0x0000
};
static const unsigned apple[16] = {
	0x0000, 0x0100, 0x00c0, 0x0e78, 0x1ffc, 0x3ffe, 0x3ffe, 0x3ffe,
	0x3ffe, 0x3ffe, 0x3ffe, 0x1ffc, 0x1ffc, 0x0ff8, 0x0630, 0x0000
};

static void draw(int cell, const unsigned *picture)
{
	static volatile unsigned *word;
	static int i;

	word = HACK_SCREEN + 512 + (cell & ~31) * 16 + (cell & 31);
	for (i = 0; i < 16; i++) {
		*word = picture ? *picture++ : 0;
		word += 32;
	}
}

int snake_main(int argc, char **argv)
{
	int cells[LONGEST];		/* a ring: head is the newest */
	static char taken[COLUMNS * ROWS / 16];
	static int head, length, cell, x, y, dx, dy, food, i, k, score, delay, done, turned;
	static unsigned pad;

again:
	hack_screen_clear();
	memset(taken, 0, sizeof taken);
	for (i = 0; i < 32; i++)
		HACK_SCREEN[15 * 32 + i] = 0xffffU;
	head = 0;
	length = 4;
	x = 8;
	y = 7;
	for (i = 0; i < LONGEST; i++)
		cells[i] = -1;
	dx = 1;
	dy = 0;
	food = -1;
	score = 0;
	delay = 110;
	done = 0;
	while (!done) {
		if (food < 0) {
			do
				food = random_() % (COLUMNS * ROWS);
			while (taken[food >> 4] & 1 << (food & 15));
			draw(food, apple);
			hack_cursor(1, 0);
			print("score %d   ", score);
		}
		turned = 0;
		for (i = 0; i < delay; i += 5) {
			pad = hack_pad();
			if (!turned && pad) {
				turned = 1;
				if (dy && pad & (PAD_LEFT | PAD_RIGHT)) {
					dx = pad & PAD_LEFT ? -1 : 1;
					dy = 0;
				} else if (dx && pad & (PAD_UP | PAD_DOWN)) {
					dy = pad & PAD_UP ? -1 : 1;
					dx = 0;
				} else {
					turned = 0;
				}
			}
			key_poll();		/* for Esc */
			sleep_ms(5);
		}
		x += dx;
		y += dy;
		cell = y * COLUMNS + x;
		if (x < 0 || y < 0 || x >= COLUMNS || y >= ROWS)
			break;
		/* the tail moves out of the way first */
		k = cells[(head + LONGEST - length + 1) % LONGEST];
		if (cell == food) {
			food = -1;
			score++;
			if (length < LONGEST - 1)
				length++;
			if (delay > 40)
				delay -= 3;
		} else if (k >= 0) {
			taken[k >> 4] &= ~(1 << (k & 15));
			draw(k, (unsigned *)0);
		}
		if (taken[cell >> 4] & 1 << (cell & 15))
			break;
		head = (head + 1) % LONGEST;
		cells[head] = cell;
		taken[cell >> 4] |= 1 << (cell & 15);
		draw(cell, body);
	}
	hack_cursor(20, 0);
	print("GAME OVER   Enter or START: again");
	sleep_ms(300);
	for (;;) {
		key_poll();
		if (hack_pad() & PAD_START)
			goto again;
		if (hack_pad() & (PAD_SELECT | PAD_B))
			break;
	}
	hack_screen_clear();
	return score;
}
