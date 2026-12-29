"""Offline checks of the private rehearsal. Never contact the relay."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import plistlib
import unittest
from unittest.mock import Mock, patch

import playtest


class PartyChecks(unittest.TestCase):
    def setUp(self):
        self.rows = [
            dict(slot=slot, partyPins=2, gamePins=2, rank=rank, dropSeconds=7.9,
                 rescue=True, team=dict(players=2, revives=1, returns=1))
            for slot, rank in ((2, 3), (3, 3), (0, 1), (1, 1))
        ]

    def test_peer_uses_selected_release(self):
        with TemporaryDirectory() as tmp:
            values = SimpleNamespace(app=Path(tmp) / "a", peer_app=Path(tmp) / "b")
            for app, version in ((values.app, "0.7.0"), (values.peer_app, "0.7.1")):
                contents = app / "Contents"
                (contents / "MacOS").mkdir(parents=True)
                (contents / "MacOS/PromptsNight").touch()
                (contents / "Info.plist").write_bytes(plistlib.dumps(dict(CFBundleShortVersionString=version)))
            self.assertEqual([playtest.version_of(playtest.build_for(values, i)) for i in range(2)],
                             ["0.7.0", "0.7.1"])
            values.peer_app = None
            self.assertEqual(playtest.build_for(values, 1), values.app)

    def test_later_party_can_host(self):
        playtest.verify_parties(self.rows, 2, True)

    def test_independent_clients_must_agree(self):
        for key, value in (("slot", 1), ("rank", 1), ("partyPins", 4), ("gamePins", 4),
                           ("dropSeconds", 6.4), ("rescue", False)):
            with self.subTest(key=key), self.assertRaises(AssertionError):
                playtest.verify_parties([dict(self.rows[0], **{key: value}), *self.rows[1:]], 2, True)
        self.rows[0]["team"]["returns"] = 0
        with self.assertRaises(AssertionError):
            playtest.verify_parties(self.rows, 2)

    def test_failed_launch_still_signs_out(self):
        with TemporaryDirectory() as tmp:
            opts = SimpleNamespace(port=18000, tag="local", clients=1, party=1, quit_party=False)
            session = Mock()
            fixture = ({"username": "pkqa_fixture", "email": "fixture@example.test"}, session)
            def configure(n, size, accounts):
                accounts.append(fixture)

            def broken_launch(opts, dest, accounts):
                token, _ = playtest.files(dest / "0", "local0")
                token.write_text("a" * 64)
                raise OSError("game failed to start")

            with (patch.multiple(playtest, ROOT=Path(tmp), configure=configure, run_game=broken_launch),
                  patch.object(playtest.requests, "Session") as logout,
                  patch.object(playtest, "request", return_value={"queued": False}) as api):
                with self.assertRaisesRegex(OSError, "failed to start"):
                    playtest.main(opts)
                logout.return_value.__enter__.return_value.post.assert_called_once()
                api.assert_called_with(session, "logout", {})
                session.close.assert_called_once()
                self.assertFalse(list(Path(tmp).rglob("*.session")))


if __name__ == "__main__":
    unittest.main()
