# HackOS

A small Unix-like system in C for the Hack computer: 32K words of ROM, 16K of RAM.

![HackOS in hackgui: a script with primes and bc, uname, and the programs in /bin](docs/screenshot.png)

Needs the compiler [hackcc](https://github.com/meowFlute/hackcc) and the emulators
[hackemu](https://github.com/meowFlute/hackemu), in `../hackcc` and `../hackemu` or
where `HACKCC` and `HACKEMU` say.

With hackcc's package for Linux, say `make HACKCC=/usr/lib/hackcc`.

    make            # hackos.elf, hackos.hex, hackos.hack and hackos.asm
    make run        # in hackgui
    make test       # types on the keyboard and reads the screen

`hackos.hack` and `hackos.asm` can be loaded in the CPU emulator of the
[nand2tetris web IDE](https://nand2tetris.github.io/web-ide/).

* **Shell:** `|`, `<`, `>`, `>>`, `&`, `;`, `$?`, `&&`, `||`, `*` and `?`, quotes, history (up), completion (Tab),
  scripts (`sh file`). Esc, Ctrl+C or Select on a controller stops a program.
* **Processes:** six, each with its own stack, connected by pipes. They are
  cooperative: they give way when they read, write or sleep.
* **Files:** directories, 3,584 words of blocks, all in RAM and lost at reset.
* **Editor:** `edit file`, full screen, with line numbers; long lines wrap on the screen only.
* **Programs:** basic bc cat cp echo edit false find free grep head help kill less ls
  mandel mkdir mv peek primes ps pwd rm seq sleep snake sort stars tee test touch tr true
  uname wc xargs

It is written for a clock of 10 MHz, hackgui's default.

Limits: the line editor has no cursor movement; `cd`, `sh` and `clear` belong to the shell
and cannot be in a pipe; there is no memory protection; `*` and `?` work only in the last part of a path; a
program gets at most 20 arguments of 127 characters in all; `bc` has 16 digits, whole
powers and no functions; `sort`, `bc`, `edit` and `basic` share one piece of memory, so only
one of them runs at a time. ROM is more than 99% full (`hack-size hackos.elf`).
