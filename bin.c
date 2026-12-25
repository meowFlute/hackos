/* bin.c -- the programs in /bin, except the larger ones. */
#include "os.h"

int edit_main(int argc, char **argv);
int basic_main(int argc, char **argv);
int snake_main(int argc, char **argv);
int bc_main(int argc, char **argv);
int less_main(int argc, char **argv);

/* Does the first argument start with - and this letter? A missing one is "". */
static int option(char **argv, int letter)
{
	return argv[1][0] == '-' && argv[1][1] == letter;
}

/* The program's input: files in turn, or else what is piped in. Returns 0 after the
 * last, and leaves status 1 for one that cannot be opened. */
static int next_input(char ***files, int *status)
{
	char *name;

	name = **files;
	if (!*name) {
		if (*status >= 0)
			return 0;
		*status = 0;
		return 1;		/* keep the input it has */
	}
	++*files;
	if (*status < 0)
		*status = 0;
	if (fs_open(&self->in, name, 'r') < 0) {
		warn("cannot open %s\n", name);
		self->in.kind = ON_NULL;
		*status = 1;
	}
	return 1;
}
#define FILES(from) char **files = argv + (from); int failed = -1

int get_line(char *line)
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

	while (next_input(&files, &failed))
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
	int dir, i, detailed, n, status;

	detailed = option(argv, 'l');
	argv += detailed;
	n = status = 0;
	do {
		dir = *argv[1] ? fs_find(argv[1]) : self->cwd;
		if (dir < 0) {
			warn("no %s\n", argv[1]);
			status = 1;
		}
		for (i = 1; i < fs_end; i++) {
			if (fs_type(dir) == DIR ? !fs_in(i, dir) : i != dir)
				continue;
			if (detailed)
				print("%c %5u  ", " -dx"[fs_type(i)], i < NNODE ? nodes[i].size : 0);
			print(!detailed && self->out.kind == ON_TTY && ++n % 5 ? "%-12s" : "%s\n",
			      fs_name(i));
		}
	} while (*argv[1] && *(++argv)[1]);
	if (n % 5)
		put('\n');
	return status;
}

/* cp and mv: a file to another, or several to a directory */
static int copy_main(int argc, char **argv)
{
	int from, to, dir, c, last, here;

	last = argc - 1;
	here = self->cwd;
	dir = last > 1 ? fs_find(argv[last]) : -1;
	if (fs_type(dir) != DIR && argc != 3) {
		warn("FILE TO, or FILE... DIR\n");
		return 1;
	}
	for (argc = 1; argc < last; argc++) {
		from = fs_find(argv[argc]);
		if (fs_type(from) != FILE) {
			warn("no file %s\n", argv[argc]);
			return 1;
		}
		if (fs_type(dir) == DIR) {
			self->cwd = dir;
			to = fs_make(fs_name(from), FILE);
			self->cwd = here;
		} else {
			to = fs_make(argv[last], FILE);
		}
		if (to == from || to == DEV_NULL)
			continue;
		if (fs_type(to) != FILE) {
			warn("cannot make %s\n", argv[last]);
			return 1;
		}
		fs_truncate(to);
		if (argv[0][0] == 'm') {	/* only the name changes */
			nodes[to].size = nodes[from].size;
			nodes[to].first = nodes[from].first;
			nodes[from].type = FREE;
			continue;
		}
		self->in.node = from;
		self->in.kind = ON_FILE;
		self->in.pos = 0;
		self->out.node = to;
		self->out.kind = ON_FILE;
		while ((c = get()) >= 0)
			put(c);
	}
	return 0;
}

