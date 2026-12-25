/* io.c -- keyboard, screen, and characters to and from anywhere. */
#include "os.h"

unsigned random_seed = 1;
static int last_key;			/* that was down when we last looked */
static unsigned held;			/* for how long */
static int waiting_key;			/* pressed, but not asked for yet */

int same(const char *a, const char *b)
{
	return strcmp(a, b) == 0;
}

unsigned random_(void)
{
	random_seed ^= random_seed << 7;
	random_seed ^= random_seed >> 9;
	random_seed ^= random_seed << 8;
	return random_seed;
}

int atoi_(const char *s)
{
	int n, minus;

	minus = *s == '-';
	s += minus;
	for (n = 0; *s >= '0' && *s <= '9'; s++)
		n = n * 10 + *s - '0';
	return minus ? -n : n;
}

void plot(int x, int y, int on)
{
	volatile unsigned *word;
	unsigned bit;

	if (x < 0 || y < 0 || x > 511 || y > 255)
		return;
	word = HACK_SCREEN + y * 32 + (x >> 4);
	bit = 1U << (x & 15);
	*word = on ? *word | bit : *word & ~bit;
}

/* ---- keyboard */

/* Look at the keyboard; Esc and Ctrl+C stop what runs in the foreground. */
static void look(void)
{
	int key;
	struct proc *p;
	int stopped;

	key = hack_getkey();
	if (key < 0)			/* the controller */
		key = key & PAD_SELECT ? KEY_ESC : 0;
	random_seed += held + 1;
	if (key == last_key) {
		if (!key || ++held < 16000)	/* about half a second */
			return;
		held -= 1500;		/* repeat */
	} else {
		held = 0;
		last_key = key;
	}
	if (!key)
		return;
	if (key == KEY_INTR || key == KEY_ESC) {
		stopped = 0;
		for (p = procs + 1; p < procs + NPROC; p++)
			if (p->state == RUNNING && p->foreground)
				stopped = p->killed = 1;
		if (stopped)
			return;
	}
	waiting_key = key;
}

int key_poll(void)
{
	int key;

	look();
	yield();
	key = waiting_key;
	waiting_key = 0;
	return key;
}

int key_wait(void)
{
	int key;

	while (!(key = key_poll()))
		;
	return key;
}

/* ---- a line with editing */

enum { NHISTORY = 6 };
static char history[NHISTORY][LINE];
static int newest;

static int complete(char *line, int length, int size)
{
	int from, dir, i, found, slash, n;
	char name[LINE];
	const char *s;

	for (from = length; from && line[from - 1] != ' '; from--)
		;
	for (slash = length; slash > from && line[slash - 1] != '/'; slash--)
		;
	if (slash > from) {
		n = slash - from;
		memcpy(name, line + from, n);
		name[n] = 0;
		dir = fs_find(name);
	} else {
		dir = from ? self->cwd : fs_find("/bin");
	}
	n = length - slash;
	found = -1;
	for (i = 1; i < NNODE; i++) {
		if (nodes[i].type == FREE || nodes[i].parent != dir)
			continue;
		for (from = 0; from < n && nodes[i].name[from] == line[slash + from]; from++)
			;
		if (from < n)
			continue;
		if (found >= 0)
			return length;	/* not unique */
		found = i;
	}
	if (found < 0)
		return length;
	for (s = nodes[found].name + n; *s && length < size - 2; s++) {
		hack_putc(*s);
		line[length++] = *s;
	}
	i = nodes[found].type == DIR ? '/' : ' ';
	hack_putc(i);
	line[length++] = i;
	return length;
}

int read_line(char *line, int size, int with_history)
{
	int length, key, back;
	const char *s;

	length = back = 0;
	for (;;) {
		hack_invert();
		key = key_wait();
		hack_invert();
		if (key == KEY_ENTER) {
			hack_putc('\n');
			line[length] = 0;
			if (with_history && length &&
			    !same(line, history[newest])) {
				newest = (newest + 1) % NHISTORY;
				memcpy(history[newest], line, length + 1);
			}
			return length;
		} else if (key == KEY_EOF && !length) {
			hack_putc('\n');
			return -1;
		} else if (key == KEY_INTR || key == KEY_ESC) {
			hack_putc('\n');
			line[0] = 0;
			return 0;
		} else if (key == KEY_BACK || key == 8) {
			if (length) {
				length--;
				hack_putc('\b');
			}
		} else if (key == 9 && with_history) {
			length = complete(line, length, size);
		} else if ((key == KEY_UP || key == KEY_DOWN) && with_history) {
			back += key == KEY_UP ? 1 : -1;
			if (back < 0 || back > NHISTORY) {
				back = back < 0 ? 0 : NHISTORY;
				continue;
			}
			while (length) {
				length--;
				hack_putc('\b');
			}
			s = back ? history[(newest + 1 + NHISTORY - back) % NHISTORY] : "";
			while (*s && length < size - 1) {
				hack_putc(*s);
				line[length++] = *s++;
			}
		} else if (key >= ' ' && key < 127 && length < size - 1) {
			line[length++] = key;
			hack_putc(key);
		}
	}
}

