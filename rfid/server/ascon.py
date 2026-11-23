"""Pure-Python ASCON-128 AEAD (original v1.2 spec, same as the Arduino 'Crypto' library's Ascon128)."""
import hmac

M = 0xFFFFFFFFFFFFFFFF
RATE = 8


def _rotr(x, n):
    return ((x >> n) | (x << (64 - n))) & M


def _perm(S, rounds):
    for r in range(12 - rounds, 12):
        S[2] ^= (0xF0 - r * 0x10 + r)
        S[0] ^= S[4]; S[4] ^= S[3]; S[2] ^= S[1]
        T = [((S[i] ^ M) & S[(i + 1) % 5]) for i in range(5)]
        for i in range(5):
            S[i] ^= T[(i + 1) % 5]
        S[1] ^= S[0]; S[0] ^= S[4]; S[3] ^= S[2]; S[2] ^= M
        S[0] ^= _rotr(S[0], 19) ^ _rotr(S[0], 28)
        S[1] ^= _rotr(S[1], 61) ^ _rotr(S[1], 39)
        S[2] ^= _rotr(S[2], 1) ^ _rotr(S[2], 6)
        S[3] ^= _rotr(S[3], 10) ^ _rotr(S[3], 17)
        S[4] ^= _rotr(S[4], 7) ^ _rotr(S[4], 41)


def _i(b):
    return int.from_bytes(b, "big")


def _b(x, n=8):
    return x.to_bytes(n, "big")


def _init(key, nonce, ad):
    S = [0x80400C0600000000, _i(key[:8]), _i(key[8:]), _i(nonce[:8]), _i(nonce[8:])]
    _perm(S, 12)
    S[3] ^= _i(key[:8]); S[4] ^= _i(key[8:])
    if ad:
        padded = ad + b"\x80" + b"\x00" * (RATE - (len(ad) % RATE) - 1)
        for i in range(0, len(padded), RATE):
            S[0] ^= _i(padded[i:i + RATE])
            _perm(S, 6)
    S[4] ^= 1
    return S


def _final(S, key):
    S[1] ^= _i(key[:8]); S[2] ^= _i(key[8:])
    _perm(S, 12)
    S[3] ^= _i(key[:8]); S[4] ^= _i(key[8:])
    return _b(S[3]) + _b(S[4])


def encrypt(key, nonce, ad, pt):
    """Returns ciphertext || 16-byte tag."""
    assert len(key) == 16 and len(nonce) == 16
    S = _init(key, nonce, ad)
    out = b""
    full = len(pt) - (len(pt) % RATE)
    for i in range(0, full, RATE):
        S[0] ^= _i(pt[i:i + RATE])
        out += _b(S[0])
        _perm(S, 6)
    last = pt[full:]
    S[0] ^= _i(last + b"\x80" + b"\x00" * (RATE - len(last) - 1))
    out += _b(S[0])[:len(last)]
    return out + _final(S, key)


def decrypt(key, nonce, ad, blob):
    """Returns plaintext, or None if the tag is invalid."""
    if len(key) != 16 or len(nonce) != 16 or len(blob) < 16:
        return None
    ct, tag = blob[:-16], blob[-16:]
    S = _init(key, nonce, ad)
    pt = b""
    full = len(ct) - (len(ct) % RATE)
    for i in range(0, full, RATE):
        c = _i(ct[i:i + RATE])
        pt += _b(S[0] ^ c)
        S[0] = c
        _perm(S, 6)
    last = ct[full:]
    ks = _b(S[0])[:len(last)]
    p_last = bytes(a ^ b for a, b in zip(last, ks))
    pt += p_last
    S[0] ^= _i(p_last + b"\x80" + b"\x00" * (RATE - len(p_last) - 1))
    if not hmac.compare_digest(_final(S, key), tag):
        return None
    return pt
