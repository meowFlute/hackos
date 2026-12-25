/* sh.c -- the shell: pipes, redirection, scripts and jobs in the background. */
#include "os.h"

static int last_status;
char work[WORK];
int work_owner;

int work_claim(void)
{
	if (work_owner) {
		warn("the memory is in use by process %d\n", work_owner);
		return -1;
	}
	work_owner = self->pid;
	return 0;
}

static int run_file(const char *name, int depth)
{
	struct file f;
	char line[LINE];
	static int c, n;

	if (depth > 2 || fs_open(&f, name, 'r') < 0) {
		warn("cannot run %s\n", name);
		return 1;
	}
	do {
		n = 0;
		while ((c = fs_getc(&f)) >= 0 && c != '\n')
			if (n < LINE - 1)
				line[n++] = c;
		line[n] = 0;
		if (run_line(line, depth + 1) == 130)
			return 130;
	} while (c >= 0);
	return last_status;
}

/* Commands that change the shell itself; -1 if it is none. */
static int builtin(int argc, char **argv, int depth)
{
	static int node;

	if (same(argv[0], "cd")) {
		node = fs_find(argc > 1 ? argv[1] : "/home");
		if (fs_type(node) != DIR) {
			warn("no directory %s\n", argv[1]);
			return 1;
		}
		self->cwd = node;
		return 0;
	}
	if (same(argv[0], "sh")) {
		last_status = 0;
		if (argc > 1)
			return run_file(argv[1], depth);
		return 0;
	}
	if (same(argv[0], "clear")) {
		hack_screen_clear();
		return 0;
	}
	return -1;
}

int program_find(const char *name)
{
	static int i;

	i = fs_find(name);
	if (fs_type(i) == PROGRAM)
		return i - NNODE;
	for (i = 0; programs[i].name; i++)
		if (same(programs[i].name, name))
			return i;
	return -1;
}

int match(const char *pattern, const char *name)
{
	static const char *again, *from;
	static int c;

	again = 0;
	for (;;) {
		c = *pattern & ~MARK;
		if (c == '*') {
			again = ++pattern;
			from = name;
		} else if (!*name) {
			return !c;
		} else if (c == '?' || c == *name) {
			pattern++;
			name++;
		} else if (again) {		/* let the last * take one more */
			pattern = again;
			name = ++from;
		} else {
			return 0;
		}
	}
}

/* Take the marks off a word; returns whether there were any. */
static int unmark(char *word)
{
	static int marked;

	for (marked = 0; *word; word++) {
		marked |= *word & MARK;
		*word &= ~MARK;
	}
	return marked;
}

/* Add a word to the arguments, or the names that it matches, in order. Only the last
 * part of a path may have * and ?. Returns argc; NARG + 1 if they are too many. */
static int expand(char *word, char **argv, int argc, char *names, int *used)
{
	static char *part, *to;
	static const char *name;
	static int i, k, c, dir, first, length;

	for (part = word; *part; part++)
		;
	while (part > word && part[-1] != '/')
		part--;
	length = part - word;
	for (to = part; *to && !(*to & MARK); to++)
		;
	first = argc;
	if (*to) {
		dir = self->cwd;
		if (length) {
			c = *part;
			*part = 0;
			dir = fs_find(word);
			*part = c;
		}
		for (i = 1; i < fs_end; i++) {
			name = fs_name(i);
			if (!fs_in(i, dir) || !match(part, name))
				continue;
			k = length + strlen(name) + 1;
			if (argc >= NARG || *used + k > ARGS)
				return NARG + 1;
			to = names + *used;
			*used += k;
			memcpy(to, word, length);
			memcpy(to + length, name, k - length);
			for (k = argc++; k > first && strcmp(argv[k - 1], to) > 0; k--)
				argv[k] = argv[k - 1];
			argv[k] = to;
		}
	}
	if (argc == first) {
		if (argc >= NARG)
			return NARG + 1;
		unmark(word);
		argv[argc++] = word;
	}
	return argc;
}

