/* bc.c -- a calculator with the variables a to z. Numbers are decimal, with as many
 * digits as double precision has; a digit takes a word. All of it is in work[], so
 * that only one bc runs at a time, and the rest can be static, which is short code. */
#include "os.h"

enum { DIGITS = 16, SPACE = 2 * DIGITS + 2, DEPTH = 24, HUGE_ = 999 };
struct number {
	int minus, e;			/* the first digit is that of 10 to the e */
	int d[DIGITS];			/* the first is 0 only if the number is */
};
#define variables ((struct number *)work)
/* the operands that wait for others, after the variables */
#define operands ((struct number *)work + 26)
#define line (work + (26 + DEPTH + 2) * sizeof(struct number))

static const char *at, *problem;
static int depth;
static int digits[SPACE];	/* a result before it is rounded */
static int digits_e;			/* of digits[0] */

static void clear(void)
{
	memset(digits, 0, sizeof digits);
}

/* Carry, round and store digits[]; what is in them may be from -9 to 1296,
 * and all of it below zero. */
static void store(struct number *to)
{
	static int i, first, carry;

	for (;;) {
		carry = 0;
		for (i = SPACE - 1; i >= 0; i--) {
			carry += digits[i];
			digits[i] = carry % 10;
			carry /= 10;
			if (digits[i] < 0) {
				digits[i] += 10;
				carry--;
			}
		}
		if (carry < 0) {		/* below zero: the other way around */
			for (i = 0; i < SPACE; i++)
				digits[i] = -digits[i];
			digits[0] += 10;
			to->minus = !to->minus;
			continue;
		}
		for (first = 0; first <= DIGITS + 1 && !digits[first]; first++)
			;
		i = first + DIGITS;
		if (first > DIGITS + 1 || digits[i] < 5)
			break;
		digits[i - 1]++;	/* round up, and carry again */
		for (; i < SPACE; i++)
			digits[i] = 0;
	}
	to->e = digits_e - first;
	memcpy(to->d, digits + first, DIGITS);
	if (!to->d[0])
		to->e = to->minus = 0;
	if (to->e > HUGE_)
		problem = "too large";
	if (to->e < -HUGE_)
		memset(to, 0, sizeof *to);
}

/* a = a + b */
static void add(struct number *a, const struct number *b)
{
	static int i, k;

	clear();
	digits_e = (a->e > b->e || !b->d[0] ? a->e : b->e) + 1;
	for (i = 0; i < DIGITS; i++) {
		k = digits_e - a->e + i;
		if (k < SPACE)
			digits[k] += a->minus ? -a->d[i] : a->d[i];
		k = digits_e - b->e + i;
		if (k < SPACE)
			digits[k] += b->minus ? -b->d[i] : b->d[i];
	}
	a->minus = 0;
	store(a);
}

static void multiply(struct number *a, const struct number *b)
{
	static int i, k;

	clear();
	for (i = 0; i < DIGITS; i++)
		if (a->d[i])
			for (k = 0; k < DIGITS; k++)
				digits[i + k + 1] += a->d[i] * b->d[k];
	digits_e = a->e + b->e + 1;
	a->minus ^= b->minus;
	store(a);
}

/* Add b to digits[], or subtract it, from digits[1] on. */
static void add_here(const struct number *b, int sign)
{
	static int i, n;

	for (i = DIGITS; i; i--) {
		n = digits[i] + sign * b->d[i - 1];
		if (n < 0) {
			n += 10;
			digits[i - 1]--;
		} else if (n > 9) {
			n -= 10;
			digits[i - 1]++;
		}
		digits[i] = n;
	}
}

/* a = a / b, or what is left after the whole part of that */
static void divide(struct number *a, const struct number *b, int rest)
{
	static int quotient[DIGITS + 2];
	static int i, n, steps;

	if (!b->d[0]) {
		problem = "division by zero";
		return;
	}
	digits_e = a->e - b->e;
	steps = rest ? digits_e + 1 : DIGITS + 2;
	if (steps <= 0)
		return;
	/* On paper: digits[] is what is left, and moves left below b. */
	clear();
	memcpy(digits + 1, a->d, DIGITS);
	for (i = 0; ; ) {
		for (n = -1; digits[0] >= 0; n++)
			add_here(b, -1);
		add_here(b, 1);		/* that was once too often */
		if (i < DIGITS + 2)
			quotient[i] = n;
		if (++i == steps)
			break;
		memcpy(digits, digits + 1, DIGITS);
		digits[DIGITS] = 0;
	}
	if (rest) {
		digits_e = b->e + 1;
	} else {
		clear();
		memcpy(digits, quotient, DIGITS + 2);
		a->minus ^= b->minus;
	}
	store(a);
}

