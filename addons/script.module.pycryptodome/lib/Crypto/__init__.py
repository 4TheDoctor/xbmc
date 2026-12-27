"""The older package name: Crypto.* is Cryptodome.*."""

import sys

import Cryptodome.Cipher.AES
import Cryptodome.Util.Padding

for _name in ("Cipher", "Cipher.AES", "Util", "Util.Padding"):
    sys.modules[__name__ + "." + _name] = sys.modules["Cryptodome." + _name]
Cipher = Cryptodome.Cipher
Util = Cryptodome.Util
