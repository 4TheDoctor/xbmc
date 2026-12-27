"""AES in ECB, CBC and CTR mode with PyCryptodome's interface."""

import os
import struct

MODE_ECB = 1
MODE_CBC = 2
MODE_CTR = 6

block_size = 16
key_size = (16, 24, 32)


def _tables():
    exp, log = [0] * 512, [0] * 256
    value = 1
    for i in range(255):
        exp[i] = exp[i + 255] = value
        log[value] = i
        value ^= (value << 1) ^ (0x11B if value & 0x80 else 0)
        value &= 0xFF

    def mul(a, b):
        return exp[log[a] + log[b]] if a and b else 0

    sbox, inverse = [0] * 256, [0] * 256
    for i in range(256):
        x = exp[255 - log[i]] if i else 0
        s = 0x63
        for shift in range(5):
            s ^= ((x << shift) | (x >> (8 - shift))) & 0xFF
        sbox[i] = s
        inverse[s] = i
    enc, dec = [], []
    for i in range(256):
        s, t = sbox[i], inverse[i]
        enc.append(mul(s, 2) << 24 | s << 16 | s << 8 | mul(s, 3))
        dec.append(mul(t, 14) << 24 | mul(t, 9) << 16 | mul(t, 13) << 8 | mul(t, 11))

    def rotations(table):
        return [[(w >> r | w << (32 - r)) & 0xFFFFFFFF for w in table] for r in (0, 8, 16, 24)]

    return sbox, inverse, rotations(enc), rotations(dec)


_SBOX, _INVERSE, _ENC, _DEC = _tables()


def _expand(key):
    words = list(struct.unpack(">%dI" % (len(key) // 4), key))
    count = len(words)
    rcon = 1
    s = _SBOX
    for i in range(count, 4 * (count + 7)):
        w = words[-1]
        if i % count == 0:
            w = (w << 8 | w >> 24) & 0xFFFFFFFF
        if i % count == 0 or (count > 6 and i % count == 4):
            w = s[w >> 24] << 24 | s[w >> 16 & 255] << 16 | s[w >> 8 & 255] << 8 | s[w & 255]
        if i % count == 0:
            w ^= rcon << 24
            rcon = (rcon << 1) ^ (0x11B if rcon & 0x80 else 0)
        words.append(words[i - count] ^ w)
    return [tuple(words[i:i + 4]) for i in range(0, len(words), 4)]


def _invert(rounds):
    s = _SBOX
    d0, d1, d2, d3 = _DEC
    middle = [tuple(d0[s[w >> 24]] ^ d1[s[w >> 16 & 255]] ^ d2[s[w >> 8 & 255]] ^ d3[s[w & 255]]
                    for w in words) for words in rounds[1:-1]]
    return [rounds[-1]] + middle[::-1] + [rounds[0]]


def _crypt(rounds, tables, box, step, block):
    """One block as four words; step is 1 to encrypt and 3 to decrypt."""
    t0, t1, t2, t3 = tables
    state = [w ^ k for w, k in zip(block, rounds[0])]
    for keys in rounds[1:-1]:
        state = [t0[state[i] >> 24] ^ t1[state[(i + step) & 3] >> 16 & 255] ^
                 t2[state[(i + 2) & 3] >> 8 & 255] ^ t3[state[(i - step) & 3] & 255] ^ keys[i]
                 for i in (0, 1, 2, 3)]
    keys = rounds[-1]
    return [(box[state[i] >> 24] << 24 | box[state[(i + step) & 3] >> 16 & 255] << 16 |
             box[state[(i + 2) & 3] >> 8 & 255] << 8 | box[state[(i - step) & 3] & 255]) ^ keys[i]
            for i in (0, 1, 2, 3)]


class _Cipher:
    block_size = 16

    def __init__(self, key, mode, iv, counter):
        self.mode = mode
        self._enc = _expand(key)
        self._dec = None
        self._last = struct.unpack(">4I", iv) if iv is not None else None
        self._counter = counter
        self._stream = b""
        if iv is not None:
            self.iv = self.IV = iv

    def _check(self, data):
        data = bytes(data)
        if self.mode != MODE_CTR and len(data) % 16:
            raise ValueError("Data must be aligned to block boundary in %s mode" %
                             ("CBC" if self.mode == MODE_CBC else "ECB"))
        return data

    def _ctr(self, data):
        prefix, value, size = self._counter
        blocks = []
        for _ in range((max(0, len(data) - len(self._stream)) + 15) // 16):
            block = struct.unpack(">4I", prefix + value.to_bytes(size, "big"))
            blocks.append(struct.pack(">4I", *_crypt(self._enc, _ENC, _SBOX, 1, block)))
            value = (value + 1) % (1 << 8 * size)
        stream = self._stream + b"".join(blocks)
        self._counter = (prefix, value, size)
        self._stream = stream[len(data):]
        return bytes(a ^ b for a, b in zip(data, stream))

    def encrypt(self, plaintext):
        data = self._check(plaintext)
        if self.mode == MODE_CTR:
            return self._ctr(data)
        out = []
        for block in struct.iter_unpack(">4I", data):
            if self.mode == MODE_CBC:
                block = [a ^ b for a, b in zip(block, self._last)]
            block = _crypt(self._enc, _ENC, _SBOX, 1, block)
            self._last = block
            out.append(struct.pack(">4I", *block))
        return b"".join(out)

    def decrypt(self, ciphertext):
        data = self._check(ciphertext)
        if self.mode == MODE_CTR:
            return self._ctr(data)
        if self._dec is None:
            self._dec = _invert(self._enc)
        out = []
        for block in struct.iter_unpack(">4I", data):
            plain = _crypt(self._dec, _DEC, _INVERSE, 3, block)
            if self.mode == MODE_CBC:
                plain = [a ^ b for a, b in zip(plain, self._last)]
                self._last = block
            out.append(struct.pack(">4I", *plain))
        return b"".join(out)


def new(key, mode, *args, **kwargs):
    key = bytes(key)
    if len(key) not in key_size:
        raise ValueError("Incorrect AES key length (%d bytes)" % len(key))
    iv = counter = None
    if mode == MODE_CBC:
        iv = args[0] if args else kwargs.pop("iv", kwargs.pop("IV", None))
        iv = os.urandom(16) if iv is None else bytes(iv)
        if len(iv) != 16:
            raise ValueError("Incorrect IV length (it must be 16 bytes long)")
    elif mode == MODE_CTR:
        if kwargs.get("counter") is not None:
            raise NotImplementedError("counter objects are not supported; use nonce/initial_value")
        nonce = kwargs.pop("nonce", None)
        nonce = os.urandom(8) if nonce is None else bytes(nonce)
        if len(nonce) > 15:
            raise ValueError("Nonce is too long")
        value = kwargs.pop("initial_value", 0)
        if not isinstance(value, int):
            value = int.from_bytes(bytes(value), "big")
        counter = (nonce, value, 16 - len(nonce))
    elif mode != MODE_ECB:
        raise NotImplementedError("AES mode %r is not supported" % (mode,))
    return _Cipher(key, mode, iv, counter)
