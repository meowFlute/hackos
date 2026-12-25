/* bin.c -- the programs in /bin, except the larger ones. */
#include "os.h"

int edit_main(int argc, char **argv);
int basic_main(int argc, char **argv);
int snake_main(int argc, char **argv);

/* The program's input: files in turn, or else what is piped in. Returns 0
 * after the last, and leaves status 1 for one that cannot be opened. */
static int failed;
static int next_input(char **argv, int *i)
{
	char *name;

	if (*i == 0 && !argv[0]) {
		*i = 1;
		return 1;		/* keep the input it has */
	}
	if (*i && !argv[-(*i > 0) + *i])
		return 0;
	name = argv[*i];
	if (!name)
		return 0;
	++*i;
	if (fs_open(&self->in, name, 'r') < 0) {
		warn("cannot open %s\n", name);
		self->in.kind = ON_NULL;
		failed = 1;
	}
	return 1;
}

/* Terminate the arguments, as main's argv has no NULL at the end. */
static char **files(int argc, char **argv, int from, char **list)
{
	int n;

	for (n = 0; from < argc && n < NARG; n++)
		list[n] = argv[from++];
	list[n] = (char *)0;
	failed = 0;
	return list;
}
#define FILES(from) char *list[NARG + 1]; int input = 0; files(argc, argv, from, list)

static int get_line(char *line)
{
	int c, n;

	n = 0;
	while ((c = get()) >= 0 && c != '\n')
		if (n < LINE - 1)
			line[n++] = c;
	line[n] = 0;
	return c >= 0 || n;
}

static int cat_main(int argc, char **argv)
{
	int c;
	FILES(1);

	while (next_input(list, &input))
		while ((c = get()) >= 0)
			put(c);
	return failed;
}

static int echo_main(int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++)
		print(i + 1 < argc ? "%s " : "%s", argv[i]);
	put('\n');
	return 0;
}

static int ls_main(int argc, char **argv)
{
	int dir, i, detailed, n;
	struct node *p;

	detailed = argc > 1 && same(argv[1], "-l");
	argc -= detailed;
	argv += detailed;
	dir = argc > 1 ? fs_find(argv[1]) : self->cwd;
	if (dir < 0) {
		warn("no %s\n", argv[1]);
		return 1;
	}
	n = 0;
	for (i = 1, p = nodes + 1; i < NNODE; i++, p++) {
		if (p->type == FREE || (nodes[dir].type == DIR ? p->parent != dir : i != dir))
			continue;
		if (detailed)
			print("%c %5u  %s\n", " -dx"[p->type], p->size, p->name);
		else if (self->out.kind == ON_TTY)
			print(++n % 5 ? "%-12s" : "%s\n", p->name);
		else
			print("%s\n", p->name);
	}
	if (n % 5)
		put('\n');
	return 0;
}

static int copy_main(int argc, char **argv)
{
	int node, c, from;
	char path[PATH_MAX];

	if (argc != 3 || (from = fs_find(argv[1])) < 0 || nodes[from].type != FILE) {
		warn("FILE TO\n");
		return 1;
	}
	node = fs_find(argv[2]);
	if (node >= 0 && nodes[node].type == DIR) {
		self->cwd = node;
		memcpy(path, nodes[from].name, NAME);
	} else {
		memcpy(path, argv[2], strlen(argv[2]) + 1);
	}
	node = fs_find(path);
	if (node == from)
		return 0;
	if (argv[0][0] == 'm' && node < 0) {	/* move: only the name changes */
		node = fs_make(path, FILE);
		if (node < 0) {
			warn("cannot make %s\n", path);
			return 1;
		}
		nodes[node].size = nodes[from].size;
		nodes[node].first = nodes[from].first;
		nodes[from].type = FREE;
		return 0;
	}
	self->in.node = from;
	self->in.kind = ON_FILE;
	self->in.pos = 0;
	if (fs_open(&self->out, path, 'w') < 0) {
		warn("cannot make %s\n", path);
		return 1;
	}
	while ((c = get()) >= 0)
		put(c);
	if (argv[0][0] == 'm')
		fs_remove(from);
	return 0;
}

static int rm_main(int argc, char **argv)
{
	int i, node, status;

	for (i = 1, status = 0; i < argc; i++) {
		node = fs_find(argv[i]);
		if (node < 0 || fs_remove(node) < 0) {
			warn("cannot remove %s\n", argv[i]);
			status = 1;
		}
	}
	return status;
}

static int make_main(int argc, char **argv)
{
	int i, status, type;

	type = argv[0][0] == 'm' ? DIR : FILE;
	for (i = 1, status = 0; i < argc; i++)
		if (fs_make(argv[i], type) < 0) {
			warn("cannot make %s\n", argv[i]);
			status = 1;
		}
	return status;
}

