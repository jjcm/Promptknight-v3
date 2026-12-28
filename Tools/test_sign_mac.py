"""Exercise distribution preflight without a real identity or a network request."""
from contextlib import redirect_stdout
from io import StringIO
import subprocess
import unittest
from unittest.mock import patch

import sign_mac as mac


def row(kind, team='A123456789'):
    return f'  1) {"ab"*20} "{kind}: Sample account ({team})"\n'


class Distribution(unittest.TestCase):
    @patch.object(mac, "keychain_status")
    def test_lock_state_is_separate_from_certificate_type(self, status):
        chain = mac.Path("/private/test/signing.keychain-db")
        table = row("Developer ID Application")
        self.assertEqual(len(mac.identities(table=table)), 1)
        with redirect_stdout(StringIO()) as stream:
            status.return_value = "locked"
            self.assertFalse(mac.signing_ready(table, None, chain))
            status.assert_called_once_with(chain)
            self.assertIn("Signing keychain: locked", stream.getvalue())
            self.assertNotIn("Use probe", stream.getvalue())
            self.assertNotIn("Sample account", stream.getvalue())
            self.assertNotIn(str(chain), stream.getvalue())
            status.return_value = "unlocked"
            self.assertTrue(mac.signing_ready(table, None, chain))
            status.return_value = "unknown"
            self.assertFalse(mac.signing_ready(row("Apple Development"), None, chain))
            status.reset_mock()
            self.assertTrue(mac.signing_ready(table, None, None))
            status.assert_not_called()

    def test_store_identity_is_distinct(self):
        table = row('Apple Distribution') + row('Apple Development') + row('Developer ID Installer')
        out = StringIO()
        with redirect_stdout(out):
            self.assertFalse(mac.diagnose(table))
        self.assertIn('Apple Distribution for App Store Connect: 1', out.getvalue())
        self.assertIn('Developer ID Application identities for direct download: 0', out.getvalue())
        self.assertNotIn('Sample account', out.getvalue())
        self.assertNotIn("ab"*20, out.getvalue())

    def test_select_a_team(self):
        table = row('Developer ID Application') + row('Developer ID Application', 'B987654321')
        with redirect_stdout(StringIO()):
            self.assertFalse(mac.diagnose(table))
            self.assertTrue(mac.diagnose(table, 'B987654321'))
            self.assertFalse(mac.diagnose(table, '0000000000'))

    @patch.object(mac, "output")
    def test_dedicated_identity_search(self, read):
        read.return_value = row("Developer ID Application")
        path = mac.Path("/test/Game Signing.keychain-db")
        self.assertEqual(mac.identities(keychain=path), [("ab"*20, "A123456789")])
        read.assert_called_once_with("security", "find-identity", "-v", "-p", "codesigning", str(path))

    @patch.object(mac, "verify")
    @patch.object(mac, "run")
    @patch.object(mac, "libraries")
    def test_each_signature_uses_the_same_keychain(self, libs, run, verify):
        path = mac.Path("/test/Game Signing.keychain-db")
        app = mac.Path("/test/PromptKnight.app")
        libs.return_value = [app/"Contents/Helpers/PromptKnightUpdate",
                             app/"Contents/UE/example.dylib"]
        with redirect_stdout(StringIO()):
            mac.sign_copy(app, ("ab"*20, "A123456789"), keychain=path)
        calls = [cmd.args for cmd in run.call_args_list if "--sign" in cmd.args]
        self.assertEqual([cmd[-1] for cmd in calls], [*libs.return_value, app])
        for cmd in calls:
            self.assertEqual(cmd[cmd.index("--keychain")+1], str(path))
            self.assertIn("--timestamp", cmd)
        verify.assert_called_once_with(app,team="A123456789")

    @patch.object(mac, "verify")
    @patch.object(mac, "run")
    @patch.object(mac, "libraries", return_value=["lib.dylib"])
    def test_candidate_signs_only_staged_copy(self, libs, run, verify):
        app = mac.Path("/test/PromptKnight.app")
        with redirect_stdout(StringIO()):
            mac.sign_copy(app, ("ab"*20, "A123456789"), source=mac.CANDIDATE)
        self.assertEqual(run.call_args_list[0].args[-1], mac.CANDIDATE)
        self.assertEqual(run.call_args_list[1].args, ("ditto", mac.CANDIDATE, app))
        for call in run.call_args_list:
            self.assertNotIn(mac.SOURCE, call.args)
        verify.assert_called_once_with(app, team="A123456789")

    @patch.object(mac.subprocess, "run")
    def test_profile_uses_history_only(self, run):
        run.return_value = subprocess.CompletedProcess([], 0)
        self.assertEqual(mac.profile_status("Sample"), "authenticated")
        self.assertEqual(run.call_args.args[0][:5], ['xcrun','notarytool','history','--keychain-profile','Sample'])
        self.assertEqual(run.call_args.kwargs['stdout'], subprocess.DEVNULL)

    @patch.object(mac.subprocess, "run")
    def test_profile_errors_are_private(self, run):
        run.return_value = subprocess.CompletedProcess([], 1, stderr='No Keychain password item found for Sample')
        self.assertEqual(mac.profile_status("Sample"), "missing from Keychain")
        run.return_value = subprocess.CompletedProcess([], 1, stderr='Invalid password for Sample account')
        self.assertEqual(mac.profile_status("Sample"), "could not authenticate with Apple")
        run.side_effect = subprocess.TimeoutExpired([], 30)
        self.assertEqual(mac.profile_status("Sample"), "timed out")

    @patch.object(mac.os, "umask")
    @patch.object(mac, "notary")
    @patch.object(mac, "sign_copy")
    @patch.object(mac, "identities")
    @patch.object(mac.tempfile, "TemporaryDirectory")
    @patch("sys.argv", ["sign_mac.py", "probe"])
    def test_probe_signs_an_isolated_copy_without_submission(self, temp, signers, sign, notary, umask):
        temp.return_value.__enter__.return_value = "/test/disposable"
        signers.return_value = []
        with self.assertRaisesRegex(RuntimeError, "Developer ID Application"):
            mac.main()
        sign.assert_not_called()
        signers.return_value = [("ab"*20, "A123456789")]
        with redirect_stdout(StringIO()):
            mac.main()
        sign.assert_called_once_with(mac.Path('/test/disposable/PromptKnight.app'), signers.return_value[0], keychain=None, source=mac.SOURCE)
        notary.assert_not_called()


if __name__ == "__main__":
    unittest.main()
