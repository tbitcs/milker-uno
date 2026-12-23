#!/usr/bin/env python3
"""MILKER-UNO release tooling (spec 002).

Builds the sketch with pinned tool versions and an injected identity,
exports the raw RA4M1 .bin, generates the 80-byte signed-update manifest,
signs it through an EXTERNAL ECDSA P-256 key, and writes/merges the
EdgeLab catalog JSON. A verify subcommand re-checks a catalog against the
artifacts beside it.

Key discipline: this tool never generates a key, never reads a key from
inside the repo, and never prints key material. The owner holds the
production private key outside the repo and points --signing-key (or
MILKER_OTA_SIGNING_KEY) at it; signing itself is `openssl dgst -sha256`.
Only the 64-byte public key (X||Y hex) may enter a build.

Artifact retention (build 9): the compiled .elf and .map are copied
into the release directory beside the catalog artifact, named after
it (milker-uno-<version>+<build>.elf/.map), and kept permanently.
The build 8 production ELF was lost when the compile temp directory
was cleaned up, which made the build 8 connection fault impossible
to symbolicate; that must never happen again.

Catalog contract (shared with EdgeLab, do not change unilaterally):
  {"schema":1,"device":"milker-uno","releases":[{"version":"1.1.0",
   "build":1,"buildId":"........","targetId":591466498,
   "protocolVersion":1,"artifact":"milker-uno-1.1.0+1.bin","size":123,
   "sha256":"hex","manifest":"base64 80B","signature":"base64 64B",
   "notes":"..."}]}
"""
import argparse, base64, hashlib, json, os, re, shutil, struct, subprocess, sys, tempfile, time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TARGET_ID = 0x23411002  # 591466498
MAX_IMAGE = 122880  # upper-flash staging half; see milker_ota.h
CORE_PIN, LIB_PIN = "1.5.1", "2.1.1"
FQBN = "arduino:renesas_uno:unor4wifi"

def die(msg): sys.exit(f"release.py: {msg}")

def parse_version(v):
    m = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)", v or "")
    if not m or any(int(x) > 255 for x in m.groups()): die(f"bad version {v!r} (want X.Y.Z, each <=255)")
    return tuple(int(x) for x in m.groups())

def check_build_id(s):
    if s and not re.fullmatch(r"[0-9a-fA-F]{8}", s): die("build id must be 8 ASCII hex chars")
    return s or ""

def manifest_bytes(img, version, build, build_id, created):
    if not (1 <= len(img) <= MAX_IMAGE): die(f"image size {len(img)} outside 1..{MAX_IMAGE}")
    if type(build) is not int or not 1 <= build <= 0xffffffff: die("build must be an int in 1..4294967295")
    if type(created) is not int or not 0 <= created <= 0xffffffff: die("created must be an int in 0..4294967295")
    check_build_id(build_id)
    m = bytearray(80)
    m[0:4] = b"MFM1"; m[4] = 1            # schema; m[5] flags = 0
    struct.pack_into("<H", m, 6, 80)
    struct.pack_into("<I", m, 8, TARGET_ID)
    m[12:15] = bytes(version)              # m[15] reserved
    struct.pack_into("<I", m, 16, build)
    struct.pack_into("<I", m, 20, len(img))
    struct.pack_into("<I", m, 24, 1)       # actuator protocol version
    m[28:60] = hashlib.sha256(img).digest()
    # 60..63 minimum bridge version = 0: not enforced in v1, and the
    # firmware refuses nonzero rather than ignoring a requirement.
    struct.pack_into("<I", m, 64, created)
    if build_id: m[68:76] = build_id.encode("ascii")
    return bytes(m)                        # 76..79 reserved

def der_to_raw(der):
    # ECDSA-Sig-Value ::= SEQUENCE { r INTEGER, s INTEGER }
    if len(der) < 8 or der[0] != 0x30: die("openssl returned a non-DER signature")
    i = 2
    if der[1] & 0x80: i = 2 + (der[1] & 0x7F)
    out = b""
    for _ in range(2):
        if der[i] != 0x02: die("bad DER signature integer")
        n = der[i + 1]; v = der[i + 2:i + 2 + n].lstrip(b"\x00")
        if len(v) > 32: die("signature integer wider than P-256")
        out += v.rjust(32, b"\x00"); i += 2 + n
    return out

