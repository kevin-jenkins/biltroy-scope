"""Tests for the macOS installer's postinstall (packaging/macos/scripts/postinstall), which makes
macOS re-read Scope's AU registration after an upgrade. Run: python3 packaging/test_postinstall.py
(as a file, not -m unittest, where a "packaging" module installed from PyPI would be imported
instead of this folder).

The script runs under bash with stubs first on PATH for the macOS commands it calls (stat, who,
ps, id, launchctl, sudo, killall). Each stub logs its arguments. launchctl and sudo then run the rest
of their command line, so a command run as a user shows up behind both; sudo -H sets HOME to that
user's folder under a test home root whose path has a space in it. rm and sh are the real ones,
so a cache folder really goes. Skipped where there is no bash (Git Bash on Windows).

On a real Mac the release workflow installs the package and checks the install log
(.github/workflows/macos.yml).
"""
import os
import shutil
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "macos", "scripts", "postinstall")
CACHE = os.path.join("Library", "Caches", "AudioUnitCache")
REGISTRAR = "/System/Library/Frameworks/AudioToolbox.framework/AudioComponentRegistrar"


def find_bash():
    """Git's bash on Windows (System32's bash.exe is WSL, which can't see these paths)."""
    if os.name == "nt":
        for p in (r"C:\Program Files\Git\bin\bash.exe", r"C:\Program Files (x86)\Git\bin\bash.exe"):
            if os.path.exists(p):
                return p
        return None
    return shutil.which("bash")


BASH = find_bash()


def posix(p):
    """A path bash takes everywhere: forward slashes."""
    return p.replace("\\", "/")


def bash_path(p):
    """A PATH entry: PATH splits on ':', so a drive letter goes Git Bash's way (C:/x -> /c/x)."""
    p = posix(p)
    return "/" + p[0].lower() + p[2:] if len(p) > 1 and p[1] == ":" else p


# Each stub appends one line to $STUB_LOG. id knows the users in $STUB_KNOWN (uid 501 for all).
STUBS = {
    "stat": 'echo "stat $*" >> "$STUB_LOG"; echo "$STUB_CONSOLE"',
    "who": 'echo "who $*" >> "$STUB_LOG"; [ -n "$STUB_WHO" ] && printf "%b\\n" "$STUB_WHO"; true',
    "ps": 'echo "ps $*" >> "$STUB_LOG"; [ -n "$STUB_PS" ] && printf "%b\\n" "$STUB_PS"; true',
    "id": ('echo "id $*" >> "$STUB_LOG"; '
           'for u in $STUB_KNOWN; do [ "$u" = "$2" ] && { echo 501; exit 0; }; done; exit 1'),
    "launchctl": 'echo "launchctl $1 $2" >> "$STUB_LOG"; shift 2; exec "$@"',
    "sudo": ('echo "sudo $1 $2" >> "$STUB_LOG"; user="$2"; shift 2; '
             'if [ "$1" = "-H" ]; then export HOME="$STUB_HOMES/$user"; shift; fi; exec "$@"'),
    "killall": 'echo "killall $*" >> "$STUB_LOG"; [ -z "$STUB_NO_REGISTRAR" ]',
}


