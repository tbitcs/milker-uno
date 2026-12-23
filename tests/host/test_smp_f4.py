#!/usr/bin/env python3
"""TC-AUTH-09: SMP f4 confirm vectors and the vendored-stack patch.

Diagnosis (spec 005 amendment, BUILD10-GATE-2026-12-22.md): the
pinned ArduinoBLE 2.1.1 f4 *formula* is spec-correct, but HCIClass
kept _cmdResponse as a pointer into the shared _recvBuffer.
sendCommand() returns after a poll() drain that has already read
the next inbound packet into that buffer, so leEncrypt() copied
its "ciphertext" out of the overwriting packet. During the f4
CMAC (six sequential LE Encrypt round trips over the UNO R4 WiFi
modem transport) a central's concurrent GATT discovery traffic
corrupted whichever AES block was read at that moment, and BlueZ
rejected every pairing with Pairing Failed 0x04.

This test proves the pair of statements the diagnosis rests on,
over two real bench captures (btmon3/btmon4, 2026-12-22; values
are the public keys and revealed randoms of pairings that never
completed -- no bond, no LTK, no key material exists for them):

  * the spec computation (Linux smp_f4 semantics) over each
    captured exchange produces the spec-correct confirm, and the
    patched model (every leEncrypt read returns the true AES
    result, i.e. the _cmdResponse snapshot) produces the same;
  * the stock model (same computation, but the leEncrypt result
    read is overwritten by the next inbound packet's bytes at
    _recvBuffer[7..23), exactly as upstream 2.1.1 behaves)
    reproduces the device's transmitted (wrong) confirm byte for
    byte, including the surviving tail bytes.

It also pins the vendored source: the snapshot code must be
present in firmware/libraries/ArduinoBLE, the upstream pointer
assignment must be gone, and the blob OIDs release.py pins must
equal the vendored files' actual Git blob OIDs.
"""
import hashlib, pathlib, sys
R = pathlib.Path(__file__).resolve().parents[2]
fails = []
def chk(name, cond):
    if not cond: fails.append(name)

# ---- AES-128 / AES-CMAC (validated against RFC 4493 below) ----
def _gmul(a, b):
    r = 0
    while b:
        if b & 1: r ^= a
        a = ((a << 1) ^ (0x1b if a & 0x80 else 0)) & 0xff
        b >>= 1
    return r
_inv = [0] * 256
for _a in range(1, 256):
    for _b in range(1, 256):
        if _gmul(_a, _b) == 1: _inv[_a] = _b; break
SBOX = []
for _i in range(256):
    _x = _inv[_i]
    _s = _x
    for _sh in (1, 2, 3, 4):
        _s ^= ((_x << _sh) | (_x >> (8 - _sh))) & 0xff
    SBOX.append((_s ^ 0x63) & 0xff)