def raw_to_der(raw):
    def integer(v):
        v = v.lstrip(b"\x00") or b"\x00"
        if v[0] & 0x80: v = b"\x00" + v
        return b"\x02" + bytes([len(v)]) + v
    body = integer(raw[:32]) + integer(raw[32:])
    return b"\x30" + bytes([len(body)]) + body

def sign_manifest(manifest, key_path):
    key = Path(key_path).expanduser().resolve()
    if REPO == key or REPO in key.parents:
        die("signing key is inside the repo; the private key must live outside it")
    if not key.is_file(): die("signing key file not found (path not echoed)")
    with tempfile.TemporaryDirectory() as td:
        mf, sf = Path(td) / "manifest.bin", Path(td) / "sig.der"
        mf.write_bytes(manifest)
        r = subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(key),
                            "-out", str(sf), str(mf)], capture_output=True, text=True)
        if r.returncode: die("openssl signing failed (stderr not echoed: it can carry key paths)")
        return der_to_raw(sf.read_bytes())

def verify_signature(manifest, raw_sig, public_hex):
    if not re.fullmatch(r"[0-9a-fA-F]{128}", public_hex or ""):
        die("public key must be 128 hex chars (64-byte X||Y)")
    # Standard P-256 SubjectPublicKeyInfo prefix + uncompressed point.
    spki = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703420004") \
        + bytes.fromhex(public_hex)
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        (td / "pub.der").write_bytes(spki); (td / "m.bin").write_bytes(manifest)
        (td / "s.der").write_bytes(raw_to_der(raw_sig))
        r = subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(td / "pub.der"),
                            "-keyform", "DER", "-signature", str(td / "s.der"),
                            str(td / "m.bin")], capture_output=True, text=True)
        return r.returncode == 0

def arduino_cli():
    c = os.environ.get("ARDUINO_CLI") or shutil.which("arduino-cli")
    if not c:
        cand = Path.home() / "workspace/tools/arduino-cli/arduino-cli"
        c = str(cand) if cand.is_file() else None
    if not c: die("arduino-cli not found (set ARDUINO_CLI)")
    return c

def check_pins(cli):
    def j(*a):
        r = subprocess.run([cli, *a, "--format", "json"], capture_output=True, text=True)
        if r.returncode: die(f"arduino-cli {' '.join(a)} failed")
        return json.loads(r.stdout or "[]")
    cores = j("core", "list")
    cores = cores.get("platforms", cores) if isinstance(cores, dict) else cores
    got = None
    for c in cores:
        if c.get("id") == "arduino:renesas_uno":
            got = c.get("installed_version") or c.get("installed")
    if got != CORE_PIN: die(f"core arduino:renesas_uno is {got}, pinned {CORE_PIN} (--allow-unpinned to override)")
    libs = j("lib", "list")
    libs = libs.get("installed_libraries", libs) if isinstance(libs, dict) else libs
    got = None
    for l in libs:
        lib = l.get("library", l)
        if lib.get("name") == "ArduinoBLE": got = lib.get("version")
    if got != LIB_PIN: die(f"ArduinoBLE is {got}, pinned {LIB_PIN} (--allow-unpinned to override)")

