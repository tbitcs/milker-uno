#!/usr/bin/env python3
"""Tests for tools/release.py. The signing fixture is an ephemeral P-256
key generated inside a temporary directory outside the repo and deleted
with it; it is not a production key and no key material is committed."""
import base64, hashlib, json, struct, subprocess, sys, tempfile, unittest
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import release as R

IMG = bytes((i * 37 + 11) % 256 for i in range(200))

def args(**kw):
    d = dict(version="1.1.0", build=2, build_id="a1b2c3d4", notes="t",
             signing_key="", unsigned=False, created=1700000000)
    d.update(kw); return SimpleNamespace(**d)

class Manifest(unittest.TestCase):
    def test_layout(self):
        m = R.manifest_bytes(IMG, (1, 1, 0), 2, "a1b2c3d4", 1700000000)
        self.assertEqual(len(m), 80)
        self.assertEqual(m[:4], b"MFM1"); self.assertEqual(m[4], 1); self.assertEqual(m[5], 0)
        self.assertEqual(struct.unpack_from("<H", m, 6)[0], 80)
        self.assertEqual(struct.unpack_from("<I", m, 8)[0], 591466498)
        self.assertEqual(m[12:16], bytes([1, 1, 0, 0]))
        self.assertEqual(struct.unpack_from("<III", m, 16), (2, 200, 1))
        self.assertEqual(m[28:60], hashlib.sha256(IMG).digest())
        self.assertEqual(struct.unpack_from("<I", m, 60)[0], 0)
        self.assertEqual(struct.unpack_from("<I", m, 64)[0], 1700000000)
        self.assertEqual(m[68:76], b"a1b2c3d4"); self.assertEqual(m[76:], b"\0" * 4)

    def test_bounds_and_identity(self):
        for bad in (b"", b"x" * 122881):
            with self.assertRaises(SystemExit): R.manifest_bytes(bad, (1, 1, 0), 2, "", 0)
        self.assertEqual(len(R.manifest_bytes(b"x" * 122880, (1, 1, 0), 2, "", 0)), 80)
        with self.assertRaises(SystemExit): R.parse_version("1.1")
        with self.assertRaises(SystemExit): R.parse_version("256.0.0")
        with self.assertRaises(SystemExit): R.check_build_id("zzzzzzzz")

    def test_der_roundtrip(self):
        raw = bytes(range(64))
        self.assertEqual(R.der_to_raw(R.raw_to_der(raw)), raw)
        raw = b"\xff" * 32 + b"\x00" * 31 + b"\x01"
        self.assertEqual(R.der_to_raw(R.raw_to_der(raw)), raw)

