# HackOS — notes for agents

A small Unix-like system in C for the Hack computer of nand2tetris: shell, pipes,
files, processes, editor, BASIC. The README has its features and limits. The owner
prefers C.

Needs [hackcc](https://github.com/meowFlute/hackcc) and
[hackemu](https://github.com/meowFlute/hackemu), built, in `../hackcc` and `../hackemu`, or
where `HACKCC` and `HACKEMU` say. All of them are submodules of nand2tetris_verilog.

```sh
make                                    # hackos.elf, .hex, and .hack and .asm for the web IDE; compiled with -Os
make run                                # in hackgui
make test                               # some seconds; needs gcc and python3
python3 tests/screen.py hackos.elf 'ls\n' 'ps | wc\n'      # type lines, print the screen
../hackcc/binutils/hack-size hackos.elf # ROM and RAM used
../hackemu/emulator/hackdbg hackos.elf  # debug it in C
```

## Files

| | |
|---|---|
| `os.h` | **all interfaces and sizes; read it first** |
| `proc.c` | processes, pipes, `main` stacks, `sleep_ms` |
| `fs.c` | file system in RAM: nodes and chains of blocks |
| `io.c` | reading and writing, keys, line editor, `print` |
| `sh.c` | shell: parsing, jobs, history, completion, start of the system |
| `bin.c` | the small programs, and the table `programs[]` |
| `edit.c`, `basic.c`, `snake.c` | the larger programs |
| `tests/test_os.py` | what a user types and must see; `screen.py` decodes the screen |

## What shapes the design

- The machine has 32K words of ROM and 16K of RAM, runs code only from ROM, and has
  no interrupts. So programs are part of the image and processes are cooperative: a
  program that computes for long must call `yield()`, `get()`, `put()` or `key_poll()`.
- `char`, `int` and pointers are one 16-bit word each. A string takes a word per
  character. Bytes in tables cost as much as ints.
- Each process but the shell has a stack of `STACK` words, with a canary at its end that
  `yield()` checks. Large arrays must be `static`, or use `work` (one program at a time,
  `work_claim()`), as the editor and BASIC do.
- RAM is about 90% used, statically; the rest is the shell's stack. There is no heap.
- `hack_switch()` (in hackcc's runtime) changes stacks; see `hack.h` there.
- `sleep_ms` counts instructions for a clock of 10 MHz. If the compiler or the
  optimization level changes, measure the loop again.
- Division, multiplication and `long` are slow calls. Drawing loops avoid them.

## Adding a program

Write `int NAME_main(int argc, char **argv)`, add it to `programs[]` in `bin.c` (sorted by
name, with its help text) and to the list in the README, and add a case to `CASES` in
`tests/test_os.py`. Check `hack-size` afterwards.

After pushing here, nand2tetris_verilog needs a commit with the new revision.