def check_ram_symbols(out_dir):
    """OTA gate: copy-down and code-flash driver must link into SRAM.
    A flash-resident copy-down would erase itself."""
    elfs = sorted(out_dir.glob("*.elf"))
    if len(elfs) != 1: die(f"expected one .elf for RAM proof, got {[e.name for e in elfs]}")
    nm = shutil.which("arm-none-eabi-nm")
    if not nm:
        cands = sorted((Path.home()/".arduino15/packages/arduino/tools").glob("arm-none-eabi-gcc/*/bin/arm-none-eabi-nm"))
        nm = str(cands[-1]) if cands else None
    if not nm: die("arm-none-eabi-nm not found; cannot prove RAM placement")
    out = subprocess.run([nm, str(elfs[0])], capture_output=True, text=True)
    if out.returncode: die("nm failed on linked ELF")
    syms = {}
    for line in out.stdout.splitlines():
        m = re.match(r"([0-9a-fA-F]+) . (.+)$", line.strip())
        if m: syms[m.group(2)] = int(m.group(1), 16) & ~1
    wanted = [k for k in syms if "otaCopyDownAndReset" in k and "veneer" not in k]
    wanted += [k for k in ("r_flash_lp_cf_erase", "r_flash_lp_cf_write") if k in syms]
    if len(wanted) != 3: die(f"RAM proof symbols missing: {wanted}")
    for k in wanted:
        if not (0x20000000 <= syms[k] < 0x20008000):
            die(f"{k} at {syms[k]:#x}, not in SRAM; refusing OTA build")
        print(f"RAM proof: {k} at {syms[k]:#010x}")

# Reviewed builder-supplied code-flash driver, by Git blob OID (spec 004).
# Checked only when the OTA gate is on; the driver itself is never
# redistributed here (docs/OTA-FLASH-DRIVER.md). A Git blob OID is object
# identification, not authenticated provenance.
DRIVER_BLOB_OIDS = {"r_flash_lp_cf.c": "00b376fc2237c0dffd00b05f2a04264279aabfff",
                    "r_flash_lp_cf.h": "d7142f6fc2ea696aacde952af19306c7144a7fb4"}

# Vendored ArduinoBLE (spec 005 amendment, build 10): the build uses
# the pinned copy under firmware/libraries, never the sketchbook
# install. The tree is upstream LIB_PIN except the reviewable patch
# set in its PATCHES/ folder; the two patched files are pinned here
# by Git blob OID, the same mechanism as the code-flash driver
# above. Checked on every build, not only the OTA gate: pairing is
# product behaviour in every configuration (spec 005 R-6).
VENDORED_BLE_DIR = REPO / "firmware" / "libraries" / "ArduinoBLE"
BLE_PATCH_BLOB_OIDS = {"src/utility/HCI.cpp": "0697f849c1a675792033bfaf0a5056bf6cf6a868",
                       "src/utility/HCI.h": "527d9f2b3df5e9737e73528ccdf5c32afa65cc22"}

def check_vendored_ble():
    lib = VENDORED_BLE_DIR
    if not lib.is_dir(): die(f"vendored ArduinoBLE missing at {lib}")
    props = (lib / "library.properties").read_text() if (lib / "library.properties").is_file() else ""
    if not re.search(rf"^version={re.escape(LIB_PIN)}\s*$", props, re.M):
        die(f"vendored ArduinoBLE is not the pinned {LIB_PIN} (library.properties)")
    for patch in ("0001-hci-cmdresponse-snapshot.patch",
                  "0002-hci-ltk-store-at-pairing-completion.patch"):
        if not (lib / "PATCHES" / patch).is_file():
            die(f"vendored ArduinoBLE patch record missing (PATCHES/{patch})")
    for name, oid in BLE_PATCH_BLOB_OIDS.items():
        path = lib / name
        if not path.is_file() or path.is_symlink():
            die(f"vendored ArduinoBLE {name} missing or a symlink; refusing")
        data = path.read_bytes()
        got = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
        if got != oid:
            die(f"vendored ArduinoBLE {name} differs from the reviewed patched blob; refusing")
    print(f"vendored ArduinoBLE {LIB_PIN} + patches 0001/0002 verified (blob pins)")

