/* basic.c -- a BASIC interpreter for integers.
 *
 * The program is its text, in order of line numbers, in work[].  Statements:
 * LET (or not), PRINT, INPUT, IF THEN, GOTO, GOSUB, RETURN, FOR TO STEP, NEXT,
 * PLOT x,y[,0], POKE, CLS, WAIT ms, REM, END, and RUN, LIST, NEW, SAVE, LOAD, BYE.
 * Functions: RND(n), PEEK(a), ABS(x), KEY(0).  Variables: A to Z, and @(i).
 */
#include "os.h"

enum { DEPTH = 8 };
static char *cp;			/* what is being read */
static char *stop;			/* end of the program */
static const char *error;
static int variables[26];
static struct { char *back; int variable, limit, step; } stack[DEPTH];
static int depth;			/* a GOSUB has variable -1 */
static int jumped;			/* cp is at the start of a statement */

static int expression(void);

static void fail(const char *message)
{
	if (!error)
		error = message;
}

static void spaces(void)
{
	while (*cp == ' ')
		cp++;
}

/* Skip c if it is next. */
static int is(int c)
{
	spaces();
	if (*cp != c)
		return 0;
	cp++;
	return 1;
}

static void need(int c)
{
	if (!is(c))
		fail("syntax error");
}

static int upper(int c)
{
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int word(const char *w)
{
	static char *p;

	spaces();
	for (p = cp; *w; p++, w++)
		if (upper(*p) != *w)
			return 0;
	cp = p;
	return 1;
}

static int digit(void)
{
	spaces();
	return *cp >= '0' && *cp <= '9';
}

static int number(void)
{
	int n;

	for (n = 0; *cp >= '0' && *cp <= '9'; cp++)
		n = n * 10 + *cp - '0';
	return n;
}

static int in_brackets(void)
{
	int n;

	need('(');
	n = expression();
	need(')');
	return n;
}

/* An assignable place, or NULL and nothing read. */
static int *place(void)
{
	static int i, c;

	spaces();
	if (*cp == '@') {			/* the words after the program */
		cp++;
		i = in_brackets();
		if (i < 0 || stop + 1 + i >= work + WORK) {
			fail("index out of range");
			i = 0;
		}
		return (int *)stop + 1 + i;
	}
	c = upper(*cp);
	if (c < 'A' || c > 'Z')
		return (int *)0;
	cp++;
	return &variables[c - 'A'];
}

static int factor(void)
{
	int n, *p;

	if (digit())
		return number();
	if (is('-'))
		return -factor();
	if (*cp == '(')
		return in_brackets();
	if (word("RND")) {
		n = in_brackets();
		return n > 0 ? (int)(random_() % (unsigned)n) : 0;
	}
	if (word("PEEK"))
		return *(int *)in_brackets();
	if (word("ABS")) {
		n = in_brackets();
		return n < 0 ? -n : n;
	}
	if (word("KEY")) {
		in_brackets();
		return key_poll();
	}
	p = place();
	if (p)
		return *p;
	fail("syntax error");
	return 0;
}

static int term(void)
{
	int n, m, by;

	n = factor();
	for (;;) {
		if (is('*')) {
			n *= factor();
		} else if (*cp == '/' || *cp == '%') {
			m = *cp++;
			by = factor();
			if (!by) {
				fail("division by zero");
				return 0;
			}
			n = m == '/' ? n / by : n % by;
		} else {
			return n;
		}
	}
}

static int sum(void)
{
	int n;

	n = term();
	for (;;) {
		if (is('+'))
			n += term();
		else if (is('-'))
			n -= term();
		else
			return n;
	}
}

static int expression(void)
{
	int n, m, wanted;

	n = sum();
	wanted = is('<');
	if (is('>'))
		wanted |= 4;
	if (is('='))
		wanted |= 2;
	if (!wanted)
		return n;
	m = sum();
	return (wanted & (n < m ? 1 : n == m ? 2 : 4)) != 0;
}

static char *end_of_line(char *p)
{
	while (*p && *p != '\n')
		p++;
	return p;
}

/* The first line with at least this number. */
static char *find(int line)
{
	static char *p, *before;
	static int n;

	before = cp;
	for (p = work; *p; p = end_of_line(p) + 1) {
		cp = p;
		n = number();
		if (n >= line)
			break;
	}
	cp = before;
	return p;
}

static void go(int line)
{
	static char *p;
	static int n;

	p = find(line);
	cp = p;
	n = number();
	jumped = 1;
	if (!*p || n != line)
		fail("no such line");
}

/* Put a line into the program, instead of the one with its number. */
static void store(char *line)
{
	static char *p, *end;
	static int n, size, old, i;

	cp = line;
	n = number();
	spaces();
	size = *cp ? (int)(end_of_line(line) - line) + 1 : 0;
	p = find(n);
	cp = p;
	old = 0;
	if (*p && number() == n)
		old = (int)(end_of_line(p) - p) + 1;
	end = stop + size - old;
	if (end >= work + WORK - 1) {
		fail("the program is too long");
		return;
	}
	if (size > old)
		for (i = (int)(stop - p); i >= old; i--)
			p[i + size - old] = p[i];
	else
		memcpy(p + size, p + old, stop - p - old + 1);
	stop = end;
	if (size) {
		memcpy(p, line, size - 1);
		p[size - 1] = '\n';
	}
}

static void print_items(void)
{
	static int newline, n;

	newline = 1;
	for (;;) {
		spaces();
		if (!*cp || *cp == '\n' || *cp == ':')
			break;
		newline = 1;
		if (is('"')) {
			while (*cp && *cp != '\n' && *cp != '"')
				put(*cp++);
			need('"');
		} else if (is(';')) {
			newline = 0;
		} else if (is(',')) {
			put('\t');
			newline = 0;
		} else {
			n = expression();
			if (error)
				return;
			print("%d", n);
		}
	}
	if (newline)
		put('\n');
}

static void input(void)
{
	static int *p;
	char line[16], *before;

	if (is('"')) {
		while (*cp && *cp != '"')
			put(*cp++);
		need('"');
		need(';');
	}
	do {
		p = place();
		if (!p) {
			fail("syntax error");
			return;
		}
		puts_("? ");
		read_line(line, 15, 0);
		before = cp;
		cp = line;
		*p = expression();
		cp = before;
	} while (is(','));
}

static void next(void)
{
	static int *p, i;
	static char *before;

	before = cp;
	p = place();
	if (!p)
		cp = before;
	while (depth) {
		i = stack[depth - 1].variable;
		if (i >= 0 && (!p || p == &variables[i])) {
			p = &variables[i];
			*p += stack[depth - 1].step;
			if (stack[depth - 1].step < 0 ? *p < stack[depth - 1].limit
						      : *p > stack[depth - 1].limit)
				depth--;
			else
				cp = stack[depth - 1].back;
			return;
		}
		if (i < 0)
			break;
		depth--;
	}
	fail("NEXT without FOR");
}

static int list(void)
{
	static char *p;

	for (p = work; *p; p++)
		put(*p);
	return 0;
}

static void load(void)
{
	static struct file f;
	char line[LINE], name[LINE];
	static int c, n;

	spaces();
	for (n = 0; *cp > ' '; )
		name[n++] = *cp++;
	name[n] = 0;
	if (fs_open(&f, name, 'r')) {
		fail("cannot open the file");
		return;
	}
	*work = 0;
	stop = work;
	do {
		for (n = 0; (c = fs_getc(&f)) >= 0 && c != '\n'; )
			if (n < LINE - 1)
				line[n++] = c;
		line[n] = 0;
		if (n)
			store(line);
	} while (c >= 0 && !error);
	cp = "";
}

static void save(void)
{
	static struct file f;
	static char *p;

	spaces();
	if (!*cp || fs_open(&f, cp, 'w')) {
		fail("cannot make the file");
		return;
	}
	for (p = work; *p; p++)
		if (fs_append(f.node, *p))
			fail("the disk is full");
	cp = "";
}

/* One statement. Returns 0 to stop the program. */
static int statement(void)
{
	static int *p, n, m, on;

	if (word("PRINT")) {
		print_items();
	} else if (word("IF")) {
		n = expression();
		if (!word("THEN"))
			fail("no THEN");
		if (!n)
			cp = end_of_line(cp);
		else if (digit())
			go(number());
		else
			return statement();
	} else if (word("GOTO")) {
		go(expression());
	} else if (word("GOSUB")) {
		n = expression();
		if (depth == DEPTH) {
			fail("nested too deeply");
			return 0;
		}
		stack[depth].back = cp;
		stack[depth++].variable = -1;
		go(n);
	} else if (word("RETURN")) {
		while (depth && stack[depth - 1].variable >= 0)
			depth--;
		if (!depth) {
			fail("RETURN without GOSUB");
			return 0;
		}
		cp = stack[--depth].back;
	} else if (word("FOR")) {
		p = place();
		if (!p || p < variables || p >= variables + 26 || depth == DEPTH) {
			fail("cannot start this loop");
			return 0;
		}
		need('=');
		*p = expression();
		if (!word("TO"))
			fail("no TO");
		stack[depth].limit = expression();
		stack[depth].step = word("STEP") ? expression() : 1;
		stack[depth].variable = (int)(p - variables);
		stack[depth++].back = cp;
	} else if (word("NEXT")) {
		next();
	} else if (word("INPUT")) {
		input();
	} else if (word("PLOT")) {
		n = expression();
		need(',');
		m = expression();
		on = is(',') ? expression() : 1;
		plot(n, m, on);
	} else if (word("POKE")) {
		n = expression();
		need(',');
		m = expression();
		if (!error)
			*(int *)n = m;
	} else if (word("CLS")) {
		hack_screen_clear();
	} else if (word("WAIT")) {
		sleep_ms(expression());
	} else if (word("REM")) {
		cp = end_of_line(cp);
	} else if (word("END")) {
		return 0;
	} else {
		word("LET");
		p = place();
		need('=');
		n = expression();
		if (p && !error)
			*p = n;
		else
			fail("syntax error");
	}
	return !error;
}

static void run(void)
{
	static char *p;
	static int steps;

	memset(variables, 0, sizeof variables);
	depth = jumped = 0;
	steps = 0;
	cp = work;
	number();
	while (*cp) {
		if (!statement())
			break;
		if (++steps == 16) {		/* let others run, look for Esc */
			steps = 0;
			key_poll();
		}
		if (jumped) {
			jumped = 0;
			continue;
		}
		spaces();
		if (*cp == ':') {
			cp++;
		} else if (*cp == '\n') {
			cp++;
			number();
		} else if (*cp) {
			fail("syntax error");
			break;
		}
	}
	if (error) {
		for (p = cp; p > work && p[-1] != '\n'; p--)
			;
		cp = p;
		print("%s in line %d\n", error, number());
		error = (const char *)0;
	}
}

int basic_main(int argc, char **argv)
{
	char line[LINE];

	if (work_claim())
		return 1;
	*work = 0;
	stop = work;
	error = (const char *)0;
	if (argc > 1) {
		cp = argv[1];
		load();
		if (error) {
			warn("%s\n", error);
			return 1;
		}
		run();
		return 0;
	}
	print("BASIC, %d characters free. RUN LIST NEW SAVE LOAD BYE\n", WORK);
	for (;;) {
		puts_("> ");
		if (read_line(line, LINE - 1, 0) < 0)
			return 0;
		cp = line;
		if (digit())
			store(line);
		else if (word("BYE"))
			return 0;
		else if (word("RUN"))
			run();
		else if (word("LIST"))
			list();
		else if (word("NEW"))
			*(stop = work) = 0;
		else if (word("LOAD"))
			load();
		else if (word("SAVE"))
			save();
		else if (*cp)
			statement();
		if (error)
			print("%s\n", error);
		error = (const char *)0;
	}
}
