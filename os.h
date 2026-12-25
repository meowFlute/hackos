/* os.h -- HackOS: a small Unix-like system for the Hack computer.
 *
 * The Hack has no interrupts and cannot run code from RAM.  So the programs are
 * part of the ROM image, and processes take turns voluntarily: whenever one
 * waits for a key, a pipe or the clock, or prints something, others may run.
 * A C byte is a word of 16 bits here, and so is a character in a file.
 */
#ifndef OS_H
#define OS_H

#include <hack.h>
#include <hackpad.h>
#include <libhack.h>
#include <stdarg.h>

/* ---- keys (codes of the Hack keyboard) */
enum {
	KEY_INTR = 3, KEY_EOF = 4, KEY_ENTER = 128, KEY_BACK = 129, KEY_LEFT = 130,
	KEY_UP = 131, KEY_RIGHT = 132, KEY_DOWN = 133, KEY_HOME = 134, KEY_END = 135,
	KEY_PGUP = 136, KEY_PGDN = 137, KEY_DEL = 139, KEY_ESC = 140
};

/* ---- files (fs.c) */
enum { FREE, FILE, DIR, PROGRAM };
enum { NNODE = 40, NAME = 12, BLOCK = 32, NBLOCK = 112, NONE = 255 };
enum { ROOT, BIN, DEV, DEV_NULL };	/* the first nodes */

struct node {
	int type, parent;		/* parent: number of the directory */
	int size, first;		/* first block */
	char name[NAME];
};
extern struct node nodes[NNODE];
/* The programs take no nodes: number NNODE + i in /bin is programs[i]. So use these
 * for a number that may be one; numbers run from 1 to fs_end - 1. */
extern int fs_end;
int fs_type(int node);			/* also of -1: FREE */
const char *fs_name(int node);
int fs_in(int node, int dir);		/* does it exist, in this directory? */

enum { ON_TTY, ON_FILE, ON_PIPE, ON_NULL };
struct file {
	int kind;
	int node;			/* or number of the pipe */
	int pos, block;		/* of the next character to read */
};

void fs_init(void);
int fs_find(const char *path);		/* node, or -1 */
int fs_make(const char *path, int type);	/* finds it if it exists; -1: cannot */
int fs_open(struct file *f, const char *path, int mode);	/* 'r', 'w' or 'a' */
void fs_truncate(int node);
int fs_temporary(void);			/* a file without a name, or -1 */
int fs_remove(int node);		/* 0, or -1 for a program or a directory in use */
void fs_path(int node, char *path);	/* the full name; PATH_MAX characters */
int fs_append(int node, int c);		/* 0, or -1 if the disk is full */
int fs_free(void);
int fs_getc(struct file *f);		/* the next character, or -1 */
enum { PATH_MAX = 64 };

/* ---- processes (proc.c) */
enum { NPROC = 6, NARG = 20, LINE = 96, ARGS = 128, STACK = 640, NPIPE = 4, PIPE = 32 };
enum { UNUSED, RUNNING, WAITING, DONE };

struct proc {
	struct hack_context context;
	unsigned *stack;
	int state, pid, parent;
	int foreground, killed, status, cwd;
	int temporary;			/* a file to remove at the end, or 0 */
	unsigned turns;			/* how often it has run */
	struct file in, out;
	int (*main)(int argc, char **argv);
	int argc;
	char *argv[NARG + 1];		/* those that are missing are "" */
	char text[ARGS];		/* of the arguments, and a zero */
};
extern struct proc procs[NPROC];
extern struct proc *self;

/* foreground: Esc stops it. A process that is not BACKGROUND must be waited for. */
enum { BACKGROUND, FOREGROUND, WAITED };

struct pipe {
	int readers, writers;
	int from, to;			/* to - from characters are in it */
	char data[PIPE];
};
extern struct pipe pipes[NPIPE];

void proc_init(void);
/* The arguments are copied. Takes over the files. Returns NULL if there is no room. */
struct proc *spawn(int (*main)(int, char **), int argc, char **argv,
		   const struct file *in, const struct file *out, int foreground);
int wait_for(struct proc *p);		/* returns its status */
void yield(void);
void leave(int status);
int pipe_open(void);			/* number, or -1 */
void file_close(struct file *f, int writing);
void sleep_ms(unsigned ms);		/* for a clock of 10 MHz */

/* ---- input and output of the running process (io.c) */
int get(void);				/* a character, or -1 at the end */
int get_line(char *line);		/* LINE characters; 0 at the end */
void put(int c);
void puts_(const char *s);
void print(const char *fmt, ...);	/* %d %u %s %c; width as in %5d %-8s */
void vprint(void (*to)(int c), const char *fmt, va_list ap);
void warn(const char *fmt, ...);	/* to the screen, after the program's name */
void look(void);			/* for Esc, but leave the key to others */
int key_wait(void);			/* the next key that is pressed */
int key_poll(void);			/* the same, or 0 */
int read_line(char *line, int size, int history);	/* edited; length, -1 at the end */
void plot(int x, int y, int on);
int atoi_(const char *s);
int same(const char *a, const char *b);
int contains(const char *line, const char *part);
void clear_row(void);			/* from the cursor on */
unsigned random_(void);
extern unsigned random_seed;

/* ---- shell and programs */
struct program {
	const char *name;		/* and after its zero, the help */
	int (*main)(int argc, char **argv);
};
extern struct program programs[];
int shell_main(int argc, char **argv);
int run_line(char *line, int depth);
int program_find(const char *name);	/* its number, or -1 */
/* The shell marks characters that have a meaning and are not in quotes. */
enum { MARK = 256 };
int match(const char *pattern, const char *name);	/* with * and ?, marked or not */
extern char work[];			/* for the one program that edits or interprets */
extern int work_owner;			/* pid, or 0 */
enum { WORK = 1600 };
int work_claim(void);			/* 0, or -1 with a message */

#endif
