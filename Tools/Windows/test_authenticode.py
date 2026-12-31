"""Exercise the release gate without Azure, Wine, credentials or a signing key."""
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import authenticode as auth

OK = f"""
Message digest algorithm: SHA256
Subject: {auth.SUBJECT}
Text description: PromptKnight
URL description: https://promptknight.fun
Timestamp time: Dec 31 01:00:00 2026 GMT
Hash Algorithm: sha256
Timestamp Server Signature CRL verification: ok
Timestamp Server Signature verification: ok
Signature verification time: Dec 31 01:00:00 2026 GMT
Signature CRL verification: ok
Signature verification: ok
Number of verified signatures: 1
Succeeded
"""


def programs():
    # Minimal synthetic section table and an opaque placeholder certificate.
    data = bytearray(1024)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 60, 128)
    data[128:134] = b"PE\0\0\x64\x86"
    struct.pack_into("<H12xH", data, 134, 1, 240)
    struct.pack_into("<H", data, 152, 0x20b)
    struct.pack_into("<I", data, 260, 16)
    struct.pack_into("<II", data, 408, 512, 512)
    sealed = data + struct.pack("<IHH8x", 16, 0x200, 2)
    struct.pack_into("<I", sealed, 216, 44)
    struct.pack_into("<II", sealed, 296, 1024, 16)
    return bytes(data), bytes(sealed)


class Signing(unittest.TestCase):
    def test_source_identity(self):
        original, signed = programs()
        self.assertEqual(auth.unsigned_bytes(auth.GAME, original), original)
        auth.check_payload(original, signed)
        for offset in (0, 60, 134, 151, 222, 296, 405, 512, 1023, 1024):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                modified = bytearray(signed)
                modified[offset] ^= 1
                auth.check_payload(original, modified)
        for value in (signed+b"\0", signed[:-1], original, b""):
            with self.assertRaises(ValueError):
                auth.check_payload(original, value)

    def test_no_vendor_or_already_signed_inputs(self):
        original, signed = programs()
        with self.assertRaises(ValueError):
            auth.unsigned_bytes("vc_redist.x64.exe", original)
        for name in auth.PROGRAMS:
            with self.assertRaises(ValueError):
                auth.unsigned_bytes(name, signed)
        for source in (b"", b"MZ", b"MZ"+b"\xff"*500):
            with self.assertRaises(ValueError):
                auth.unsigned_bytes(auth.BOOT, source)

    def test_timestamp_publisher_and_revocation(self):
        self.assertEqual(auth.receipt(OK)["publisher"], "Diffui, Inc.")
        for before, after in ((auth.SUBJECT, "CN=Other"), (auth.SUBJECT, auth.SUBJECT + ",STREET=test"),
                              ("Timestamp time", "Missing"), ("Hash Algorithm: sha256", "Hash Algorithm: sha1"),
                              ("Signature verification time: Dec 31", "Signature verification time: Dec 30"),
                              ("verified signatures: 1", "verified signatures: 2"),
                              ("Timestamp Server Signature verification: ok", "unknown"),
                              ("Signature CRL verification: ok", "unavailable"),
                              ("Signature verification: ok", "Signature verification: failed"),
                              ("Succeeded", "Failed")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                auth.receipt(OK.replace(before, after))

    def test_all_programs_checked(self):
        with tempfile.TemporaryDirectory() as scratch:
            folder = Path(scratch)
            names = list(auth.PROGRAMS.values())
            with patch.object(auth, "verify", return_value=auth.receipt(OK)) as verifier:
                for members in (names+sorted(auth.REDISTS),names[:-1],names+["PromptKnight/test.exe"],
                                names+["promptknight/promptknight.EXE"],names+["../x.exe"]):
                    file = folder/"game.zip"
                    with zipfile.ZipFile(file, "w") as bundle:
                        for name in members:
                            bundle.writestr(name, b"sample")
                    if members == names+sorted(auth.REDISTS):
                        self.assertEqual(set(auth.verify_archive(file, folder)), set(auth.PROGRAMS))
                    else:
                        with self.assertRaises(ValueError):
                            auth.verify_archive(file, folder)
            self.assertEqual(verifier.call_count, 3)

    def test_stable_stubs_keep_their_original_timestamps(self):
        original, sealed = programs()
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            self.assertIsNone(auth.latest_signed_release(root))
            for number in ("0.8.5", "0.8.10", "0.8.6"):
                with zipfile.ZipFile(root/f"PromptKnight-{number}-Windows-x86_64.zip", "w") as z:
                    for name in (auth.LAUNCHER, auth.BOOT):
                        z.writestr(auth.PROGRAMS[name], sealed)
            previous = auth.latest_signed_release(root)
            self.assertIn("0.8.10", previous.name)
            for name in auth.PROGRAMS:
                (root/name).write_bytes(original)
            def sign(paths, _):
                for path in paths:
                    signed = bytearray(sealed)
                    signed[512] = path.read_bytes()[512]
                    signed[-1] = 1
                    path.write_bytes(signed)
            with patch.object(auth, "sign", side_effect=sign) as signer, patch.object(auth, "verify") as verify:
                auth.sign_release(root, root/"out", root, previous=previous)
                self.assertEqual([p.name for p in signer.call_args[0][0]], [auth.GAME])
                for name in (auth.LAUNCHER, auth.BOOT):
                    self.assertEqual((root/"out"/name).read_bytes(), sealed)
                updated = bytearray(original)
                updated[512] ^= 1
                (root/auth.BOOT).write_bytes(updated)
                auth.sign_release(root, root/"new", root, previous=previous)
                self.assertEqual([p.name for p in signer.call_args[0][0]], [auth.BOOT, auth.GAME])
                self.assertEqual((root/"new"/auth.BOOT).read_bytes()[512], updated[512])
                verify.side_effect = ValueError("untrusted publisher")
                with self.assertRaisesRegex(ValueError, "untrusted"):
                    auth.sign_release(root, root/"bad", root, previous=previous)
                self.assertEqual(signer.call_count, 2)
                self.assertFalse(list((root/"bad").iterdir()))
            with zipfile.ZipFile(previous, "a") as z:
                z.writestr(auth.PROGRAMS[auth.BOOT].upper(), sealed)
            with self.assertRaisesRegex(ValueError, "ambiguous"):auth.released_launchers(previous)

    def test_failed_signing_cannot_replace_sources(self):
        original, _ = programs()
        with tempfile.TemporaryDirectory() as scratch, patch.object(auth, "sign") as signer:
            source = Path(scratch)
            for name in auth.PROGRAMS:
                (source/name).write_bytes(original)
            target = source/"sealed"
            with self.assertRaises(ValueError):
                auth.sign_release(source, target, source)
            self.assertFalse(list(target.iterdir()))
            for name in auth.PROGRAMS:
                self.assertEqual((source/name).read_bytes(), original)
            (target/auth.GAME).write_bytes(b"existing")
            with self.assertRaises(ValueError):
                auth.sign_release(source, target, source)
            self.assertEqual((target/auth.GAME).read_bytes(), b"existing")
            signer.assert_called_once()


if __name__ == "__main__":
    unittest.main()
