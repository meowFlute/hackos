/* edit.c -- a full screen editor. The text is one string in work[]. */
#include "os.h"

enum { ROWS = 31, COLUMNS = 64 };
static int length, at, top;		/* top: first character on the screen */

static int line_start(int i)
{
	while (i && work[i - 1] != '\n')
		i--;
	return i;
}

static int line_end(int i)
{
	while (i < length && work[i] != '\n')
		i++;
	return i;
}

/* Clear the rest of the row. */
static void blank(void)
{
	int column, n, y;
	volatile unsigned *word;

	column = hack_column();
	if (column & 1) {
		hack_putc(' ');
		column++;
	}
	word = HACK_SCREEN + hack_row() * 256 + column / 2;
	for (y = 0; y < 8 && column < COLUMNS; y++) {
		for (n = column; n < COLUMNS; n += 2)
			*word++ = 0;
		word += column / 2;
	}
}

/* Draw the rows in a range; returns the cursor's row + 1, or 0 if it is not on
 * the screen. */
static int draw(int from, int to)
{
	int i, row, column, seen;

	seen = 0;
	i = top;
	for (row = 0; row < ROWS; row++) {
		if (row > to)
			from = ROWS;
		if (row >= from)
			hack_cursor(0, row);
		for (column = 0; ; i++, column++) {
			if (i == at)
				seen = row + 1;
			if (i >= length || work[i] == '\n')
				break;
			if (row >= from && column < COLUMNS - 1)
				hack_putc(work[i] < ' ' ? ' ' : work[i]);
		}
		if (row >= from)
			blank();
		if (i < length)
			i++;
		else if (at == length && !seen)
			seen = row + 1;
		if (i > length)
			i = length;
		if (i == length && (!length || work[length - 1] != '\n') && row < ROWS - 1) {
			for (row++; row < ROWS; row++)
				if (row >= from && row <= to) {
					hack_cursor(0, row);
					blank();
				}
		}
	}
	return seen;
}

static void status(const char *name, const char *message)
{
	hack_cursor(0, ROWS);
	print("%-14s %d of %d  F2 save  F10 quit  %-14s", name, length, WORK, message);
}

int edit_main(int argc, char **argv)
{
	struct file f;
	int c, i, row, column, key, changed, redraw, to;
	const char *name;

	if (argc < 2) {
		warn("FILE\n");
		return 1;
	}
	if (work_claim())
		return 1;
	name = argv[1];
	length = at = top = 0;
	if (fs_open(&f, name, 'r') == 0)
		while ((c = fs_getc(&f)) >= 0 && length < WORK)
			work[length++] = c;
	hack_screen_clear();
	status(name, "");
	changed = 0;
	redraw = 0;
	to = ROWS;
	column = 0;
	for (;;) {
		row = draw(redraw < 0 ? ROWS : redraw, to);
		while (!row) {			/* scroll half a screen */
			if (at < top)
				for (i = 0; i < ROWS / 2 && top; i++)
					top = line_start(top - 1);
			else
				for (i = 0; i < ROWS / 2; i++)
					top = line_end(top) + 1;
			row = draw(0, ROWS);
		}
		i = at - line_start(at);
		hack_cursor(i < COLUMNS ? i : COLUMNS - 1, row - 1);
		hack_invert();
		key = key_wait();
		hack_invert();
		redraw = -1;
		to = ROWS;
		i = line_start(at);
		if (key != KEY_UP && key != KEY_DOWN)
			column = -1;
		else if (column < 0)
			column = at - i;
		switch (key) {
		case KEY_LEFT:
			at -= at > 0;
			continue;
		case KEY_RIGHT:
			at += at < length;
			continue;
		case KEY_HOME:
			at = i;
			continue;
		case KEY_END:
			at = line_end(at);
			continue;
		case KEY_UP:
			if (i)
				i = line_start(i - 1);
			break;
		case KEY_DOWN:
			c = line_end(at);
			if (c < length)
				i = c + 1;
			break;
		case KEY_PGUP:
			for (c = 0; c < ROWS / 2 && i; c++)
				i = line_start(i - 1);
			at = i;
			continue;
		case KEY_PGDN:
			for (c = 0; c < ROWS / 2 && line_end(i) < length; c++)
				i = line_end(i) + 1;
			at = i;
			continue;
		case 142:			/* F2 */
			if (fs_open(&f, name, 'w') < 0) {
				status(name, "CANNOT SAVE");
				continue;
			}
			for (i = 0; i < length && fs_append(f.node, work[i]) == 0; i++)
				;
			changed = 0;
			status(name, i < length ? "DISK FULL" : "saved");
			continue;
		case 150:			/* F10 */
			if (changed) {
				status(name, "again to lose changes");
				changed = 0;
				continue;
			}
			hack_screen_clear();
			return 0;
		case KEY_BACK:
			if (!at)
				continue;
			at--;
			/* fall through */
		case KEY_DEL:
			if (at == length)
				continue;
			c = work[at];
			length--;
			memcpy(work + at, work + at + 1, length - at);
			changed = 1;
			redraw = c == '\n' ? 0 : row - 1;
			if (redraw)
				to = redraw;
			if (at < top)
				top = line_start(at);
			continue;
		default:
			if (key == KEY_ENTER)
				key = '\n';
			else if (key < ' ' || key > 126)
				continue;
			if (length == WORK)
				continue;
			for (i = length++; i > at; i--)
				work[i] = work[i - 1];
			work[at++] = key;
			changed = 1;
			redraw = row - 1;
			if (key != '\n')
				to = redraw;
			continue;
		}
		/* up and down keep the column */
		c = line_end(i);
		at = c - i < column ? c : i + column;
	}
}
