/* fs.c -- a file system in RAM: nodes, and chains of blocks for the contents. */
#include "os.h"

struct node nodes[NNODE];
static unsigned char next[NBLOCK];	/* NONE: last of its file; own number: free */
static char blocks[NBLOCK][BLOCK];

static void copy_name(char *to, const char *from)
{
	int i;

	for (i = 0; i < NAME - 1 && from[i] && from[i] != '/'; i++)
		to[i] = from[i];
	to[i] = 0;
}

static int child(int dir, const char *name)
{
	char part[NAME];
	struct node *n;
	int i;

	copy_name(part, name);
	for (i = 1, n = &nodes[1]; i < NNODE; i++, n++)
		if (n->type != FREE && n->parent == dir && same(n->name, part))
			return i;
	return -1;
}

/* Walk to the last part of a path; that is left in *last. -1: no such directory */
static int walk(const char *path, const char **last)
{
	int dir;
	const char *end;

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
			if (dir < 0 || nodes[dir].type != DIR)
				return -1;
			path = end;
		}
		if (!*path)
			return dir;
	}
}

int fs_find(const char *path)
{
	const char *last;
	int dir;

	dir = walk(path, &last);
	if (dir < 0 || !*last)
		return dir;
	return child(dir, last);
}

int fs_make(const char *path, int type)
{
	const char *last;
	int dir, i;

	dir = walk(path, &last);
	if (dir < 0)
		return -1;
	if (!*last)
		return dir;
	i = child(dir, last);
	if (i >= 0)
		return i;
	for (i = 1; i < NNODE; i++)
		if (nodes[i].type == FREE) {
			nodes[i].type = type;
			nodes[i].parent = dir;
			nodes[i].size = 0;
			nodes[i].first = NONE;
			copy_name(nodes[i].name, last);
			return i;
		}
	return -1;
}

void fs_truncate(int node)
{
	int b, following;

	for (b = nodes[node].first; b != NONE; b = following) {
		following = next[b];
		next[b] = b;
	}
	nodes[node].first = NONE;
	nodes[node].size = 0;
}

int fs_remove(int node)
{
	int i;

	if (nodes[node].type == DIR) {
		if (!node)
			return -1;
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
	struct node *n;
	int offset, b, last;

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
	blocks[b][offset] = c;
	n->size++;
	return 0;
}

int fs_getc(struct file *f)
{
	struct node *n;
	int offset;

	n = &nodes[f->node];
	if (n->type != FILE || f->pos >= n->size)
		return -1;
	offset = f->pos & (BLOCK - 1);
	if (offset == 0)
		f->block = f->pos ? next[f->block] : n->first;
	f->pos++;
	return blocks[f->block][offset];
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
	if (node < 0 || nodes[node].type != FILE)
		return -1;
	if (mode == 'w')
		fs_truncate(node);
	f->node = node;
	return 0;
}

void fs_path(int node, char *path)
{
	int chain[8], n, i;
	const char *s;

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

static void store(const char *path, const char *text)
{
	int node;

	node = fs_make(path, FILE);
	while (*text)
		fs_append(node, *text++);
}

void fs_init(void)
{
	int i;
	int node;

	for (i = 0; i < NBLOCK; i++)
		next[i] = i;
	nodes[0].type = DIR;
	fs_make("/bin", DIR);
	for (i = 0; programs[i].name; i++) {
		node = fs_make("/bin/x", PROGRAM);
		copy_name(nodes[node].name, programs[i].name);
		nodes[node].first = i;
	}
	fs_make("/dev", DIR);
	fs_make("/dev/null", FILE);
	fs_make("/tmp", DIR);
	fs_make("/home", DIR);
	store("/home/readme",
	      "Try:  ls /bin | wc\n"
	      "      cat readme | grep the | sort\n"
	      "      stars &   then  ps  and  kill\n"
	      "      sh demo.sh    basic sine.bas\n"
	      "      edit note     snake\n"
	      "Esc or Ctrl+C stops the program.\n");
	store("/home/demo.sh",
	      "# a script\n"
	      "echo Primes with a 7:\n"
	      "primes 200 | grep 7 | wc -l\n"
	      "seq 5 > /tmp/n; seq 3 >> /tmp/n\n"
	      "sort /tmp/n | head -n 4\n");
	store("/home/sine.bas",
	      "10 REM A CIRCLE, WITHOUT SIN OR COS\n"
	      "20 CLS\n"
	      "30 LET X=1000:LET Y=0\n"
	      "40 FOR I=1 TO 402\n"
	      "50 PLOT 256+X/10,128+Y/10\n"
	      "60 LET X=X-Y/64:LET Y=Y+X/64\n"
	      "70 NEXT I\n");
	store("/home/guess.bas",
	      "10 LET N=RND(100)\n"
	      "20 INPUT \"YOUR GUESS\";G\n"
	      "30 IF G<N THEN PRINT \"MORE\":GOTO 20\n"
	      "40 IF G>N THEN PRINT \"LESS\":GOTO 20\n"
	      "50 PRINT \"YES!\"\n");
}
