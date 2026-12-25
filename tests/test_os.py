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
    "and, or, status of a pipeline": (
        ["clear; true && echo a || echo b; false && echo c || echo d\n", "seq 99 | head -n 1 && echo ok; false; echo $?\n"],
        "a\nd\n/home$ seq 99 | head -n 1 && echo ok; false; echo $?\n1\nok\n1"),
    "patterns": (
        ["clear; echo *.bas r*e '*' /bin/tr* no*x ?\n", "mkdir q; cp *.bas q; ls q/* | wc -l; mv q/s* q/g* /tmp; ls q /tmp\n"],
        "guess.bas sine.bas readme * /bin/tr /bin/true no*x ?\n"
        "/home$ mkdir q; cp *.bas q; ls q/* | wc -l; mv q/s* q/g* /tmp; l\ns q /tmp\n2\nguess.bas   sine.bas"),
    "too many arguments remove nothing": (
        ["touch a1 a2 a3 a4 a5 a6 a7 a8 a9 b1 b2 b3 b4 b5 b6 b7 b8\n", "clear; rm * *; ls | wc -l\n"],
        "sh: rm: too many arguments\n21"),
    "test": (
        ["clear; test -f readme && test -d /tmp && test ! -e x && echo 1\n", "test 3 -lt 10 && test 3 -le 3 && test 4 -ne 3 && echo 2\n",
         "test a = b || test 3 -gt 3 || test -z a || echo 3\n"],
        "1\n/home$ test 3 -lt 10 && test 3 -le 3 && test 4 -ne 3 && echo 2\n2\n"
        "/home$ test a = b || test 3 -gt 3 || test -z a || echo 3\n3"),
    "tr and tee": (
        ["clear; echo hello | tr a-y b-z | tee t; cat t; echo x | tee -a t | cat t -\n", "echo aabbc | tr -s a-c; echo hello | tr -d l\n",
         "echo 'a|b' | tr '|' '\\n'\n"],
        "ifmmp\nifmmp\nifmmp\nx\ncat: cannot open -\n/home$ echo aabbc | tr -s a-c; echo hello | tr -d l\nabc\nheo\n"
        "/home$ echo 'a|b' | tr '|' '\\n'\na\nb"),
    "find and xargs": (
        ["clear; mkdir d; touch d/a d/b; find . -name '?' -type f\n", "find d -type f | xargs rm; ls d; seq 5 | xargs -n 2 echo n\n",
         "seq 60 | xargs echo | wc; find / -type d | xargs\n"],
        "./d/a\n./d/b\n/home$ find d -type f | xargs rm; ls d; seq 5 | xargs -n 2 echo\nn\nn 1 2\nn 3 4\nn 5\n"
        "/home$ seq 60 | xargs echo | wc; find / -type d | xargs\n    4    60   171\n"
        "xargs: [-n N] PROGRAM [ARGUMENT...]"),
    "bc": (
        ["bc\n", "1/3;0.1+0.2;-2^2;a=7;a%4*(1+2)\n", "2^100;1/2^20;10^15;5-5.0001\n", "1/0\n", "1+\n", "9^9999\n", "quit\n"],
        "/home$ bc\n1/3;0.1+0.2;-2^2;a=7;a%4*(1+2)\n0.3333333333333333\n0.3\n4\n9\n2^100;1/2^20;10^15;5-5.0001\n"
        "1.267650600228229e30\n9.5367431640625e-7\n1000000000000000\n-0.0001\n1/0\nbc: division by zero\n"
        "1+\nbc: syntax error\n9^9999\nbc: too large\nquit"),
    "broken pipelines end": (
        ["clear; ls |\n", "cat readme | wc > /no/x\n", "seq 99 | nothing; echo ok\n"],
        "sh: ls: something is missing\n/home$ cat readme | wc > /no/x\nsh: /no/x: cannot open\n"
        "/home$ seq 99 | nothing; echo ok\nsh: nothing: not found\nok"),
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

    def test_editor_numbers_and_wraps(self):
        long = "abcdefghij" * 7                 # a row holds 59
        shown = screens("edit note\n", long + "\nend", "<up><up>X", "\b", "<f2><f10>", "wc note\n")
        # ~ is the cursor
        self.assertEqual(shown[2][:4], ["  1 " + long[:59], "    " + long[59:], "  2 end~", ""])
        self.assertEqual(shown[3][:4], ["  1 abcX~" + long[4:58], "    " + long[58:], "  2 end", ""])
        self.assertEqual(shown[4][:4], ["  1 abc~" + long[4:59], "    " + long[59:], "  2 end", ""])
        self.assertIn("    1     2    74", shown[-1])      # the file has no other newline

    def test_less(self):
        shown = screens("seq 200 | less\n", " ", "b", "/77\n", "G", ("q", 0), "clear; free; ps\n")
        self.assertEqual([s[0] for s in shown[1:6]], ["1", "31", "1", "77", "170"])
        self.assertEqual(shown[5][30], "200")
        self.assertIn("(end)", shown[5][31])
        text = "\n".join(shown[-1])
        self.assertIn("2912 free, 30 files", text)      # what it kept is gone
        self.assertRegex(text, r"PID .*\n +1 .* sh\n *\d+ +1 +\d+ +ps\n")

    def test_escape_leaves_nothing_behind(self):
        steps = []
        for line in ("echo 100 | xargs sleep\n", "seq 9999 | less\n", "sleep 100\n") * 3:
            steps += [(line, 3000000), ("<esc>", 3000000)]
        text = "\n".join(screens(*steps, "clear; free; ps\n")[-1])
        self.assertIn("2912 free, 30 files", text)
        self.assertRegex(text, r"PID .*\n +1 .* sh\n *\d+ +1 +\d+ +ps\n")

    def test_processes_are_cleaned_up(self):
        """More pipelines than there are process slots, blocks or nodes."""
        shown = screens(*["seq 30 | cat | sort | wc -l; echo x > /tmp/f; rm /tmp/f\n"] * 25, "clear; free; ps\n")
        text = "\n".join(shown[-1])
        self.assertIn("2912 free", text)
        self.assertRegex(text, r"PID .*\n +1 .* sh\n *\d+ +1 +\d+ +ps\n")

    def test_hex_image(self):
        """The .hex file is the same machine."""
        shown = screen.session(work, ROOT / "hackos.hex", [BOOT, "clear; pwd\n"])
        self.assertEqual(shown[-1][0], "/home")


if __name__ == "__main__":
    unittest.main()