def build(args, out_dir):
    sketch = REPO / "firmware/milker_uno_r4"
    if (sketch / "milker_build_config.h").exists():
        die("shadow milker_build_config.h in the sketch directory would "
            "override the injected identity; refusing")
    if type(args.build) is not int or not 1 <= args.build <= 0xffffffff:
        die("build must be an int in 1..4294967295")
    if args.bridge_fs_verified:
        missing = [n for n in DRIVER_BLOB_OIDS if not (sketch/n).is_file()]
        if missing:
            die("OTA gate on but builder-supplied code-flash driver missing "
                f"({', '.join(missing)}); see docs/OTA-FLASH-DRIVER.md")
        for name, oid in DRIVER_BLOB_OIDS.items():
            path = sketch / name
            if path.is_symlink(): die(f"code-flash driver {name} is a symlink; refusing")
            data = path.read_bytes()
            got = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
            if got != oid:
                die(f"code-flash driver {name} differs from the reviewed Git blob; refusing")
    cli = arduino_cli()
    if not args.allow_unpinned: check_pins(cli)
    check_vendored_ble()
    v = parse_version(args.version); bid = check_build_id(args.build_id)
    cfg_dir = out_dir.parent / (out_dir.name + "-config")
    cfg_dir.mkdir(parents=True, exist_ok=True)
    lines = [f"#define MILKER_FW_MAJOR {v[0]}", f"#define MILKER_FW_MINOR {v[1]}",
             f"#define MILKER_FW_PATCH {v[2]}", f"#define MILKER_FW_BUILD {args.build}",
             f'#define MILKER_BUILD_ID "{bid}"']
    if args.public_key_hex:
        if not re.fullmatch(r"[0-9a-fA-F]{128}", args.public_key_hex): die("bad --public-key-hex")
        lines.append(f'#define MILKER_OTA_PUBLIC_KEY_HEX "{args.public_key_hex}"')
    if args.bridge_fs_verified: lines.append("#define MILKER_OTA_BRIDGE_FS_VERIFIED 1")
    if args.vacuum_sensor: lines.append("#define VACUUM_SENSOR 1")
    (cfg_dir / "milker_build_config.h").write_text("\n".join(lines) + "\n")
    flags = [f"-I{cfg_dir}"]
    out_dir.mkdir(parents=True, exist_ok=True)
    cmd = [cli, "compile", "--fqbn", FQBN, "--clean", "--output-dir", str(out_dir),
           "--libraries", str(REPO / "firmware" / "libraries"),
           "--build-property", "build.extra_flags=" + " ".join(flags),
           str(REPO / "firmware/milker_uno_r4")]
    r = subprocess.run(cmd, capture_output=True, text=True)
    sys.stdout.write(r.stdout); sys.stderr.write(r.stderr)
    if r.returncode: die("compile failed")
    if args.bridge_fs_verified: check_ram_symbols(out_dir)
    bins = sorted(out_dir.glob("*.bin"))
    bins = [b for b in bins if "bootloader" not in b.name]  # never fall back to a bootloader image
    if len(bins) != 1: die(f"expected exactly one raw .bin in output, got {[b.name for b in bins]}")
    return bins[0]

def retain_build_artifacts(build_dir, out_dir, version, build, kinds=("elf", "map")):
    """Copy compiled outputs out of the (temporary) build directory
    into the release directory, named after the catalog artifact.
    The ELF and map are retained permanently with the catalog so a
    future fault can be symbolicated (build 9; the build 8 ELF was
    lost to temp-dir cleanup). Never clobbers: a release's files
    are immutable once written."""
    stem = f"milker-uno-{version}+{build}"
    out_dir.mkdir(parents=True, exist_ok=True)
    written = {}
    for ext in kinds:
        srcs = sorted(build_dir.glob(f"*.{ext}"))
        if ext == "bin":
            srcs = [s for s in srcs if "bootloader" not in s.name]
        if len(srcs) != 1:
            die(f"expected exactly one .{ext} in build output, got {[s.name for s in srcs]}")
        dest = out_dir / f"{stem}.{ext}"
        if dest.exists() or dest.is_symlink():
            die(f"{dest.name} already exists; not clobbering")
        with dest.open("xb") as f: f.write(srcs[0].read_bytes())
        written[ext] = dest
        verb = "built" if ext == "bin" else "retained"
        print(f"{verb} {dest} {dest.stat().st_size} bytes")
    return written