@unittest.skipUnless(BASH, "no bash to run the postinstall with")
class PostinstallTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.stubs = os.path.join(self.tmp, "stubs")
        os.mkdir(self.stubs)
        for name, body in STUBS.items():
            self.stub(name, body)
        self.homes = os.path.join(self.tmp, "Users with space")
        self.log = os.path.join(self.tmp, "log")

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def stub(self, name, body):
        path = os.path.join(self.stubs, name)
        with open(path, "w", newline="\n") as f:
            f.write("#!/bin/bash\n" + body + "\n")
        os.chmod(path, 0o755)

    def cache_of(self, user):
        path = os.path.join(self.homes, user, CACHE)
        os.makedirs(path)
        return path

    def run_script(self, console="mixer", known="mixer", ps="", who="", registrar=True):
        env = dict(os.environ, STUB_LOG=posix(self.log), STUB_CONSOLE=console, STUB_KNOWN=known,
                   STUB_HOMES=posix(self.homes), STUB_PS=ps, STUB_WHO=who)
        if not registrar:
            env["STUB_NO_REGISTRAR"] = "1"
        if os.path.exists(self.log):
            os.remove(self.log)
        cmd = f'export PATH="{bash_path(self.stubs)}:$PATH"; exec bash "{posix(SCRIPT)}"'
        r = subprocess.run([BASH, "-c", cmd], env=env, capture_output=True, text=True, timeout=60)
        log = []
        if os.path.exists(self.log):
            with open(self.log) as f:
                log = f.read().splitlines()
        return r, log

    @staticmethod
    def killed_as(log):
        """For each killall: the user sudo ran it as, right after launchctl asuser."""
        return [log[i - 1].split()[2] for i, line in enumerate(log)
                if line.startswith("killall -9 AudioComponentRegistrar") and i >= 2
                and log[i - 2] == "launchctl asuser 501" and log[i - 1].startswith("sudo -u ")]

    def test_script_is_bash_with_lf_endings(self):
        with open(SCRIPT, "rb") as f:
            data = f.read()
        self.assertTrue(data.startswith(b"#!/bin/bash\n"))
        self.assertNotIn(b"\r", data)

    def test_upgrade_refreshes_the_console_user_as_them(self):
        cache = self.cache_of("mixer")
        r, log = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.killed_as(log), ["mixer"])
        self.assertFalse(os.path.exists(cache), "the AU cache should be gone")
        self.assertTrue(os.path.isdir(os.path.dirname(cache)), "only AudioUnitCache may go")
        self.assertIn("AU registration refreshed for mixer", r.stdout)

    def test_home_with_a_space_is_found_through_the_users_own_home(self):
        cache = self.cache_of("mixer")
        self.assertIn(" ", cache)
        r, _ = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(os.path.exists(cache))

    def test_nothing_to_clear_still_exits_0(self):
        r, log = self.run_script(registrar=False)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.killed_as(log), ["mixer"])
        self.assertIn("refreshed for mixer", r.stdout)

    def test_every_logged_in_user_is_refreshed(self):
        # Fast User Switching: producer is logged in behind mixer, with a registrar of their own.
        a, b = self.cache_of("mixer"), self.cache_of("producer")
        ps = f"mixer {REGISTRAR}\\nproducer {REGISTRAR}\\nmixer /Applications/Logic"
        r, log = self.run_script(known="mixer producer", ps=ps)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(self.killed_as(log)), ["mixer", "producer"])
        self.assertFalse(os.path.exists(a) or os.path.exists(b))
        self.assertIn("refreshed for producer", r.stdout)

    def test_a_switched_out_user_with_no_registrar_is_found_by_their_session(self):
        a, b = self.cache_of("mixer"), self.cache_of("producer")
        who = "mixer console Dec 20 01:00\\nproducer console Dec 19 22:10\\nmixer ttys000 Dec 20 01:05"
        r, log = self.run_script(known="mixer producer", who=who)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(self.killed_as(log)), ["mixer", "producer"])
        self.assertFalse(os.path.exists(a) or os.path.exists(b))

    def test_install_from_the_login_window_refreshes_the_logged_in_users(self):
        cache = self.cache_of("producer")
        r, log = self.run_script(console="loginwindow", known="producer", ps=f"producer {REGISTRAR}")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.killed_as(log), ["producer"])
        self.assertFalse(os.path.exists(cache))

    def test_system_accounts_are_left_alone(self):
        ps = f"root {REGISTRAR}\\n_coreaudiod {REGISTRAR}"
        r, log = self.run_script(console="root", known="root _coreaudiod", ps=ps)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.killed_as(log), [])
        self.assertIn("nobody logged in", r.stdout)

    def test_no_console_user_and_nobody_logged_in_touches_nothing(self):
        for console in ("root", "loginwindow", ""):
            with self.subTest(console=console):
                # id knows them, so only the filter keeps them out.
                r, log = self.run_script(console=console, known=console or "x")
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertFalse(any(l.startswith("killall") for l in log), log)
                self.assertIn("nobody logged in", r.stdout)

    def test_unknown_user_is_reported_and_nothing_runs(self):
        cache = self.cache_of("mixer")
        r, log = self.run_script(known="someone-else")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(any(l.startswith("killall") for l in log), log)
        self.assertTrue(os.path.isdir(cache))
        self.assertIn("no user mixer", r.stdout)
        self.assertNotIn("refreshed", r.stdout)

    def test_a_cache_that_stays_is_reported_not_called_refreshed(self):
        cache = self.cache_of("mixer")
        self.stub("rm", "exit 0")   # rm "succeeds" but leaves the cache: the gone-check catches it
        r, _ = self.run_script()
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(os.path.isdir(cache))
        self.assertIn("could not clear the AU cache for mixer", r.stdout)
        self.assertNotIn("refreshed", r.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
