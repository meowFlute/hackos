/* edit.c -- a full screen editor. The text is one string in work[].
 * Long lines continue on the next rows of the screen; only the first row of a
 * line has its number. The last column is for the cursor after a full row. */
#include "os.h"

enum { ROWS = 31, COLUMNS = 64, MARGIN = 4, WIDTH = COLUMNS - 1 - MARGIN };
static int length, at, top;		/* top: first character on the screen, starts a row */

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

/* The start of the row after the one that starts at i; length + 1 after the last. */
static int next_row(int i)
{
	static int end;

	end = line_end(i);
	return end > i + WIDTH ? i + WIDTH : end + 1;
}

/* The start of the row that shows i. */
static int row_start(int i)
{
	static int start, next;

	for (start = line_start(i); (next = next_row(start)) <= i; start = next)
		;
	return start;
}

/* How many rows the line has after the one that shows i. */
static int rows_after(int i)
{
	static int n, end;

	end = line_end(i);
	for (n = 0, i = row_start(i); (i = next_row(i)) <= end; n++)
		;
	return n;
}

void clear_row(void)
{
	static int column, n, y;
	static volatile unsigned *word;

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
	static int i, row, next, seen, line, first;

	seen = 0;
	line = 1;
	for (i = 0; i < top; i++)
		line += work[i] == '\n';
	for (row = 0; row < ROWS; row++, i = next) {
		next = i;
		if (i <= length) {
			next = next_row(i);
			if (at >= i && at < next)
				seen = row + 1;
		}
		first = i <= length && (!i || work[i - 1] == '\n');
		if (row >= from && row <= to) {
			hack_cursor(0, row);
			if (first)
				print("%3d", line);
			while (i <= length && hack_column() < MARGIN)
				hack_putc(' ');
			for (; i < next && i < length && work[i] != '\n'; i++)
				hack_putc(work[i] < ' ' ? ' ' : work[i]);
			clear_row();
		}
		line += next && next <= length && work[next - 1] == '\n';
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
	static struct file f;	/* static: shorter code, and only one can run */
	static int c, i, row, column, key, changed, redraw, to, rows, last;
	static const char *name;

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
		if (redraw >= 0) {		/* a change may move the start of the top row */
			i = row_start(at < top ? at : top);
			if (i != top) {
				top = i;
				redraw = 0;
				to = ROWS;
			}
		}
		row = draw(redraw < 0 ? ROWS : redraw, to);
		if (!row) {			/* scroll: the cursor to the middle */
			top = row_start(at);
			for (i = 0; i < ROWS / 2 && top; i++)
				top = row_start(top - 1);
			row = draw(0, ROWS);
		}
		i = row_start(at);
		hack_cursor(MARGIN + at - i, row - 1);
		hack_invert();
		key = key_wait();
		hack_invert();
		redraw = -1;
		to = ROWS;
		rows = rows_after(line_start(at));
		last = row - 1 + rows_after(at);	/* the last row of this line */
		if (key != KEY_UP && key != KEY_DOWN && key != KEY_PGUP && key != KEY_PGDN)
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
			at = line_start(at);
			continue;
		case KEY_END:
			at = line_end(at);
			continue;
		case KEY_UP:
		case KEY_PGUP:
			for (c = key == KEY_UP ? 1 : ROWS / 2; c-- && i; )
				i = row_start(i - 1);
			break;
		case KEY_DOWN:
		case KEY_PGDN:
			for (c = key == KEY_DOWN ? 1 : ROWS / 2; c-- && next_row(i) <= length; )
				i = next_row(i);
			break;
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
			row -= row > 1;		/* it may be in the row above */
			/* fall through */
		case KEY_DEL:
			if (at == length)
				continue;
			c = work[at];
			length--;
			memcpy(work + at, work + at + 1, length - at);
			changed = 1;
			redraw = row - 1;
			if (c != '\n' && rows_after(line_start(at)) == rows)
				to = last;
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
			if (key != '\n' && rows_after(line_start(at)) == rows)
				to = last;
			continue;
		}
		/* up and down keep the column */
		c = next_row(i) - 1;
		at = c - i < column ? c : i + column;
	}
}