def package(args, bin_path, out_dir):
    v = parse_version(args.version); bid = check_build_id(args.build_id)
    img = Path(bin_path).read_bytes()
    created = args.created if args.created is not None else int(time.time())
    mf = manifest_bytes(img, v, args.build, bid, created)
    out_dir.mkdir(parents=True, exist_ok=True)
    artifact = f"milker-uno-{args.version}+{args.build}.bin"
    if not re.fullmatch(r"milker-uno-\d+\.\d+\.\d+\+\d+\.bin", artifact): die("unsafe artifact name")
    dest = out_dir / artifact
    if dest.exists() or dest.is_symlink():
        die(f"artifact {artifact} already exists; releases are never clobbered")
    entry = {"version": args.version, "build": args.build, "buildId": bid,
             "targetId": TARGET_ID, "protocolVersion": 1, "artifact": artifact,
             "size": len(img), "sha256": hashlib.sha256(img).hexdigest(),
             "manifest": base64.b64encode(mf).decode(), "notes": args.notes or ""}
    # --unsigned takes precedence over any configured key (spec 004):
    # a dry run can never quietly become a signed catalog entry.
    if args.unsigned:
        with dest.open("xb") as f: f.write(img)
        (out_dir / "unsigned-release.json").write_text(json.dumps(
            {"unsigned": True, "warning": "not a catalog; devices refuse unsigned images",
             "release": entry}, indent=2) + "\n")
        print(f"unsigned dry run: {artifact} {len(img)} bytes sha256={entry['sha256']}")
        return entry
    key = args.signing_key or os.environ.get("MILKER_OTA_SIGNING_KEY")
    if not key:
        die("no signing key; pass --signing-key/MILKER_OTA_SIGNING_KEY or --unsigned for a dry run")
    sig = sign_manifest(mf, key)
    if getattr(args, "public_key_hex", "") and not verify_signature(mf, sig, args.public_key_hex):
        die("signature does not verify against --public-key-hex; wrong signer?")
    entry["signature"] = base64.b64encode(sig).decode()
    # Order fields as the contract shows them.
    entry = {k: entry[k] for k in ("version", "build", "buildId", "targetId",
             "protocolVersion", "artifact", "size", "sha256", "manifest",
             "signature", "notes")}
    cat_path = out_dir / "catalog.json"
    cat = {"schema": 1, "device": "milker-uno", "releases": []}
    if cat_path.is_symlink(): die("catalog.json is a symlink; refusing")
    if cat_path.is_file():
        # Never extend a catalog that does not itself verify (structural
        # always; signatures too when a public key was supplied).
        if verify(argparse.Namespace(catalog=str(cat_path),
                public_key_hex=getattr(args, "public_key_hex", ""))):
            die("existing catalog verification failed; refusing to extend it")
        cat = json.loads(cat_path.read_text())
        if any(r["build"] >= args.build for r in cat["releases"]):
            die(f"build {args.build} is not above every catalog build; "
                "builds are monotonic and never reused")
    cat["releases"].append(entry)
    cat["releases"].sort(key=lambda r: r["build"])
    with dest.open("xb") as f: f.write(img)
    with tempfile.NamedTemporaryFile("w", dir=out_dir, delete=False) as tmp:
        json.dump(cat, tmp, indent=2); tmp.write("\n")
    os.replace(tmp.name, cat_path)
    print(f"signed: {artifact} {len(img)} bytes sha256={entry['sha256']} -> {cat_path}")
    return entry

def verify(args):
    """Strict catalog check (spec 004). Structural verification works
    without a public key, exactly as before; a supplied key also checks
    every signature. Any malformation is a FAIL, never a traceback."""
    try:
        return _checked_catalog(args)
    except (OSError, ValueError, TypeError, KeyError, AttributeError,
            OverflowError, RecursionError, struct.error, SystemExit):
        print("FAIL malformed catalog or verification failure")
        return 1

def _unique_keys(pairs):
    if len(dict(pairs)) != len(pairs): raise ValueError("duplicate JSON key")
    return dict(pairs)

