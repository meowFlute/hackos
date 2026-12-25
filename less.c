/* less.c -- look at a file or at what is piped in, forwards and backwards. A
 * place is the number of a row; to show it, the text is read again from its
 * start. What comes from a pipe is read when needed and kept in a nameless file. */
#include "os.h"

enum { ROWS = 31, COLUMNS = 64 };
static struct file text;
static int piped;			/* there may be more to come */

static int next_char(void)
{
	int c;

	c = fs_getc(&text);
	if (c >= 0 || !piped)
		return c;
	c = get();
	if (c < 0 || fs_append(text.node, c) < 0) {
		if (c >= 0)
			warn("the disk is full\n");
		piped = 0;
		return -1;
	}
	return fs_getc(&text);
}

/* The next row, without its newline. Returns 0 after the last. */
static int get_row(char *row)
{
	static struct file before;
	static int c, n;

	for (n = 0; (c = next_char()) >= 0 && c != '\n'; row[n++] = c < ' ' ? ' ' : c)
		if (n == COLUMNS) {	/* it continues on the next row */
			text = before;
			break;
		} else if (n == COLUMNS - 1) {
			before = text;
		}
	row[n] = 0;
	return n || c >= 0;
}

/* Go to a row; returns how many there were before it, fewer if the text ends. */
static int go_to(int top, char *row)
{
	int n;

	text.pos = 0;
	for (n = 0; n < top && get_row(row); n++)
		;
	return n;
}

int less_main(int argc, char **argv)
{
	/* static: shorter code, and only one can have the screen */
	static char row[COLUMNS + 1], wanted[32];
	static const char *s;
	static int top, n, key, more, last, rows;

	if (argc > 1 ? fs_open(&self->in, argv[1], 'r') < 0 : self->in.kind == ON_TTY) {
		warn("cannot open %s\n", argc > 1 ? argv[1] : "the keyboard");
		return 1;
	}
	if (self->out.kind != ON_TTY) {
		while ((n = get()) >= 0)
			put(n);
		return 0;
	}
	text = self->in;
	piped = self->in.kind != ON_FILE;
	if (piped) {
		text.node = self->temporary = fs_temporary();
		if (text.node < 0) {
			warn("no file left\n");
			return 1;
		}
	}
	wanted[0] = 0;
	rows = 32000;			/* not known yet */
	hack_screen_clear();
	for (top = 0; ; ) {
		last = go_to(top, row);
		for (n = 0, more = 1; n < ROWS; n++) {
			if (more && !get_row(row)) {
				more = 0;
				rows = last + n;
			}
			if (!more) {
				if (top)
					break;
				row[0] = 0;
			}
			hack_cursor(0, n);
			for (s = row; *s; s++)
				hack_putc(*s);
			if (s < row + COLUMNS)
				clear_row();
		}
		if (n < ROWS) {			/* too far: the last row to the bottom */
			top = rows > ROWS ? rows - ROWS : 0;
			continue;
		}
		hack_cursor(0, ROWS);
		print("row %d%s  space b g G /text n q", top + 1, top + ROWS < rows ? "" : " (end)");
		clear_row();
		key = key_wait();
		switch (key) {
		case 'q':
			hack_screen_clear();
			return 0;
		case ' ':
		case KEY_PGDN:
			top += ROWS - 1;
			break;
		case 'b':
		case KEY_PGUP:
			top -= ROWS - 1;
			break;
		case 'j':
		case KEY_DOWN:
		case KEY_ENTER:
			top++;
			break;
		case 'k':
		case KEY_UP:
			top--;
			break;
		case 'g':
		case KEY_HOME:
			top = 0;
			break;
		case 'G':
		case KEY_END:
			top = 32000;
			break;
		case '/':
			hack_cursor(0, ROWS);
			clear_row();
			hack_cursor(0, ROWS);
			hack_putc('/');
			read_line(wanted, sizeof wanted, 0);
			/* fall through */
		case 'n':
			if (!wanted[0])
				break;
			n = go_to(top + 1, row);
			while (get_row(row))
				if (contains(row, wanted)) {
					top = n;
					break;
				} else {
					n++;
				}
			break;
		}
		if (top < 0)
			top = 0;
	}
}
