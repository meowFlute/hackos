/* proc.c -- processes that take turns, and pipes between them. */
#include "os.h"

struct proc procs[NPROC];
struct proc *self;
struct pipe pipes[NPIPE];
static unsigned stacks[NPROC - 1][STACK];	/* the shell has the rest of RAM */
static int last_pid;

#define CANARY 0x5afeU

void proc_init(void)
{
	int i;

	for (i = 1; i < NPROC; i++)
		procs[i].stack = stacks[i - 1];
	self = &procs[0];
	self->state = RUNNING;
	self->pid = ++last_pid;
	self->argv[0] = self->text;
	memcpy(self->text, "sh", 3);
}

/* Let the others run; returns when it is this one's turn again. */
void yield(void)
{
	struct proc *before, *p;

	before = p = self;
	do {
		if (++p == procs + NPROC)
			p = procs;
	} while (p->state != RUNNING);
	if (p != before) {
		if (before->stack && before->stack[STACK - 1] != CANARY) {
			hack_screen_clear();
			puts_("stack overflow\n");
			for (;;)
				;
		}
		self = p;
		p->turns++;
		hack_switch(&before->context, &p->context);
	}
	if (self->killed)
		leave(130);
}

static void start(void)
{
	leave(self->main(self->argc, self->argv));
}

struct proc *spawn(int (*main)(int, char **), int argc, char **argv,
		   const struct file *in, const struct file *out, int foreground)
{
	struct proc *p;
	int i, room;
	char *to;
	const char *from;

	for (p = procs + 1; p->state != UNUSED; )
		if (++p == procs + NPROC)
			return (struct proc *)0;
	room = ARGS - 1;
	to = p->text;
	for (i = 0; i < argc; i++) {
		p->argv[i] = to;
		for (from = argv[i]; *from && room > 1; room--)
			*to++ = *from++;
		*to++ = 0;
		room--;
	}
	*to = 0;
	for (; i <= NARG; i++)
		p->argv[i] = to;
	p->argc = argc;
	p->main = main;
	p->pid = ++last_pid;
	p->parent = self->pid;
	p->foreground = foreground;
	p->killed = 0;
	p->temporary = 0;
	p->status = 0;
	p->turns = 0;
	p->cwd = self->cwd;
	p->in = *in;
	p->out = *out;
	p->stack[STACK - 1] = CANARY;
	p->stack[0] = (unsigned)start - 1;
	p->context.sp = (unsigned)(p->stack + 1);
	p->state = RUNNING;
	return p;
}

void file_close(struct file *f, int writing)
{
	if (f->kind == ON_PIPE) {
		if (writing)
			pipes[f->node].writers--;
		else
			pipes[f->node].readers--;
	}
	f->kind = ON_NULL;
}

void leave(int status)
{
	static struct hack_context nobody;	/* saved, but never used */
	static struct proc *p;

	if (self == procs) {		/* the shell stays */
		self->killed = 0;
		return;
	}
	file_close(&self->in, 0);
	file_close(&self->out, 1);
	if (work_owner == self->pid)
		work_owner = 0;
	if (self->temporary > 0)
		fs_remove(self->temporary);
	for (p = procs; p < procs + NPROC; p++)
		if (p->parent == self->pid) {	/* nobody will wait for it now */
			p->foreground = BACKGROUND;
			if (p->state == DONE)
				p->state = UNUSED;
		}
	self->status = status;
	self->killed = 0;
	/* somebody waits for it, or not */
	self->state = self->foreground ? DONE : UNUSED;
	p = self;
	while (p->state != RUNNING)
		if (++p == procs + NPROC)
			p = procs;
	self = p;
	hack_switch(&nobody, &p->context);
}

int wait_for(struct proc *p)
{
	while (p->state != DONE)
		yield();
	p->state = UNUSED;
	return p->status;
}

int pipe_open(void)
{
	static int i;

	for (i = 0; i < NPIPE; i++)
		if (!pipes[i].readers && !pipes[i].writers) {
			pipes[i].readers = pipes[i].writers = 1;
			pipes[i].from = pipes[i].to = 0;
			return i;
		}
	return -1;
}

void sleep_ms(unsigned ms)
{
	volatile int i;

	while (ms) {
		for (i = 0; i < 710; i++)	/* 1 ms at 10 MHz with hackcc -Os: 14 cycles each */
			;
		if (!(ms & 15))
			look();
		yield();
		ms--;
	}
}
