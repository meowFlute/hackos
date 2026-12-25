"""HackOS, used the way a person does: type on the keyboard, read the screen."""
import concurrent.futures as cf
import os
import tempfile
import unittest
from pathlib import Path

import screen

ROOT = Path(__file__).resolve().parents[1]
BOOT = ("", 5000000)


def setUpModule():
    global scratch, work, pool
    scratch = tempfile.TemporaryDirectory()
    work = Path(scratch.name)
    screen.build(work)
    pool = cf.ThreadPoolExecutor(min(4, os.cpu_count() or 1))


def tearDownModule():
    pool.shutdown()
    scratch.cleanup()


def screens(*steps, **options):
    return screen.session(work, ROOT / "hackos.elf", [BOOT, *steps], **options)


def run(*lines):
    """What the shell prints for these commands."""
    shown = [line for line in screens("clear\n", *lines)[-1] if line]
    return "\n".join(shown[:-1])        # without the last prompt


CASES = {
    "pipeline": (["seq 12 | grep 1 | wc\n"], "/home$ seq 12 | grep 1 | wc\n    4     4    11"),
    "three processes and a file": (
        ["cat < readme | grep the | sort > /tmp/x; cat /tmp/x\n"],
        "/home$ cat < readme | grep the | sort > /tmp/x; cat /tmp/x\n"
        "      cat readme | grep the | sort\n      stars &   then  ps  and  kill\nEsc or Ctrl+C stops the program."),
    "append, copy, move, remove": (
        ["mkdir /tmp/d; cd /tmp/d; echo one > a; echo two >> a\n", "cp a b; mv a c; ls; cat b c\n",
         "rm b c; cd ..; rm d; ls\n"],
        "/home$ mkdir /tmp/d; cd /tmp/d; echo one > a; echo two >> a\n/tmp/d$ cp a b; mv a c; ls; cat b c\n"
        "b           c\none\ntwo\none\ntwo\n/tmp/d$ rm b c; cd ..; rm d; ls"),
    "errors": (
        ["cat nofile; echo $?\n", "frob\n", "rm /home\n", "cd nowhere\n"],
        "/home$ cat nofile; echo $?\ncat: cannot open nofile\n1\n/home$ frob\nsh: frob: not found\n"
        "/home$ rm /home\nrm: cannot remove /home\n/home$ cd nowhere\nsh: no directory nowhere"),
    "line editing, history, completion": (
        ["echo ac\bbd\n", "echo x\n", "<up><up>\b\be\n", "ech\tre\t\n"],
        "/home$ echo abd\nabd\n/home$ echo x\nx\n/home$ echo ae\nae\n/home$ echo readme\nreadme"),
    "script": (
        ["echo 'echo hi; seq 9 | wc -l' > s; sh s\n"], "/home$ echo 'echo hi; seq 9 | wc -l' > s; sh s\nhi\n9"),
    "basic": (
        ["basic\n", "10 for i=1 to 3\n", "20 gosub 100\n", "30 next i\n", "40 end\n", "100 print i;\" \";i*i*i-7/2:return\n",
         "run\n", "print 1/0\n", "bye\n"],
        "/home$ basic\nBASIC, 1600 characters free. RUN LIST NEW SAVE LOAD BYE\n> 10 for i=1 to 3\n> 20 gosub 100\n"
        "> 30 next i\n> 40 end\n> 100 print i;\" \";i*i*i-7/2:return\n> run\n1 -2\n2 5\n3 24\n> print 1/0\n"
        "division by zero\n> bye"),
}


class HackOSTests(unittest.TestCase):
    maxDiff = None

    def test_shell_sessions(self):
        for (name, (_, want)), got in zip(CASES.items(), pool.map(lambda c: run(*c[0]), CASES.values())):
            with self.subTest(name):
                self.assertEqual(got, want)

    def test_background_jobs(self):
        shown = screens(("stars &\n", 2000000), ("sleep 100 &\n", 2000000), ("ps\n", 2000000),
                        ("kill 2; kill 3\n", 3000000), ("clear; ps\n", 3000000))
        before, after = ("\n".join(s) for s in (shown[-3], shown[-1]))
        self.assertRegex(before, r"\n +2 +1 +\d+ +stars &")
        self.assertRegex(before, r"\n +3 +1 +\d+ +sleep &")
        self.assertNotIn("sleep", after)
        self.assertNotIn("stars", after)

    def test_escape_stops_programs(self):
        for stop in ("<esc>", "\x03"):
            shown = screens(("seq 9999\n", 4000000), (stop, 2000000), "clear; pwd\n")
            self.assertEqual([line for line in shown[-1] if line][0], "/home")

    def test_editor(self):
        shown = screens("edit note\n", "hello\nworld<up><home>big <end>!<down><down>\nlast<f2><f10>", "cat note; wc note\n")
        text = "\n".join(line for line in shown[-1] if line)
        self.assertIn("cat note; wc note\nbig hello!\nworld\nlast    2     4    21\n", text)

    def test_processes_are_cleaned_up(self):
        """More pipelines than there are process slots, blocks or nodes."""
        shown = screens(*["seq 30 | cat | sort | wc -l; echo x > /tmp/f; rm /tmp/f\n"] * 25, "clear; free; ps\n")
        text = "\n".join(shown[-1])
        self.assertIn("2944 free", text)
        self.assertRegex(text, r"PID .*\n +1 .* sh\n *\d+ +1 +\d+ +ps\n")

    def test_hex_image(self):
        """The .hex file is the same machine."""
        shown = screen.session(work, ROOT / "hackos.hex", [BOOT, "clear; pwd\n"])
        self.assertEqual(shown[-1][0], "/home")


if __name__ == "__main__":
    unittest.main()
