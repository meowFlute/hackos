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
	int c, n;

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
	int node;

	if (same(argv[0], "cd")) {
		node = fs_find(argc > 1 ? argv[1] : "/home");
		if (node < 0 || nodes[node].type != DIR) {
			warn("no directory %s\n", argv[1]);
			return 1;
		}
		self->cwd = node;
		return 0;
	}
	if (same(argv[0], "sh")) {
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

/* One command of a pipeline, or a whole one: "a < b | c > d &". */
static int pipeline(char **words, int n, int depth)
{
	struct file in, out, next_in;
	struct proc *started[NPROC];
	char *argv[NARG];
	int argc, count, i, node, background, status, number;

	background = n && same(words[n - 1], "&");
	n -= background;
	if (!n)
		return last_status;
	in.kind = ON_TTY;
	if (background)
		in.kind = ON_NULL;
	count = 0;
	status = 0;
	for (i = 0; i < n; i++) {
		argc = 0;
		out.kind = ON_TTY;
		next_in.kind = ON_NULL;
		for (; i < n && !same(words[i], "|"); i++) {
			node = words[i][0];
			if ((node == '<' || node == '>') && (words[i][1] == 0 || same(words[i], ">>"))) {
				if (words[i][1])
					node = 'a';
				if (i + 1 == n)
					break;
				i++;
				if (node == '<' ? fs_open(&in, words[i], 'r')
						: fs_open(&out, words[i], node == 'a' ? 'a' : 'w')) {
					warn("cannot open %s\n", words[i]);
					status = 1;
				}
			} else if (argc < NARG) {
				argv[argc++] = words[i];
			}
		}
		if (!argc || status) {
			status = 1;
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
				warn("no pipe left\n");
				status = 1;
				break;
			}
			out.kind = next_in.kind = ON_PIPE;
			out.node = next_in.node = number;
		}
		node = fs_find(argv[0]);
		if (node < 0 || nodes[node].type != PROGRAM) {
			/* search in /bin */
			for (number = 0; programs[number].name; number++)
				if (same(programs[number].name, argv[0]))
					break;
		} else {
			number = nodes[node].first;
		}
		if (!programs[number].name || !(started[count] = spawn(programs[number].main, argc, argv, &in, &out, !background))) {
			warn(programs[number].name ? "too many processes\n" : "%s: not found\n", argv[0]);
			file_close(&in, 0);
			file_close(&out, 1);
			file_close(&next_in, 0);
			status = 127;
			break;
		}
		count++;
		in = next_in;
	}
	if (background) {
		if (count)
			print("[%d]\n", started[count - 1]->pid);
		return status;
	}
	for (i = 0; i < count; i++) {
		number = wait_for(started[i]);
		if (!status || number == 130)
			status = number;
	}
	return status;
}

/* Split a line into words; quotes group and # starts a comment. */
int run_line(char *line, int depth)
{
	static char space[3][LINE + 32];
	char *words[24], *to, c, quote;
	int n, in_word, end;

	if (depth > 2)
		return 1;
	n = in_word = quote = 0;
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
		end = !c || c == ';' || (c == '#' && !in_word);
		if (end || c == ' ' || c == '\t' || c == '|' || c == '<' || c == '>' || c == '&') {
			if (in_word)
				*to++ = 0;
			in_word = 0;
			if (end) {
				if (n)
					last_status = pipeline(words, n, depth);
				if (c != ';' || last_status == 130)
					return last_status;
				n = 0;
				to = space[depth];
			} else if (c != ' ' && c != '\t' && n < 24) {
				words[n++] = to;
				*to++ = c;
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
			if (last_status >= 100)
				*to++ = '0' + last_status / 100;
			if (last_status >= 10)
				*to++ = '0' + last_status / 10 % 10;
			*to++ = '0' + last_status % 10;
		} else
			*to++ = c;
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
