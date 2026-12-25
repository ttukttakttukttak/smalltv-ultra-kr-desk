Import("env")
import gzip
import hashlib
import shutil
from pathlib import Path


def export_bin(source, target, env):
    bin_path = Path(str(target[0]))
    if not bin_path.exists():
        return
    rel_dir = Path(env["PROJECT_DIR"]) / "release"
    rel_dir.mkdir(parents=True, exist_ok=True)
    out_bin = rel_dir / "smalltv-ultra-kr.bin"
    out_gz = rel_dir / "smalltv-ultra-kr.bin.gz"
    data = bin_path.read_bytes()
    shutil.copyfile(bin_path, out_bin)
    gz_data = gzip.compress(data, compresslevel=9)
    out_gz.write_bytes(gz_data)
    md5 = hashlib.md5(data).hexdigest()
    print(f"\n[RELEASE] {out_bin.name}: {len(data):,} bytes ({len(data)/1024:.1f} KB) | MD5={md5}")
    print(f"[RELEASE] {out_gz.name}: {len(gz_data):,} bytes ({len(gz_data)/1024:.1f} KB)")
    if len(data) < 536576:
        print("[RELEASE] OK: Fits directly into stock Ultra-V9.0.50 /update OTA slot (<524 KB)!")
    else:
        print("[RELEASE] WARN: Larger than 524 KB; upload .bin.gz or trim size.")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", export_bin)