/* ---- characters */

static char tty_line[LINE];
static int tty_at = -1, tty_length;

int get(void)
{
	struct pipe *p;
	int c;

	switch (self->in.kind) {
	case ON_FILE:
		return fs_getc(&self->in);
	case ON_PIPE:
		p = &pipes[self->in.node];
		while (p->from == p->to) {
			if (!p->writers)
				return -1;
			look();
			yield();
		}
		c = p->data[p->from++ & (PIPE - 1)];
		return c;
	case ON_TTY:
		if (tty_at < 0) {
			tty_length = read_line(tty_line, LINE - 1, 0);
			if (tty_length < 0)
				return -1;
			tty_line[tty_length++] = '\n';
			tty_at = 0;
		}
		c = tty_line[tty_at++];
		if (tty_at == tty_length)
			tty_at = -1;
		return c;
	}
	return -1;
}

void put(int c)
{
	struct pipe *p;

	switch (self->out.kind) {
	case ON_TTY:
		hack_putc(c);
		if (c == '\n') {
			look();
			yield();
		}
		break;
	case ON_FILE:
		if (fs_append(self->out.node, c) < 0) {
			self->out.kind = ON_NULL;
			warn("the disk is full\n");
			leave(1);
		}
		break;
	case ON_PIPE:
		p = &pipes[self->out.node];
		while (p->to - p->from == PIPE && p->readers) {
			look();
			yield();
		}
		if (!p->readers)
			leave(1);
		p->data[p->to++ & (PIPE - 1)] = c;
		break;
	}
}

void puts_(const char *s)
{
	while (*s)
		put(*s++);
}

void vprint(void (*to)(int c), const char *fmt, va_list ap)
{
	char buffer[14], pad;
	const char *s;
	unsigned n;
	int width, left, length, c;
	unsigned base;

	for (; (c = *fmt) != 0; fmt++) {
		if (c != '%') {
			to(c);
			continue;
		}
		left = *++fmt == '-';
		fmt += left;
		pad = *fmt == '0' ? '0' : ' ';
		for (width = 0; *fmt >= '0' && *fmt <= '9'; fmt++)
			width = width * 10 + *fmt - '0';
		base = 10;
		buffer[13] = 0;
		s = buffer + 13;
		c = 0;
		switch (*fmt) {
		case 's':
			s = va_arg(ap, const char *);
			break;
		case 'c':
			buffer[12] = va_arg(ap, int);
			s--;
			break;
		case 'd':
			c = va_arg(ap, int);
			if (c < 0) {
				to('-');
				width--;
				c = -c;
			}
			n = c;
			c = 1;
			break;
		case 'x':
			base = 16;
			/* fall through */
		case 'u':
			n = va_arg(ap, unsigned);
			c = 1;
			break;
		default:
			to(*fmt);
			continue;
		}
		if (c) {
			char *digit;

			digit = buffer + 13;
			do {
				*--digit = "0123456789abcdef"[n % base];
				n /= base;
			} while (n);
			s = digit;
		}
		length = strlen(s);
		while (!left && length < width--)
			to(pad);
		if (!left)
			width = 0;
		width -= length;
		while (*s)
			to(*s++);
		while (left && width-- > 0)
			to(' ');
	}
}

void print(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vprint(put, fmt, ap);
	va_end(ap);
}

void warn(const char *fmt, ...)
{
	va_list ap;
	const char *s;

	for (s = self->argv[0]; *s; s++)
		hack_putc(*s);
	hack_putc(':');
	hack_putc(' ');
	va_start(ap, fmt);
	vprint(hack_putc, fmt, ap);
	va_end(ap);
}
