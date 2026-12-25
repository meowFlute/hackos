/* fs.c -- a file system in RAM: nodes, and chains of blocks for the contents. */
#include "os.h"

struct node nodes[NNODE];
static unsigned char next[NBLOCK];	/* NONE: last of its file; own number: free */

/* The contents. The first files are in their blocks from the start, as strings
 * elsewhere would take their RAM twice; each needs a zero after it. These blocks are
 * an array of their own, because the linker packs arrays only if they are full. */
enum { NFIRST = 21 };
static char rest[NBLOCK - NFIRST][BLOCK];
static struct {
	char readme[7 * BLOCK], demo[4 * BLOCK], sine[5 * BLOCK], guess[5 * BLOCK];
} first = {
	"Try:  ls /bin | wc\n"
	"      cat readme | grep the | sort\n"
	"      stars &   then  ps  and  kill\n"
	"      sh demo.sh    basic sine.bas\n"
	"      edit note     snake\n"
	"      help | less   echo '2^20' | bc\n"
	"Esc or Ctrl+C stops the program.\n",

	"# a script\n"
	"echo Primes with a 7:\n"
	"primes 200 | grep 7 | wc -l\n"
	"seq 5 > /tmp/n; seq 3 >> /tmp/n\n"
	"sort /tmp/n | head -n 4\n",

	"10 REM A CIRCLE, WITHOUT SIN OR COS\n"
	"20 CLS\n"
	"30 LET X=1000:LET Y=0\n"
	"40 FOR I=1 TO 402\n"
	"50 PLOT 256+X/10,128+Y/10\n"
	"60 LET X=X-Y/64:LET Y=Y+X/64\n"
	"70 NEXT I\n",

	"10 LET N=RND(100)\n"
	"20 INPUT \"YOUR GUESS\";G\n"
	"30 IF G<N THEN PRINT \"MORE\":GOTO 20\n"
	"40 IF G>N THEN PRINT \"LESS\":GOTO 20\n"
	"50 PRINT \"YES!\"\n"
};

static char *block(int b)
{
	return b < NFIRST ? first.readme + b * BLOCK : rest[b - NFIRST];
}

int fs_end;

int fs_type(int node)
{
	if (node >= NNODE)
		return PROGRAM;
	return node < 0 ? FREE : nodes[node].type;
}

const char *fs_name(int node)
{
	return node >= NNODE ? programs[node - NNODE].name : nodes[node].name;
}

int fs_in(int node, int dir)
{
	if (node >= NNODE)
		return dir == BIN;
	return nodes[node].type != FREE && nodes[node].parent == dir;
}

static void copy_name(char *to, const char *from)
{
	static int i;

	for (i = 0; i < NAME - 1 && from[i] && from[i] != '/'; i++)
		to[i] = from[i];
	to[i] = 0;
}

static int child(int dir, const char *name)
{
	static char part[NAME];
	static int i;

	copy_name(part, name);
	for (i = 1; i < fs_end; i++)
		if (fs_in(i, dir) && same(fs_name(i), part))
			return i;
	return -1;
}

/* Walk to the last part of a path; that is left in *last. -1: no such directory */
static int walk(const char *path, const char **last)
{
	static int dir;
	static const char *end;

	dir = self ? self->cwd : 0;
	if (*path == '/')
		dir = 0;
	for (;;) {
		while (*path == '/')
			path++;
		*last = path;
		for (end = path; *end && *end != '/'; end++)
			;
		if (path[0] == '.' && end == path + 1) {
			*last = path = end;
		} else if (path[0] == '.' && path[1] == '.' && end == path + 2) {
			dir = nodes[dir].parent;
			*last = path = end;
		} else {
			while (*end == '/')
				end++;
			if (!*end)
				return dir;
			dir = child(dir, path);
			if (fs_type(dir) != DIR)
				return -1;
			path = end;
		}
		if (!*path)
			return dir;
	}
}

int fs_find(const char *path)
{
	static const char *last;
	static int dir;

	dir = walk(path, &last);
	if (dir < 0 || !*last)
		return dir;
	return child(dir, last);
}

static int make_node(int dir, int type)
{
	static int i;

	for (i = 1; i < NNODE; i++)
		if (nodes[i].type == FREE) {
			nodes[i].type = type;
			nodes[i].parent = dir;
			nodes[i].size = 0;
			nodes[i].first = NONE;
			return i;
		}
	return -1;
}