def _checked_catalog(args):
    cat_path = Path(args.catalog)
    if cat_path.stat().st_size > 4194304: return 1
    cat = json.loads(cat_path.read_text(), object_pairs_hook=_unique_keys)
    if not isinstance(cat, dict) or type(cat.get("schema")) is not int: return 1
    releases = cat.get("releases")
    if not isinstance(releases, list) or not releases: return 1  # nonempty
    problems = []
    if cat.get("schema") != 1 or cat.get("device") != "milker-uno": problems.append("catalog header")
    builds = [r["build"] for r in releases]
    if any(type(b) is not int for b in builds): return 1
    if builds != sorted(set(builds)): problems.append("builds not strictly increasing/unique")
    for r in releases:
        tag = f"build {r.get('build')}"
        if any(type(r[k]) is not int for k in ("build", "size", "targetId", "protocolVersion")): return 1
        if not isinstance(r["buildId"], str): return 1
        if not re.fullmatch(r"milker-uno-\d+\.\d+\.\d+\+\d+\.bin", r.get("artifact", "")):
            problems.append(f"{tag}: unsafe artifact name"); continue
        if r["artifact"] != "milker-uno-%s+%d.bin" % (r["version"], r["build"]): return 1
        p = cat_path.parent / r["artifact"]
        if p.is_symlink(): return 1
        if not p.is_file(): problems.append(f"{tag}: artifact missing"); continue
        if p.stat().st_size > MAX_IMAGE: return 1
        img = p.read_bytes()
        mf = base64.b64decode(r["manifest"], validate=True)    # strict b64
        sig = base64.b64decode(r["signature"], validate=True)
        if len(mf) != 80 or len(sig) != 64: return 1  # length before unpack
        v = parse_version(r["version"])
        expect = manifest_bytes(img, v, r["build"], r["buildId"], struct.unpack_from("<I", mf, 64)[0])
        if mf != expect: problems.append(f"{tag}: manifest does not match artifact/identity")
        if r["size"] != len(img) or r["sha256"] != hashlib.sha256(img).hexdigest():
            problems.append(f"{tag}: size/sha256")
        if r["targetId"] != TARGET_ID or r["protocolVersion"] != 1: problems.append(f"{tag}: target/protocol")
        if args.public_key_hex and not verify_signature(mf, sig, args.public_key_hex):
            problems.append(f"{tag}: signature does not verify")
    if problems:
        for p in problems: print("FAIL", p)
        return 1
    print(f"catalog OK: {len(builds)} release(s)"
          + (" (signatures verified)" if args.public_key_hex else " (signatures NOT checked: no --public-key-hex)"))
    return 0

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("build", "package", "release"):
        s = sub.add_parser(name)
        s.add_argument("--version", default="1.1.0"); s.add_argument("--build", type=int, default=1)
        s.add_argument("--build-id", default=""); s.add_argument("--out", default="dist")
        s.add_argument("--public-key-hex", default=""); s.add_argument("--notes", default="")
        s.add_argument("--signing-key", default=""); s.add_argument("--unsigned", action="store_true")
        s.add_argument("--created", type=int, default=None, help="unix time (pin for reproducible manifests)")
        s.add_argument("--allow-unpinned", action="store_true")
        s.add_argument("--vacuum-sensor", action="store_true")
        s.add_argument("--bridge-fs-verified", action="store_true",
                       help="compile the bridge adapter in; only after spec 002 hardware proofs")
        if name == "package": s.add_argument("--bin", required=True)
    s = sub.add_parser("verify"); s.add_argument("--catalog", required=True)
    s.add_argument("--public-key-hex", default="")
    args = ap.parse_args()
    if args.cmd == "verify": return verify(args)
    out = Path(args.out)
    if args.cmd == "package": package(args, args.bin, out); return 0
    with tempfile.TemporaryDirectory() as td:
        build_dir = Path(td) / "build"
        bin_path = build(args, build_dir)
        if args.cmd == "build":
            retain_build_artifacts(build_dir, out, args.version, args.build,
                                   kinds=("bin", "elf", "map"))
        else:
            package(args, bin_path, out)
            retain_build_artifacts(build_dir, out, args.version, args.build)
    return 0

if __name__ == "__main__":
    sys.exit(main())
