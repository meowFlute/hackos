# HackOS

A small Unix-like system in C for the Hack computer: 32K words of ROM, 16K of RAM.

Needs the compiler [hackcc](https://github.com/meowFlute/hackcc) and the emulators
[hackemu](https://github.com/meowFlute/hackemu), in `../hackcc` and `../hackemu` or
where `HACKCC` and `HACKEMU` say.

    make            # hackos.elf, hackos.hex, hackos.hack and hackos.asm
    make run        # in hackgui
    make test       # types on the keyboard and reads the screen

`hackos.hack` and `hackos.asm` can be loaded in the CPU emulator of the
[nand2tetris web IDE](https://nand2tetris.github.io/web-ide/).

* **Shell:** `|`, `<`, `>`, `>>`, `&`, `;`, `$?`, quotes, history (up), completion (Tab),
  scripts (`sh file`). Esc, Ctrl+C or Select on a controller stops a program.
* **Processes:** six, each with its own stack, connected by pipes. They are
  cooperative: they give way when they read, write or sleep.
* **Files:** directories, 3,584 words of blocks, all in RAM and lost at reset.
* **Programs:** basic cat cp echo edit free grep head help kill ls mandel mkdir mv
  peek primes ps pwd rm seq sleep snake sort stars touch uname wc

It is written for a clock of 10 MHz, hackgui's default.

Limits: the line editor has no cursor movement; `cd`, `sh` and `clear` belong to the shell
and cannot be in a pipe; there is no memory protection; ROM is about 79% full
(`hack-size hackos.elf`).