/* a = a to the b */
static void power(struct number *a, const struct number *b)
{
	static struct number r;
	static int i, n;

	for (i = n = 0; i < DIGITS; i++)
		if (i <= b->e && b->e < 4)
			n = n * 10 + b->d[i];
		else if (b->d[i])
			problem = "bad power";
	memset(&r, 0, sizeof r);
	r.d[0] = 1;
	i = b->minus;
	for (; n && !problem; n >>= 1) {
		if (n & 1)
			multiply(&r, a);
		if (n > 1)
			multiply(a, a);
	}
	if (i) {
		memset(a, 0, sizeof *a);
		a->d[0] = 1;
		divide(a, &r, 0);
	} else {
		*a = r;
	}
}

static int next_sign(void)
{
	while (*at == ' ' || *at == '\t')
		at++;
	return *at;
}

static void read_number(struct number *to)
{
	static int k, c, point;

	clear();
	digits_e = point = 0;
	for (k = 1; ; at++) {
		c = *at;
		if (c == '.' && !point) {
			point = 1;
			continue;
		}
		if (c < '0' || c > '9')
			break;
		if (k == 1 && c == '0') {	/* not a digit that counts */
			digits_e -= point;
			continue;
		}
		if (k < SPACE)
			digits[k++] = c - '0';
		digits_e += !point;
	}
	to->minus = 0;
	store(to);
}

/* Read and calculate what is joined by operators that bind at least this strongly. */
static void expression(int least, struct number *a)
{
	int c, strength;

	c = next_sign();
	if (++depth > DEPTH) {
		problem = "too deep";
	} else if (c == '-') {
		at++;
		expression(4, a);
		a->minus = !a->minus && a->d[0];
	} else if (c == '(') {
		at++;
		expression(1, a);
		if (next_sign() != ')')
			problem = "syntax error";
		at++;
	} else if (c >= 'a' && c <= 'z') {
		at++;
		*a = variables[c - 'a'];
	} else if ((c >= '0' && c <= '9') || c == '.') {
		read_number(a);
	} else {
		problem = "syntax error";
	}
	while (!problem) {
		c = next_sign();
		strength = c == '^' ? 3 : c == '*' || c == '/' || c == '%' ? 2 : c == '+' || c == '-';
		if (!strength || strength < least)
			break;
		at++;
		expression(strength + (c != '^'), a + 1);
		if (problem)
			break;
		if (c == '^')
			power(a, a + 1);
		else if (c == '*')
			multiply(a, a + 1);
		else if (c == '/' || c == '%')
			divide(a, a + 1, c == '%');
		else {
			if (c == '-')
				a[1].minus ^= 1;
			add(a, a + 1);
		}
	}
	depth--;
}

static void print_number(const struct number *a)
{
	static int i, last, point;

	for (last = DIGITS - 1; last && !a->d[last]; last--)
		;
	if (a->minus)
		put('-');
	/* the point comes after this digit */
	point = a->e >= -5 && a->e < DIGITS ? a->e : 0;
	for (i = point < 0 ? point : 0; i <= last || i <= point; i++) {
		put(i < 0 || i > last ? '0' : '0' + a->d[i]);
		if (i == point && i < last)
			put('.');
	}
	if (point != a->e)
		print("e%d", a->e);
	put('\n');
}

int bc_main(int argc, char **argv)
{
	static const char *start;
	static int name, status;

	if (work_claim())
		return 1;
	memset(work, 0, 26 * sizeof(struct number));
	status = 0;
	while (get_line(line) && !same(line, "quit")) {
		problem = 0;
		for (at = line; !problem && next_sign() && *at != '#'; ) {
			if (*at == ';') {
				at++;
				continue;
			}
			start = at;
			name = *at++;
			if (name < 'a' || name > 'z' || next_sign() != '=') {
				at = start;
				name = 0;
			} else {
				at++;
			}
			depth = 0;
			expression(1, operands);
			if (!problem && next_sign() && *at != ';' && *at != '#')
				problem = "syntax error";
			if (problem) {
				warn("%s\n", problem);
				status = 1;
			} else if (name) {
				variables[name - 'a'] = *operands;
			} else {
				print_number(operands);
			}
		}
	}
	return status;
}
