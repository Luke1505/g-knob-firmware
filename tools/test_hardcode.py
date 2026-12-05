import os
import stat
import subprocess
import sys
import tempfile
import unittest

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "hardcode.py")


def run(answers, tmp, *args):
    out = os.path.join(tmp, "secrets.h")
    touch = os.path.join(tmp, "defaults.h")
    if not os.path.exists(touch):
        open(touch, "w").close()
        os.utime(touch, (1000, 1000))
    env = {**os.environ, "SECRETS_OUT": out, "DEFAULTS_FILE": touch}
    r = subprocess.run([sys.executable, "-B", SCRIPT, *args], input=answers, env=env, capture_output=True,
                       text=True, timeout=30, start_new_session=True)
    return r, out


class HardcodeTest(unittest.TestCase):
    def test_writes_private_header_without_printing_secrets(self):
        with tempfile.TemporaryDirectory() as tmp:
            r, out = run("https://ha.example.test\nfake_ha_token_0123456789\n", tmp)
            self.assertEqual(r.returncode, 0, r.stderr)
            text = open(out).read()
            self.assertIn('#define SECRET_HA_URL "https://ha.example.test"', text)
            self.assertIn('#define SECRET_HA_ENTITIES ""', text)
            self.assertIn('#define SECRET_HA_TOKEN "fake_ha_token_0123456789"', text)
            self.assertEqual(stat.S_IMODE(os.stat(out).st_mode), 0o600)
            for secret in ("fake_ha_token",):
                self.assertNotIn(secret, r.stdout + r.stderr)

    def test_forces_recompile_of_code_that_includes_the_header(self):
        # sonst baut ninja eine vorher nicht vorhandene secrets.h nicht mit ein
        with tempfile.TemporaryDirectory() as tmp:
            r, _ = run("https://ha.example.test\nfake_ha_token_0123456789\n", tmp)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertGreater(os.stat(os.path.join(tmp, "defaults.h")).st_mtime, 1000)

    def test_again_needs_an_existing_header_and_asks_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            r, out = run("", tmp, "--nochmal")
            self.assertNotEqual(r.returncode, 0)
            self.assertFalse(os.path.exists(out))
            run("https://ha.example.test\nfake_ha_token_0123456789\n", tmp)
            before = open(out).read()
            r, _ = run("", tmp, "--nochmal")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(open(out).read(), before)

    def test_build_errors_are_shown_without_secrets(self):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import hardcode
        log = 'ok\nsecrets.h:3: error: #define SECRET_HA_TOKEN "abc123"\nweb.c: error: eyJabc.def\nok'
        out = "\n".join(hardcode.error_lines(log))
        self.assertIn("error", out)
        for secret in ("abc123", "eyJabc"):
            self.assertNotIn(secret, out)

    def test_rejects_characters_that_could_break_the_code(self):
        with tempfile.TemporaryDirectory() as tmp:
            r, out = run('https://ha.example.test\nboese"token_0123456789012345\n', tmp)
            self.assertNotEqual(r.returncode, 0)
            self.assertFalse(os.path.exists(out))
            self.assertNotIn("boese", r.stdout + r.stderr)


if __name__ == "__main__":
    unittest.main()