static int rm_main(int argc, char **argv)
{
	static int i, node, status;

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
	static int i, status, type;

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

int contains(const char *line, const char *part)
{
	static const char *a, *b;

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
	FILES(2);

	not = option(argv, 'v');
	files += not;
	if (argc < 2 + not) {
		warn("[-v] TEXT [FILE...]\n");
		return 2;
	}
	found = 0;
	while (next_input(&files, &failed))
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
	FILES(1);

	only = option(argv, 'l');
	files += only;
	lines = words = chars = 0;
	while (next_input(&files, &failed)) {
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
	int n, c;
	FILES(1);

	n = 10;
	if (option(argv, 'n')) {
		n = atoi_(argv[2]);
		files += 2;
	}
	while (n > 0 && next_input(&files, &failed))
		while (n > 0 && (c = get()) >= 0) {
			put(c);
			n -= c == '\n';
		}
	return failed;
}

static int sort_main(int argc, char **argv)
{
	enum { LINES = 100 };
	char *line[LINES];
	static char *to, *t;		/* static: only one has work[] */
	static int n, i, k, c, less;
	FILES(1);

	if (work_claim())
		return 1;
	to = work;
	n = 0;
	line[0] = to;
	while (next_input(&files, &failed))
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
			      p->argv[0], p->state == DONE ? " (done)" : p->foreground == FOREGROUND || p == procs ? "" : " &");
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
	static unsigned x, y, z;
	static int minus;

	minus = 0;
	if (a < 0) {
		a = -a;
		minus = 1;
	}
	if (b < 0) {
		b = -b;
		minus = !minus;
	}
	x = (unsigned)a >> 8;
	y = (unsigned)b >> 8;
	a &= 255;
	b &= 255;
	z = a * b;
	if (minus)			/* round down also below zero */
		z += 255;
	z = (z >> 8) + x * b + y * a;
	if (minus)
		z += 15;
	z = (z >> 4) + x * y * 16;
	return minus ? -(int)z : (int)z;
}

static int mandel_main(int argc, char **argv)
{
	static const unsigned char order[4][4] = {
		{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
	};
	static int x, y, i, a, b, ca, cb, aa, bb, k, m;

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

static int true_main(int argc, char **argv)
{
	return 0;
}

static int false_main(int argc, char **argv)
{
	return 1;
}

static int test_main(int argc, char **argv)
{
	int not, yes, c, a, b;
	const char *s;

	argc--;
	argv++;
	not = argc > 1 && argv[0][0] == '!';
	argc -= not;
	argv += not;
	yes = argc && argv[0][0];
	if (argc == 2 && yes) {
		c = argv[0][1];
		s = argv[1];
		if (c == 'n') {
			yes = *s != 0;
		} else if (c == 'z') {
			yes = !*s;
		} else {
			b = *s ? fs_type(fs_find(s)) : FREE;
			yes = c == 'd' ? b == DIR : c == 'f' ? b & FILE : b;
		}
	} else if (argc == 3) {
		s = argv[1];
		a = atoi_(argv[0]);
		b = atoi_(argv[2]);
		c = a == b ? 'e' : a < b ? 'l' : 'g';
		if (s[0] != '-')
			yes = same(argv[0], argv[2]) != (s[0] == '!');
		else if (s[1] == 'n')
			yes = c != 'e';
		else		/* -eq -lt -le -gt -ge */
			yes = c == s[1] || (c == 'e' && s[2] == 'e');
	} else if (argc > 1) {
		warn("bad test\n");
		return 2;
	}
	return !yes != not;
}

static int tee_main(int argc, char **argv)
{
	struct file f;
	int c, append;

	append = option(argv, 'a');
	if (fs_open(&f, argv[argc - 1], append ? 'a' : 'w') < 0) {
		warn("cannot write\n");
		return 1;
	}
	while ((c = get()) >= 0) {
		if (f.kind == ON_FILE && fs_append(f.node, c) < 0) {
			warn("the disk is full\n");
			return 1;
		}
		put(c);
	}
	return 0;
}

/* The characters of a set like a-z\n, one by one. */
struct set {
	const char *s;
	int at, end;
};

static int set_character(struct set *set)
{
	static int c;

	c = *set->s++;
	if (c == '\\' && *set->s) {
		c = *set->s++;
		if (c == 'n')
			c = '\n';
		else if (c == 't')
			c = '\t';
	}
	return c & 127;
}

static int set_next(struct set *set)
{
	if (set->at < set->end)
		return ++set->at;
	if (!*set->s)
		return -1;
	set->at = set->end = set_character(set);
	if (set->s[0] == '-' && set->s[1]) {
		set->s++;
		set->end = set_character(set);
	}
	return set->at;
}

static int tr_main(int argc, char **argv)
{
	enum { SQUEEZE = 256 };
	int map[128];			/* the new character; -1: delete */
	static struct set from, to;	/* used up before it waits */
	static int new, squeeze, delete;
	int c, last;

	delete = option(argv, 'd');
	squeeze = option(argv, 's');
	if (delete | squeeze) {
		argc--;
		argv++;
	}
	if (argc != 3 - delete && argc != 3 - squeeze) {
		warn("[-s] SET1 SET2, -d SET or -s SET\n");
		return 2;
	}
	from.at = from.end = to.at = to.end = 0;
	from.s = argv[1];
	to.s = argv[argc - 1];
	for (c = 0; c < 128; c++)
		map[c] = c;
	last = -1;
	while ((c = set_next(&from)) >= 0) {
		new = set_next(&to);
		if (new >= 0)
			last = new;	/* the last one stands for all that follow */
		map[c] = delete ? -1 : last;
	}
	last = -1;
	to.at = to.end = 0;
	to.s = argv[argc - 1];
	/* the mark is on the character that may not repeat, not on what becomes it */
	while (squeeze && (c = set_next(&to)) >= 0)
		map[c] |= SQUEEZE;
	while ((c = get()) >= 0) {
		if (c < 128) {
			c = map[c];
			if (c < 0)
				continue;
			c &= ~SQUEEZE;
			if (c == last && map[c] & SQUEEZE)
				continue;
		}
		put(c);
		last = c;
	}
	return 0;
}

static int find_main(int argc, char **argv)
{
	int chain[NNODE];		/* the nodes from this one up to the first */
	const char *start, *pattern;
	int i, k, n, c, top, type;

	start = ".";
	if (argv[1][0] && argv[1][0] != '-') {
		start = argv[1];
		argc--;
		argv++;
	}
	pattern = "*";
	type = 0;
	for (; argc > 2; argc -= 2, argv += 2)
		if (argv[1][1] == 'n')
			pattern = argv[2];
		else
			type = argv[2][0];
	top = fs_find(start);
	if (argc > 1 || top < 0) {
		warn("DIR [-name PATTERN] [-type f|d]\n");
		return 1;
	}
	for (i = 0; i < fs_end; i++) {
		n = 0;
		for (k = i; k != top && k; k = k < NNODE ? nodes[k].parent : BIN)
			chain[n++] = k;
		c = fs_type(i);
		if (k != top || c == FREE || !match(pattern, fs_name(i)))
			continue;
		if (type && (type == 'd') != (c == DIR))
			continue;
		puts_(start);
		for (k = start[strlen(start) - 1]; n--; k = 0) {
			if (k != '/')
				put('/');
			puts_(fs_name(chain[n]));
		}
		put('\n');
	}
	return 0;
}

/* The words are added to its own arguments, in the same place. */
static int xargs_main(int argc, char **argv)
{
	static struct file in, out;	/* used up before it waits */
	struct proc *p;
	char *start, *to, *room;
	int most, count, c, status;

	most = NARG;
	if (option(argv, 'n')) {
		most = atoi_(argv[2]);
		argc -= 2;
		argv += 2;
	}
	c = program_find(argv[1]);
	if (c < 0) {
		warn("[-n N] PROGRAM [ARGUMENT...]\n");
		return 127;
	}
	argc--;
	argv++;
	self->main = programs[c].main;	/* only a place to keep it */
	room = argv[argc - 1] + strlen(argv[argc - 1]) + 1;
	start = to = room;
	count = argc;
	status = 0;
	do {
		c = get();
		if (c > ' ') {
			if (to >= self->text + ARGS - 1) {
				warn("too long\n");
				return 1;
			}
			*to++ = c;
			continue;
		}
		if (to > start) {
			*to++ = 0;
			argv[count++] = start;
			start = to;
		}
		/* run it if this is the end, or if another path may not fit */
		if (count > argc && (c < 0 || argv + count == self->argv + NARG || count - argc >= most ||
				     to > self->text + ARGS - PATH_MAX)) {
			in.kind = ON_NULL;
			out = self->out;
			if (out.kind == ON_PIPE)
				pipes[out.node].writers++;
			p = spawn(self->main, count, argv, &in, &out,
				  self->foreground == FOREGROUND ? FOREGROUND : WAITED);
			if (!p) {
				file_close(&out, 1);
				warn("too many processes\n");
				return 126;
			}
			if (wait_for(p))
				status = 123;
			count = argc;
			start = to = room;
		}
	} while (c >= 0);
	return status;
}

static int help_main(int argc, char **argv)
{
	struct program *p;
	int wide;

	wide = 0;
	for (p = programs; p->name; p++)
		if (argc < 2 || same(p->name, argv[1])) {
			wide = !wide && argc < 2 && self->out.kind == ON_TTY;
			print(wide ? "%-7s%-25s" : "%-7s%s\n", p->name, p->name + strlen(p->name) + 1);
		}
	if (wide)
		put('\n');
	if (argc < 2)
		print("cd [DIR]   sh SCRIPT   clear\n"
		      "|  <  >  >>  &  ;  &&  ||  *  ?  $?  Tab  Up: as you know them\n");
	return 0;
}

/* Sorted by name; the help is in the same string, after a zero. Help of up to 24 characters fits in its column. */
struct program programs[] = {
	{"basic\0[FILE] an interpreter", basic_main},
	{"bc\0+ - * / % ^ ( ) a=1", bc_main},
	{"cat\0[FILE...]", cat_main},
	{"cp\0FILE... TO", copy_main},
	{"echo\0TEXT...", echo_main},
	{"edit\0FILE", edit_main},
	{"false\0fails", false_main},
	{"find\0[DIR] -name X -type f|d", find_main},
	{"free\0memory in use", free_main},
	{"grep\0[-v] TEXT [FILE...]", grep_main},
	{"head\0[-n N] [FILE...]", head_main},
	{"help\0[NAME]", help_main},
	{"kill\0PID", kill_main},
	{"less\0[FILE] page by page", less_main},
	{"ls\0[-l] [NAME...]", ls_main},
	{"mandel\0the Mandelbrot set", mandel_main},
	{"mkdir\0DIR...", make_main},
	{"mv\0FILE... TO", copy_main},
	{"peek\0ADDRESS [NEW] in RAM", peek_main},
	{"primes\0[LIMIT]", primes_main},
	{"ps\0processes", ps_main},
	{"pwd\0where am I", pwd_main},
	{"rm\0FILE or empty DIR...", rm_main},
	{"seq\0[FROM] TO", seq_main},
	{"sleep\0SECONDS at 10 MHz", sleep_main},
	{"snake\0a game", snake_main},
	{"sort\0[FILE...]", sort_main},
	{"stars\0try: stars &", stars_main},
	{"tee\0[-a] FILE", tee_main},
	{"test\0[!] -f X, A = B, A -lt B", test_main},
	{"touch\0FILE...", make_main},
	{"tr\0[-d|-s] SET1 [SET2]", tr_main},
	{"true\0succeeds", true_main},
	{"uname\0about the system", uname_main},
	{"wc\0[-l] [FILE...]", wc_main},
	{"xargs\0[-n N] PROGRAM [ARG...]", xargs_main},
	{0, 0}
};