static int pwd_main(int argc, char **argv)
{
	char path[PATH_MAX];

	fs_path(self->cwd, path);
	print("%s\n", path);
	return 0;
}

static int contains(const char *line, const char *part)
{
	const char *a, *b;

	for (; ; line++) {
		for (a = line, b = part; *b && *a == *b; a++, b++)
			;
		if (!*b)
			return 1;
		if (!*line)
			return 0;
	}
}

static int grep_main(int argc, char **argv)
{
	char line[LINE];
	int found, not;
	FILES(argc > 1 && same(argv[1], "-v") ? 3 : 2);

	not = argc > 1 && same(argv[1], "-v");
	if (argc < 2 + not) {
		warn("[-v] TEXT [FILE...]\n");
		return 2;
	}
	found = 0;
	while (next_input(list, &input))
		while (get_line(line))
			if (contains(line, argv[1 + not]) != not) {
				print("%s\n", line);
				found = 1;
			}
	return !found;
}

static int wc_main(int argc, char **argv)
{
	int lines, words, chars, c, in_word, only;
	FILES(argc > 1 && argv[1][0] == '-' ? 2 : 1);

	only = argc > 1 && same(argv[1], "-l");
	lines = words = chars = 0;
	while (next_input(list, &input)) {
		in_word = 0;
		while ((c = get()) >= 0) {
			chars++;
			lines += c == '\n';
			if (c <= ' ')
				in_word = 0;
			else if (!in_word) {
				in_word = 1;
				words++;
			}
		}
	}
	if (only)
		print("%u\n", lines);
	else
		print("%5u %5u %5u\n", lines, words, chars);
	return failed;
}

static int head_main(int argc, char **argv)
{
	int n, c, option;
	FILES(argc > 2 && same(argv[1], "-n") ? 3 : 1);

	option = argc > 2 && same(argv[1], "-n");
	n = option ? atoi_(argv[2]) : 10;
	while (n > 0 && next_input(list, &input))
		while (n > 0 && (c = get()) >= 0) {
			put(c);
			n -= c == '\n';
		}
	return failed;
}

static int sort_main(int argc, char **argv)
{
	enum { LINES = 100 };
	char *line[LINES], *to, *t;
	int n, i, k, c, less;
	FILES(1);

	if (work_claim())
		return 1;
	to = work;
	n = 0;
	line[0] = to;
	while (next_input(list, &input))
		while ((c = get()) >= 0) {
			if (to == work + WORK - 1 || n == LINES - 1) {
				warn("too much to sort\n");
				return 1;
			}
			*to++ = c == '\n' ? 0 : c;
			if (c == '\n')
				line[++n] = to;
		}
	for (i = 1; i < n; i++) {
		t = line[i];
		for (k = i; k; k--) {
			less = strcmp(t, line[k - 1]);
			if (less >= 0)
				break;
			line[k] = line[k - 1];
		}
		line[k] = t;
	}
	for (i = 0; i < n; i++)
		print("%s\n", line[i]);
	return failed;
}

static int ps_main(int argc, char **argv)
{
	struct proc *p;

	print("PID  PARENT  TURNS  COMMAND\n");
	for (p = procs; p < procs + NPROC; p++)
		if (p->state != UNUSED)
			print("%3d  %6d  %5u  %s%s\n", p->pid, p->parent, p->turns,
			      p->argv[0], p->state == DONE ? " (done)" : p->foreground || p == procs ? "" : " &");
	return 0;
}

static int kill_main(int argc, char **argv)
{
	struct proc *p;

	for (p = procs + 1; argc > 1 && p < procs + NPROC; p++)
		if (p->state == RUNNING && p->pid == atoi_(argv[1])) {
			p->killed = 1;
			return 0;
		}
	warn("no such process\n");
	return 1;
}

static int free_main(int argc, char **argv)
{
	int b, n, i;

	b = fs_free();
	for (i = n = 0; i < NNODE; i++)
		n += nodes[i].type == FREE;
	print("disk   %5u words, %5u free, %d files possible\n", NBLOCK * BLOCK, b * BLOCK, n);
	print("stack  %5u words free for the shell\n", 16384U - procs[0].context.sp);
	return 0;
}

static int uname_main(int argc, char **argv)
{
	puts_("HackOS 1.0 hack 16-bit, from NAND gates up\n");
	return 0;
}

static int sleep_main(int argc, char **argv)
{
	int n;

	for (n = argc > 1 ? atoi_(argv[1]) : 1; n > 0; n--)
		sleep_ms(1000);
	return 0;
}

