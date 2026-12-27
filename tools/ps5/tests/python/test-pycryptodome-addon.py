#!/usr/bin/env python3
"""The bundled script.module.pycryptodome decrypts with PyCryptodome's API."""

import pathlib
import sys
import unittest
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parents[4]
ADDON = ROOT / "addons/script.module.pycryptodome"
sys.dont_write_bytecode = True
sys.path.insert(0, str(ADDON / "lib"))

from Cryptodome.Cipher import AES
from Cryptodome.Util.Padding import pad, unpad

# NIST SP 800-38A: the first two blocks of F.1, F.2 and F.5
PLAIN = bytes.fromhex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51")
IV = bytes(range(16))
COUNTER = bytes(range(0xF0, 0x100))
KEY128 = bytes.fromhex("2b7e151628aed2a6abf7158809cf4f3c")
KEY192 = bytes.fromhex("8e73b0f7da0e6452c810f32b809079e562f8ead2522c6b7b")
KEY256 = bytes.fromhex("603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4")


class PycryptodomeAddonTests(unittest.TestCase):
    def test_nist_vectors(self):
        for mode, key, options, cipher in (
                (AES.MODE_ECB, KEY128, {},
                 "3ad77bb40d7a3660a89ecaf32466ef97f5d3d58503b9699de785895a96fdbaaf"),
                (AES.MODE_ECB, KEY192, {},
                 "bd334f1d6e45f25ff712a214571fa5cc974104846d0ad3ad7734ecb3ecee4eef"),
                (AES.MODE_CBC, KEY128, {"iv": IV},
                 "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2"),
                (AES.MODE_CBC, KEY256, {"iv": IV},
                 "f58c4c04d6e5f1ba779eabfb5f7bfbd69cfc4e967edb808d679f777bc6702c7d"),
                (AES.MODE_CTR, KEY128, {"nonce": b"", "initial_value": COUNTER},
                 "874d6191b620e3261bef6864990db6ce9806f66b7970fdff8617187bb9fffdff")):
            with self.subTest(mode=mode, bits=len(key) * 8):
                expected = bytes.fromhex(cipher)
                self.assertEqual(AES.new(key, mode, **options).encrypt(PLAIN), expected)
                self.assertEqual(AES.new(key, mode, **options).decrypt(expected), PLAIN)

    def test_padding(self):
        for size in range(33):
            self.assertEqual(unpad(pad(b"x" * size, 16), 16), b"x" * size)
        for bad in (b"", b"x" * 15, bytes(16)):
            with self.assertRaises(ValueError):
                unpad(bad, 16)

    def test_old_package_name(self):
        from Crypto.Cipher import AES as old
        self.assertIs(old, AES)

    def test_declared_library_exists(self):
        extension = ET.parse(ADDON / "addon.xml").find("extension[@library]")
        self.assertTrue((ADDON / extension.get("library") / "Cryptodome").is_dir())


if __name__ == "__main__":
    unittest.main()
