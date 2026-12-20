"""Tests for the macOS installer's postinstall (packaging/macos/scripts/postinstall), which makes
macOS re-read Scope's AU registration after an upgrade. Run: python3 packaging/test_postinstall.py
(as a file, not -m unittest, where a "packaging" module installed from PyPI would be imported
instead of this folder).

The script runs under bash with stubs first on PATH for the macOS commands it calls (stat, id,
dscl, launchctl, sudo, killall). Each stub logs its arguments; launchctl and sudo then run the
rest of their command line, so a command run as the user shows up behind both. rm is the real
one, so the cache folder really goes. Skipped where there is no bash (Git Bash on Windows).
"""
import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "macos", "scripts", "postinstall")
USER, UID = "mixer", "501"
AS_USER = f"launchctl asuser {UID}|sudo -u {USER}"


def find_bash():
    """Git's bash on Windows (System32's bash.exe is WSL, which can't see these paths)."""
    if os.name == "nt":
        for p in (r"C:\Program Files\Git\bin\bash.exe", r"C:\Program Files (x86)\Git\bin\bash.exe"):
            if os.path.exists(p):
                return p
        return None
    return shutil.which("bash")


BASH = find_bash()

# Each stub appends "name args" to $STUB_LOG.
STUBS = {
    "stat": 'echo "stat $*" >> "$STUB_LOG"; echo "$STUB_CONSOLE"',
    "id": 'echo "id $*" >> "$STUB_LOG"; [ "$2" = "$STUB_KNOWN" ] && echo ' + UID + ' || exit 1',
    "dscl": 'echo "dscl $*" >> "$STUB_LOG"; echo "NFSHomeDirectory: $STUB_HOME"',
    "launchctl": 'echo "launchctl $1 $2" >> "$STUB_LOG"; shift 2; exec "$@"',
    "sudo": 'echo "sudo $1 $2" >> "$STUB_LOG"; shift 2; exec "$@"',
    "killall": 'echo "killall $*" >> "$STUB_LOG"; [ -z "$STUB_NO_REGISTRAR" ]',
}


@unittest.skipUnless(BASH, "no bash to run the postinstall with")
class PostinstallTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.stubs = os.path.join(self.tmp, "stubs")
        os.mkdir(self.stubs)
        for name, body in STUBS.items():
            path = os.path.join(self.stubs, name)
            with open(path, "w", newline="\n") as f:
                f.write("#!/bin/bash\n" + body + "\n")
            os.chmod(path, 0o755)
        self.home = os.path.join(self.tmp, "home")
        self.cache = os.path.join(self.home, "Library", "Caches", "AudioUnitCache")
        self.log = os.path.join(self.tmp, "log")

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def run_script(self, console=USER, known=USER, registrar=True):
        def posix(p):
            return p.replace("\\", "/")
        env = dict(os.environ, STUB_LOG=posix(self.log), STUB_CONSOLE=console, STUB_KNOWN=known,
                   STUB_HOME=posix(self.home))
        if not registrar:
            env["STUB_NO_REGISTRAR"] = "1"
        # Stubs first, so they shadow the real commands (and Git Bash's own stat and id).
        # PATH splits on ":", so a drive letter goes Git Bash's way (C:/x -> /c/x).
        stubs = posix(self.stubs)
        if len(stubs) > 1 and stubs[1] == ":":
            stubs = "/" + stubs[0].lower() + stubs[2:]
        cmd = f'export PATH="{stubs}:$PATH"; exec bash "{posix(SCRIPT)}"'
        r = subprocess.run([BASH, "-c", cmd], env=env, capture_output=True, text=True, timeout=60)
        log = []
        if os.path.exists(self.log):
            with open(self.log) as f:
                log = f.read().splitlines()
        return r, log

    def as_user_calls(self, log, command):
        """The lines for `command`, each with the two lines before it: launchctl then sudo."""
        return [log[i - 2] + "|" + log[i - 1] for i, line in enumerate(log)
                if line.startswith(command) and i >= 2]

    def test_script_is_executable_bash_with_lf_endings(self):
        with open(SCRIPT, "rb") as f:
            data = f.read()
        self.assertTrue(data.startswith(b"#!/bin/bash\n"))
        self.assertNotIn(b"\r", data)

    def test_upgrade_stops_the_registrar_and_clears_the_cache_as_the_console_user(self):
        os.makedirs(self.cache)
        r, log = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("killall -9 AudioComponentRegistrar", log)
        self.assertEqual(self.as_user_calls(log, "killall"), [AS_USER])
        self.assertFalse(os.path.exists(self.cache), "the AU cache should be gone")
        self.assertIn(f"refreshed for {USER}", r.stdout)

    def test_nothing_to_clear_still_exits_0(self):
        r, log = self.run_script(registrar=False)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("killall -9 AudioComponentRegistrar", log)
        self.assertTrue(os.path.isdir(self.stubs))

    def test_cache_is_left_alone_when_there_is_none(self):
        os.makedirs(os.path.dirname(self.cache))
        r, _ = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(os.path.isdir(os.path.dirname(self.cache)), "only AudioUnitCache may go")

    def test_no_console_user_touches_nothing(self):
        for console in ("root", "loginwindow", ""):
            with self.subTest(console=console):
                os.makedirs(self.cache, exist_ok=True)
                if os.path.exists(self.log):
                    os.remove(self.log)
                # id knows root and loginwindow, so only the skip keeps them out.
                r, log = self.run_script(console=console, known=console)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertFalse(any(l.startswith("killall") for l in log), log)
                self.assertTrue(os.path.isdir(self.cache))

    def test_unknown_user_exits_0_and_runs_nothing_as_root(self):
        os.makedirs(self.cache)
        r, log = self.run_script(known="someone-else")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(any(l.startswith("killall") for l in log), log)
        self.assertTrue(os.path.isdir(self.cache), "nothing may run as root in the user's home")


if __name__ == "__main__":
    unittest.main(verbosity=2)