RCON = [0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36]
def aes128(key, block):
    w = list(key)
    for i in range(4, 44):
        t = w[4*(i-1):4*i]
        if i % 4 == 0:
            t = [SBOX[t[1]] ^ RCON[i//4 - 1], SBOX[t[2]], SBOX[t[3]], SBOX[t[0]]]
        w += [w[4*(i-4)+j] ^ t[j] for j in range(4)]
    s = [block[i] ^ w[i] for i in range(16)]
    def sub(s): return [SBOX[b] for b in s]
    def shift(s):
        t = s[:]
        for r in range(4):
            for c in range(4):
                s[r + 4*c] = t[r + 4*((c + r) % 4)]
    def mix(s):
        for c in range(4):
            a = s[4*c:4*c+4]
            s[4*c+0] = _gmul(a[0], 2) ^ _gmul(a[1], 3) ^ a[2] ^ a[3]
            s[4*c+1] = a[0] ^ _gmul(a[1], 2) ^ _gmul(a[2], 3) ^ a[3]
            s[4*c+2] = a[0] ^ a[1] ^ _gmul(a[2], 2) ^ _gmul(a[3], 3)
            s[4*c+3] = _gmul(a[0], 3) ^ a[1] ^ a[2] ^ _gmul(a[3], 2)
    for rnd in range(1, 10):
        s = sub(s); shift(s); mix(s)
        s = [s[i] ^ w[16*rnd + i] for i in range(16)]
    s = sub(s); shift(s)
    return bytes(s[i] ^ w[160 + i] for i in range(16))
def _xor(a, b): return bytes(x ^ y for x, y in zip(a, b))
def _dbl(block):
    out = bytearray(16); carry = 0
    for i in range(15, -1, -1):
        out[i] = ((block[i] << 1) & 0xff) | carry
        carry = (block[i] >> 7) & 1
    if block[0] & 0x80: out[15] ^= 0x87
    return bytes(out)
def cmac_chain(key, msg):
    """AES outputs in order: [subkey L, block1..blockN-1, final]."""
    outs = [aes128(key, bytes(16))]
    K1, K2 = _dbl(outs[0]), _dbl(_dbl(outs[0]))
    n = max(1, (len(msg) + 15) // 16)
    if len(msg) and len(msg) % 16 == 0:
        last = _xor(msg[16*(n-1):16*n], K1)
    else:
        rem = msg[16*(n-1):]
        last = _xor(rem + b'\x80' + bytes(15 - len(rem)), K2)
    X = bytes(16)
    for i in range(n - 1):
        X = aes128(key, _xor(X, msg[16*i:16*i+16])); outs.append(X)
    outs.append(aes128(key, _xor(X, last)))
    return outs
def cmac(key, msg): return cmac_chain(key, msg)[-1]

# RFC 4493 self-check: the crypto below is worthless if this fails.
_K = bytes.fromhex('2b7e151628aed2a6abf7158809cf4f3c')
for _msg, _exp in (('', 'bb1d6929e95937287fa37d129b756746'),
                   ('6bc1bee22e409f96e93d7e117393172a',
                    '070a16b46b4d4144f79bdd9dd04a287c'),
                   ('6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51'
                    '30c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710',
                    '51f0bebf7e3b9d92fc49741779363cfe')):
    chk(f'RFC4493 cmac {len(_msg)//2}B', cmac(_K, bytes.fromhex(_msg)).hex() == _exp)

def rev(b): return b[::-1]
def H(s): return bytes.fromhex(s)

def spec_cb(pkb_x_w, pka_x_w, nb_w, z=0x00):
    """Bluetooth f4 for the responder confirm, Linux smp_f4 semantics:
    m = z || PKa_x || PKb_x in wire order; aes_cmac swaps key, message
    and result between LSB (wire) and MSB (crypto) order."""
    m = bytes([z]) + pka_x_w + pkb_x_w
    return rev(cmac(rev(nb_w), rev(m)))

def stock_cb(pkb_x_w, pka_x_w, nb_w, corruptions):
    """Upstream 2.1.1 model: btct.AES_CMAC over U||V||Z (reversed
    coordinates, key = HCI.Nb = rev(wire Nb), output reversed before
    sending) -- algebraically the spec value -- except that the AES
    result read at each step in `corruptions` (step -> inbound HCI
    packet image) is taken from _recvBuffer[7..23) after that packet
    overwrote the buffer, tail bytes beyond the packet surviving
    from the true event data, and leEncrypt's reversal applied."""
    key, msg = rev(nb_w), rev(pkb_x_w) + rev(pka_x_w) + b'\x00'
    def corrupted_read(pkt, true_block):
        Rr = bytearray(rev(true_block))  # event/HCI byte order
        for i in range(16):
            if 7 + i < len(pkt): Rr[i] = pkt[7 + i]
        return rev(bytes(Rr))            # leEncrypt reversal
    L = aes128(key, bytes(16))
    if 0 in corruptions: L = corrupted_read(corruptions[0], L)
    K1, K2 = _dbl(L), _dbl(_dbl(L))
    n = max(1, (len(msg) + 15) // 16)
    if len(msg) and len(msg) % 16 == 0:
        last = _xor(msg[16*(n-1):16*n], K1)
    else:
        rem = msg[16*(n-1):]
        last = _xor(rem + b'\x80' + bytes(15 - len(rem)), K2)
    X, step = bytes(16), 1
    for i in range(n - 1):
        X = aes128(key, _xor(X, msg[16*i:16*i+16]))
        if step in corruptions: X = corrupted_read(corruptions[step], X)
        step += 1
    X = aes128(key, _xor(X, last))
    if step in corruptions: X = corrupted_read(corruptions[step], X)
    return rev(X)

# ---- Captured exchanges (bench btmon, 2026-12-22) ----
CAPTURES = [
    # btmon4: one ATT request inside the CMAC window; final AES read
    # overwritten by it (9 packet bytes + 7 surviving true bytes).
    dict(name='btmon4',
         pka_x='f7db69b503089d518d52f75e51ff1f5d8627c42d02083b02f39673a1db75bf27',
         pkb_x='ee50149015878d695d7f3f6ba09c921bc96af5cf82154ac5e89af9a79a6608f0',
         nb='885bd6414641a0c9671e8c3093aa6e00',
         cb_spec='d24525a7155ed9f768248d98ab4bb553',
         cb_sent='0400100a00ffff0028248d98ab4bb553',
         corruptions={5: H('02' '0002' '0b00' '0700' '0400' '100a00ffff0028')}),
    # btmon3: two inbound packets inside the window; block-3 read
    # overwritten by the ATT Read By Type request, final read's
    # first byte by a Number-of-Completed-Packets event.
    dict(name='btmon3',
         pka_x='8cbec6309904683228eac14b3befe4fcbcf614490d858cd17a56f898cf5f21ce',
         pkb_x='b787867632c19f35949138bbd55ee26cb3e0c1f999a656a7512e9301b5c245f8',
         nb='501d890a512234a1869f2b3e005370fa',
         cb_spec='a72237d6f165b9cb319fa9cd9fbf69ac',
         cb_sent='00779299eefb23347c000a6cabc497c8',
         corruptions={3: H('02' '0002' '0b00' '0700' '0400' '080100ffff3a2b'),
                      5: H('04' '13' '05' '01' '0002' '0100')}),
]
for c in CAPTURES:
    pka, pkb, nb = H(c['pka_x']), H(c['pkb_x']), H(c['nb'])
    chk(f"{c['name']} spec f4 == expected spec confirm",
        spec_cb(pkb, pka, nb) == H(c['cb_spec']))
    chk(f"{c['name']} patched model (no corrupt reads) == spec confirm",
        stock_cb(pkb, pka, nb, {}) == H(c['cb_spec']))
    chk(f"{c['name']} stock model + _recvBuffer overwrite == sent (wrong) confirm",
        stock_cb(pkb, pka, nb, c['corruptions']) == H(c['cb_sent']))
    chk(f"{c['name']} sent confirm really was wrong",
        H(c['cb_sent']) != H(c['cb_spec']))

# ---- Vendored source pins ----
LIB = R / 'firmware/libraries/ArduinoBLE'
hci_cpp = (LIB / 'src/utility/HCI.cpp').read_text()
hci_h = (LIB / 'src/utility/HCI.h').read_text()
chk('vendored HCI.cpp snapshots into _cmdResponseData',
    'memcpy(_cmdResponseData, &pdata[sizeof(HCIEventHdr) + sizeof(CmdComplete)], _cmdResponseLen);' in hci_cpp
    and '_cmdResponse = _cmdResponseData;' in hci_cpp)
chk('vendored HCI.cpp no longer points _cmdResponse into _recvBuffer',
    '_cmdResponse = &pdata[sizeof(HCIEventHdr) + sizeof(CmdComplete)];' not in hci_cpp)
chk('vendored HCI.h declares the snapshot buffer',
    'uint8_t _cmdResponseData[249];' in hci_h)
chk('patch record present',
    (LIB / 'PATCHES/0001-hci-cmdresponse-snapshot.patch').is_file())
# Patch 0002: the LTK store must fire at pairing completion (the
# encryption-change pairing branch), not only on the peer's
# Identity Address distribution, which BlueZ-class centrals never
# send (build 10 gate: pairing completed, bonds stayed 0).
chk('vendored HCI.cpp stores LTK at pairing completion (patch 0002)',
    '_storeLTK(&peerAddr[1], LTK);' in hci_cpp
    and 'ATT.getPeerAddrWithType(encryptionChange->connectionHandle, peerAddr)' in hci_cpp)
chk('patch 0002 record present',
    (LIB / 'PATCHES/0002-hci-ltk-store-at-pairing-completion.patch').is_file())
rel = (R / 'tools/release.py').read_text()
for name in ('src/utility/HCI.cpp', 'src/utility/HCI.h'):
    data = (LIB / name).read_bytes()
    oid = hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()
    chk(f'release.py blob pin matches vendored {name}', f'"{name}": "{oid}"' in rel)

if fails:
    print('FAIL:', *fails, sep='\n  ')
    sys.exit(1)
print(f'smp f4 vectors: all checks passed ({len(CAPTURES)} captured exchanges, '
      'spec + stock-clobber + patched models, vendored pins)')