static int seq_main(int argc, char **argv)
{
	int i, from, to;

	from = argc > 2 ? atoi_(argv[1]) : 1;
	to = argc > 1 ? atoi_(argv[argc - 1]) : 0;
	for (i = from; i <= to; i++)
		print("%d\n", i);
	return 0;
}

static int primes_main(int argc, char **argv)
{
	int n, d, to;

	to = argc > 1 ? atoi_(argv[1]) : 100;
	for (n = 2; n <= to; n++) {
		for (d = 2; d <= n / d && n % d; d++)
			;
		if (d > n / d)
			print("%d\n", n);
		key_poll();
	}
	return 0;
}

static int peek_main(int argc, char **argv)
{
	int *p;

	p = (int *)atoi_(argv[argc > 1 ? 1 : 0]);
	if (argc > 2)
		*p = atoi_(argv[2]);
	else
		print("%d\n", *p);
	return 0;
}

/* a * b / 4096, for numbers from -8 to 8 with 12 binary places */
static int multiply(int a, int b)
{
	return (int)(((long)a * b) >> 12);
}

static int mandel_main(int argc, char **argv)
{
	static const unsigned char order[4][4] = {
		{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
	};
	int x, y, i, a, b, ca, cb, aa, bb, k, m;

	hack_screen_clear();
	for (y = 0; y < 32; y++)
		for (x = 0; x < 128; x++) {
			ca = x * 96 - 8800;
			cb = (y - 32) * 148 + 70;
			a = b = aa = bb = 0;
			for (i = 0; i < 15 && aa + bb < 16384; i++) {
				b = multiply(a, b) * 2 + cb;
				a = aa - bb + ca;
				aa = multiply(a, a);
				bb = multiply(b, b);
			}
			for (k = 0; k < 4; k++)
				for (m = 0; m < 4; m++)
					if (order[k][m] < i) {	/* symmetric */
						plot(x * 4 + m, y * 4 + k, 1);
						plot(x * 4 + m, 255 - y * 4 - k, 1);
					}
			key_poll();
		}
	key_wait();
	hack_screen_clear();
	return 0;
}

/* For the background: it only touches the right margin of the screen. */
static int stars_main(int argc, char **argv)
{
	int x[12], y[12], i;

	for (i = 0; i < 12; i++) {
		x[i] = 400 + random_() % 112;
		y[i] = random_() % 256;
	}
	for (;;) {
		for (i = 0; i < 12; i++) {
			plot(x[i], y[i], 0);
			y[i] = (y[i] + 1 + i % 3) & 255;
			plot(x[i], y[i], 1);
		}
		sleep_ms(40);
	}
}

static int help_main(int argc, char **argv)
{
	struct program *p;

	for (p = programs; p->name; p++)
		if (argc < 2 || same(p->name, argv[1]))
			print("%-9s%s\n", p->name, p->help);
	if (argc < 2)
		print("%-9s%s\n%-9s%s\n%-9s%s\n", "cd", "[DIR]", "sh", "SCRIPT", "clear",
		      "|  <  >  >>  &  ;  $?  Tab  Up: as you know them");
	return 0;
}

struct program programs[] = {
	{"basic", basic_main, "[FILE] an interpreter"},
	{"cat", cat_main, "[FILE...]"},
	{"cp", copy_main, "FILE TO"},
	{"echo", echo_main, "TEXT..."},
	{"edit", edit_main, "FILE full screen editor"},
	{"free", free_main, "memory in use"},
	{"grep", grep_main, "[-v] TEXT [FILE...]"},
	{"head", head_main, "[-n N] [FILE...]"},
	{"help", help_main, "[NAME]"},
	{"kill", kill_main, "PID"},
	{"ls", ls_main, "[-l] [DIR]"},
	{"mandel", mandel_main, "the Mandelbrot set"},
	{"mkdir", make_main, "DIR..."},
	{"mv", copy_main, "FILE TO"},
	{"peek", peek_main, "ADDRESS [NEW] a word of RAM"},
	{"primes", primes_main, "[LIMIT]"},
	{"ps", ps_main, "processes"},
	{"pwd", pwd_main, "where am I"},
	{"rm", rm_main, "FILE or empty DIR..."},
	{"seq", seq_main, "[FROM] TO"},
	{"sleep", sleep_main, "SECONDS at 10 MHz"},
	{"snake", snake_main, "a game: arrows or controller"},
	{"sort", sort_main, "[FILE...]"},
	{"stars", stars_main, "falling stars; try: stars &"},
	{"touch", make_main, "FILE..."},
	{"uname", uname_main, "about the system"},
	{"wc", wc_main, "[-l] [FILE...]"},
	{0, 0, 0}
};