int fs_make(const char *path, int type)
{
	static const char *last;
	static int dir, i;

	dir = walk(path, &last);
	if (dir < 0)
		return -1;
	if (!*last)
		return dir;
	i = child(dir, last);
	if (i >= 0)
		return i;
	if (dir == BIN)
		return -1;
	i = make_node(dir, type);
	if (i >= 0)
		copy_name(nodes[i].name, last);
	return i;
}

int fs_temporary(void)
{
	return make_node(NONE, FILE);
}

void fs_truncate(int node)
{
	static int b, following;

	for (b = nodes[node].first; b != NONE; b = following) {
		following = next[b];
		next[b] = b;
	}
	nodes[node].first = NONE;
	nodes[node].size = 0;
}

int fs_remove(int node)
{
	static int i;

	if (node == ROOT || node == BIN || node >= NNODE)
		return -1;
	if (nodes[node].type == DIR) {
		for (i = 1; i < NNODE; i++)
			if (nodes[i].type != FREE && nodes[i].parent == node)
				return -1;
		for (i = 0; i < NPROC; i++)
			if (procs[i].state != UNUSED && procs[i].cwd == node)
				return -1;
	}
	if (nodes[node].type == FILE)
		fs_truncate(node);
	nodes[node].type = FREE;
	return 0;
}

int fs_append(int node, int c)
{
	static struct node *n;
	static int offset, b, last;

	n = &nodes[node];
	offset = n->size & (BLOCK - 1);
	if (offset == 0) {
		for (b = 0; b < NBLOCK && next[b] != b; b++)
			;
		if (b == NBLOCK)
			return -1;
		next[b] = NONE;
		if (n->first == NONE)
			n->first = b;
		else {
			for (last = n->first; next[last] != NONE; last = next[last])
				;
			next[last] = b;
		}
	} else {
		for (b = n->first; next[b] != NONE; b = next[b])
			;
	}
	block(b)[offset] = c;
	n->size++;
	return 0;
}

int fs_getc(struct file *f)
{
	static struct node *n;
	static int offset;

	n = &nodes[f->node];
	if (n->type != FILE || f->pos >= n->size)
		return -1;
	offset = f->pos & (BLOCK - 1);
	if (offset == 0)
		f->block = f->pos ? next[f->block] : n->first;
	f->pos++;
	return block(f->block)[offset];
}

int fs_open(struct file *f, const char *path, int mode)
{
	int node;

	f->pos = 0;
	f->kind = ON_FILE;
	if (same(path, "/dev/null")) {
		f->kind = ON_NULL;
		return 0;
	}
	node = mode == 'r' ? fs_find(path) : fs_make(path, FILE);
	if (fs_type(node) != FILE)
		return -1;
	if (mode == 'w')
		fs_truncate(node);
	f->node = node;
	return 0;
}

void fs_path(int node, char *path)
{
	static int chain[8], n, i;
	static const char *s;

	for (n = 0; node && n < 8; node = nodes[node].parent)
		chain[n++] = node;
	if (!n)
		*path++ = '/';
	while (n--) {
		*path++ = '/';
		for (s = nodes[chain[n]].name, i = 0; *s && i < 6 + 6 * (n == 0); i++)
			*path++ = *s++;
	}
	*path = 0;
}

int fs_free(void)
{
	int b, count;

	for (b = count = 0; b < NBLOCK; b++)
		count += next[b] == b;
	return count;
}

/* Name one of the first files; returns the block after it. */
static int store(const char *path, int b, int end)
{
	struct node *n;

	n = &nodes[fs_make(path, FILE)];
	n->first = b;
	n->size = strlen(block(b));
	for (; b < end; b++)
		next[b] = b + 1;
	next[b - 1] = NONE;
	return end;
}

void fs_init(void)
{
	int i;

	for (fs_end = NNODE; programs[fs_end - NNODE].name; fs_end++)
		;
	for (i = 0; i < NBLOCK; i++)
		next[i] = i;
	nodes[ROOT].type = DIR;
	fs_make("/bin", DIR);		/* in the order of the enum in os.h */
	fs_make("/dev", DIR);
	fs_make("/dev/null", FILE);
	fs_make("/tmp", DIR);
	fs_make("/home", DIR);
	i = store("/home/readme", 0, 7);
	i = store("/home/demo.sh", i, i + 4);
	i = store("/home/sine.bas", i, i + 5);
	store("/home/guess.bas", i, i + 5);
}