/* Commands connected by pipes: "a < b | c > d". */
static int pipeline(char **words, int n, int depth, int background)
{
	static char names[ARGS];	/* found with * and ? */
	/* Static, as that is shorter code. A script calls this again from builtin(), but
	 * then nothing of it is used any more. */
	static struct file in, out, next_in;
	static struct proc *started[NPROC];
	static char *argv[NARG];
	static const char *wrong, *what;
	static int argc, count, i, kind, append, status, number, used;

	in.kind = background ? ON_NULL : ON_TTY;
	count = 0;
	status = 0;
	wrong = 0;
	for (i = 0; i < n; i++) {
		argc = used = 0;
		what = words[i];
		out.kind = ON_TTY;
		next_in.kind = ON_NULL;
		for (; i < n && words[i][0] != (MARK | '|'); i++) {
			kind = words[i][0];
			if (kind != (MARK | '<') && kind != (MARK | '>')) {
				if (argc <= NARG)
					argc = expand(words[i], argv, argc, names, &used);
				continue;
			}
			append = words[i][1];
			if (++i == n) {
				argc = 0;	/* no name: complain below */
				break;
			}
			unmark(words[i]);
			if (kind == (MARK | '<'))
				file_close(&in, 0);
			if (kind == (MARK | '<') ? fs_open(&in, words[i], 'r')
					: fs_open(&out, words[i], append ? 'a' : 'w')) {
				wrong = "cannot open";
				what = words[i];
				break;
			}
		}
		if (wrong)
			break;
		if (!argc || i == n - 1) {
			wrong = "something is missing";
			break;
		}
		for (number = used = 0; argc <= NARG && number < argc; number++)
			used += strlen(argv[number]) + 1;
		if (argc > NARG || used >= ARGS) {
			wrong = "too many arguments";
			break;
		}
		if (count == 0 && i == n) {
			status = builtin(argc, argv, depth);
			if (status >= 0)
				return status;
			status = 0;
		}
		if (i < n) {
			number = pipe_open();
			if (number < 0) {
				wrong = "no pipe left";
				break;
			}
			out.kind = next_in.kind = ON_PIPE;
			out.node = next_in.node = number;
		}
		number = program_find(argv[0]);
		if (number < 0 || !(started[count] = spawn(programs[number].main, argc, argv, &in, &out, !background))) {
			wrong = number < 0 ? "not found" : "too many processes";
			file_close(&out, 1);
			file_close(&next_in, 0);
			break;
		}
		count++;
		in = next_in;
	}
	if (wrong) {
		unmark((char *)what);
		warn("%s: %s\n", what, wrong);
		file_close(&in, 0);	/* so that what writes to it can end */
		status = 127;
	}
	if (background) {
		if (count)
			print("[%d]\n", started[count - 1]->pid);
		return status;
	}
	/* the status is that of the last command, unless they were stopped */
	for (i = 0; i < count; i++) {
		number = wait_for(started[i]);
		if (status != 130 && (number == 130 || !wrong))
			status = number;
	}
	return status;
}

/* Split a line into words, and run what is between ; & && and ||. Quotes group and #
 * starts a comment. */
int run_line(char *line, int depth)
{
	static char space[3][LINE + 32];
	/* Static, as that is shorter code; a script starts here again only from
	 * pipeline(), and after that these are set anew. */
	static char *words[24], *to;
	static int n, in_word, end, quote;
	int c, two, wanted;

	if (depth > 2)
		return 1;
	n = in_word = quote = 0;
	wanted = 1;			/* after && and ||: shall the command run? */
	to = space[depth];
	for (;; line++) {
		c = *line;
		if (quote) {
			if (c == quote || !c) {
				quote = 0;
				if (!c)
					line--;
			} else {
				*to++ = c;
			}
			continue;
		}
		two = (c == '&' || c == '|') && line[1] == c;
		end = !c || c == ';' || c == '&' || two || (c == '#' && !in_word);
		if (end || c == ' ' || c == '\t' || c == '|' || c == '<' || c == '>') {
			if (in_word)
				*to++ = 0;
			in_word = 0;
			if (end) {
				if (n && wanted) {
					last_status = pipeline(words, n, depth, c == '&' && !two);
					if (last_status == 130)
						return last_status;
				}
				if (!c || c == '#')
					return last_status;
				wanted = !two || (last_status == 0) == (c == '&');
				line += two;
				n = 0;
				to = space[depth];
			} else if (c != ' ' && c != '\t' && n < 24) {
				words[n++] = to;
				*to++ = c | MARK;
				if (c == '>' && line[1] == c)
					*to++ = *line++;
				*to++ = 0;
			}
			continue;
		}
		if (!in_word) {
			if (n == 24)
				continue;
			words[n++] = to;
			in_word = 1;
		}
		if (c == '"' || c == '\'')
			quote = c;
		else if (c == '$' && line[1] == '?') {
			line++;
			for (end = 100; end; end /= 10)
				if (last_status >= end || end == 1)
					*to++ = '0' + last_status / end % 10;
		} else
			*to++ = c == '*' || c == '?' ? c | MARK : c;
	}
}

int main(void)
{
	char line[LINE], path[PATH_MAX];

	hack_screen_clear();
	proc_init();
	fs_init();
	self->cwd = fs_find("/home");
	print("HackOS 1.0 -- %u words of disk free. Type help, or cat readme.\n\n",
	      fs_free() * BLOCK);
	for (;;) {
		if (hack_column())
			put('\n');
		fs_path(self->cwd, path);
		print("%s$ ", path);
		if (read_line(line, LINE - 1, 1) > 0)
			run_line(line, 0);
	}
}