class SigningAndCatalog(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.dir = Path(self.td.name)
        self.key = self.dir / "ephemeral-test-key.pem"
        subprocess.run(["openssl", "ecparam", "-name", "prime256v1", "-genkey",
                        "-noout", "-out", str(self.key)], check=True, capture_output=True)
        der = subprocess.run(["openssl", "ec", "-in", str(self.key), "-pubout",
                              "-outform", "DER"], check=True, capture_output=True).stdout
        self.pub = der[-64:].hex()
        self.bin = self.dir / "in.bin"; self.bin.write_bytes(IMG)

    def tearDown(self): self.td.cleanup()

    def test_signed_catalog_and_verify(self):
        out = self.dir / "dist"
        e = R.package(args(signing_key=str(self.key)), self.bin, out)
        self.assertEqual(list(e), ["version", "build", "buildId", "targetId",
            "protocolVersion", "artifact", "size", "sha256", "manifest",
            "signature", "notes"])
        self.assertEqual(e["artifact"], "milker-uno-1.1.0+2.bin")
        self.assertEqual(e["targetId"], 591466498)
        self.assertEqual(len(base64.b64decode(e["manifest"])), 80)
        self.assertEqual(len(base64.b64decode(e["signature"])), 64)
        self.assertTrue(R.verify_signature(base64.b64decode(e["manifest"]),
                                           base64.b64decode(e["signature"]), self.pub))
        v = SimpleNamespace(catalog=str(out / "catalog.json"), public_key_hex=self.pub)
        self.assertEqual(R.verify(v), 0)
        # Tampered artifact and reused build both refuse.
        (out / e["artifact"]).write_bytes(IMG[:-1] + b"\x00")
        self.assertEqual(R.verify(v), 1)
        with self.assertRaises(SystemExit):
            R.package(args(signing_key=str(self.key)), self.bin, out)

    def test_wrong_key_fails(self):
        m = R.manifest_bytes(IMG, (1, 1, 0), 2, "", 0)
        sig = R.sign_manifest(m, str(self.key))
        self.assertFalse(R.verify_signature(m, bytes([sig[0] ^ 1]) + sig[1:], self.pub))

    def test_unsigned_is_not_a_catalog(self):
        out = self.dir / "u"
        R.package(args(unsigned=True), self.bin, out)
        self.assertFalse((out / "catalog.json").exists())
        self.assertTrue(json.loads((out / "unsigned-release.json").read_text())["unsigned"])
        with self.assertRaises(SystemExit): R.package(args(), self.bin, self.dir / "u2")

    def test_unsigned_precedence_and_no_clobber(self):
        # --unsigned wins over a configured (even bogus) key: no catalog.
        out = self.dir / "up"
        R.package(args(unsigned=True, signing_key="/nonexistent/key.pem"), self.bin, out)
        self.assertFalse((out / "catalog.json").exists())
        before = (out / "milker-uno-1.1.0+2.bin").read_bytes()
        with self.assertRaises(SystemExit):
            R.package(args(unsigned=True), self.bin, out)
        self.assertEqual((out / "milker-uno-1.1.0+2.bin").read_bytes(), before)

    def test_monotonic_and_strict_catalog(self):
        out = self.dir / "mono"
        R.package(args(signing_key=str(self.key), build=5), self.bin, out)
        with self.assertRaises(SystemExit):  # below, not just equal
            R.package(args(signing_key=str(self.key), build=3), self.bin, out)
        self.assertFalse((out / "milker-uno-1.1.0+3.bin").exists())
        cat = out / "catalog.json"; good = cat.read_text()
        v = SimpleNamespace(catalog=str(cat), public_key_hex="")
        self.assertEqual(R.verify(v), 0)  # structural verify, no key
        def broken(mutate):
            d = json.loads(good); mutate(d); cat.write_text(json.dumps(d))
            self.assertEqual(R.verify(v), 1); cat.write_text(good)
        broken(lambda d: d.update(releases=[]))
        broken(lambda d: d["releases"][0].update(manifest="!!not-b64!!"))
        broken(lambda d: d["releases"][0].update(
            manifest=base64.b64encode(b"x" * 10).decode()))
        broken(lambda d: d["releases"][0].update(build="5"))
        broken(lambda d: d["releases"][0].update(build=True))
        cat.write_text(good.replace('"schema": 1', '"schema": 1, "schema": 1', 1))
        self.assertEqual(R.verify(v), 1)  # duplicate key
        cat.write_text(good)

    def test_manifest_ranges(self):
        for kw in (dict(build=0), dict(build=2**32), dict(build=True),
                   dict(created=-1), dict(created=2**32)):
            b = kw.get("build", 2); c = kw.get("created", 0)
            with self.assertRaises(SystemExit):
                R.manifest_bytes(IMG, (1, 1, 0), b, "", c)
        with self.assertRaises(SystemExit):
            R.manifest_bytes(IMG, (1, 1, 0), 2, "zzzz", 0)

    def test_shadow_config_and_driver_oid(self):
        fake = self.dir / "repo"; sketch = fake / "firmware/milker_uno_r4"
        sketch.mkdir(parents=True)
        a = SimpleNamespace(bridge_fs_verified=True, build=2, allow_unpinned=True,
                            version="1.1.0", build_id="", public_key_hex="",
                            vacuum_sensor=False)
        old = R.REPO; R.REPO = fake
        try:
            (sketch / "milker_build_config.h").write_text("")
            with self.assertRaises(SystemExit): R.build(a, self.dir / "b1")
            (sketch / "milker_build_config.h").unlink()
            (sketch / "r_flash_lp_cf.c").write_text("not the driver")
            (sketch / "r_flash_lp_cf.h").write_text("not the driver")
            with self.assertRaises(SystemExit): R.build(a, self.dir / "b2")
        finally:
            R.REPO = old
        self.assertEqual(R.DRIVER_BLOB_OIDS["r_flash_lp_cf.c"],
                         "00b376fc2237c0dffd00b05f2a04264279aabfff")
        self.assertEqual(R.DRIVER_BLOB_OIDS["r_flash_lp_cf.h"],
                         "d7142f6fc2ea696aacde952af19306c7144a7fb4")

    def test_repo_contained_key_refused(self):
        with self.assertRaises(SystemExit):
            R.sign_manifest(b"x" * 80, str(R.REPO / "key.pem"))

class ArtifactRetention(unittest.TestCase):
    """Build 9: the compiled ELF and map are retained beside the
    catalog artifact, named after it, and never clobbered (the
    build 8 production ELF was lost to temp-dir cleanup)."""

    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.dir = Path(self.td.name)
        self.bdir = self.dir / "build"; self.bdir.mkdir()
        (self.bdir / "milker_uno_r4.ino.bin").write_bytes(IMG)
        (self.bdir / "milker_uno_r4.ino.elf").write_bytes(b"ELF!")
        (self.bdir / "milker_uno_r4.ino.map").write_bytes(b"MAP!")
        self.out = self.dir / "catalog"

    def tearDown(self): self.td.cleanup()

    def test_retains_elf_and_map_named_after_artifact(self):
        written = R.retain_build_artifacts(self.bdir, self.out, "1.1.0", 9)
        self.assertEqual((self.out / "milker-uno-1.1.0+9.elf").read_bytes(), b"ELF!")
        self.assertEqual((self.out / "milker-uno-1.1.0+9.map").read_bytes(), b"MAP!")
        self.assertEqual(set(written), {"elf", "map"})

    def test_build_kind_set_includes_bin(self):
        written = R.retain_build_artifacts(self.bdir, self.out, "1.1.0", 9,
                                           kinds=("bin", "elf", "map"))
        self.assertEqual((self.out / "milker-uno-1.1.0+9.bin").read_bytes(), IMG)
        self.assertEqual(set(written), {"bin", "elf", "map"})

    def test_never_clobbers(self):
        R.retain_build_artifacts(self.bdir, self.out, "1.1.0", 9)
        with self.assertRaises(SystemExit):
            R.retain_build_artifacts(self.bdir, self.out, "1.1.0", 9)

    def test_missing_output_is_fatal(self):
        (self.bdir / "milker_uno_r4.ino.elf").unlink()
        with self.assertRaises(SystemExit):
            R.retain_build_artifacts(self.bdir, self.out, "1.1.0", 9)

if __name__ == "__main__":
    unittest.main(verbosity=2)
