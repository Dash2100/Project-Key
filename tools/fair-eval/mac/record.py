"""What a run on macOS records about the input method, besides what it typed.

usage: record.py bundle APP                        print the bundle's version and SHA-256 fingerprint as JSON
       record.py sample APP RAW SUMMARY LABEL...   until killed: every second, the memory of every process started from
                                                   inside APP; then append each process's peak to SUMMARY

RSS and phys_footprint (the figure Activity Monitor shows as Memory) come from proc_pid_rusage. Processes are found by
executable path each second, so a helper that starts or restarts during the run is counted under its own pid.
"""
import ctypes, datetime, hashlib, json, plistlib, signal, sys, time
from pathlib import Path

# bundled runtimes and artwork: summed into the tree digest, not listed file by file
RUNTIME = ("jre", "neural/python", ".lproj", "core_java", "themes", "Assets.car", ".icns", ".tiff", ".png", ".jpg")


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def bundle(app):
    info = plistlib.load(open(f"{app}/Contents/Info.plist", "rb"))
    res = Path(app, "Contents/Resources")
    files, tree = {}, []
    for p in sorted(res.rglob("*")):
        if p.is_symlink() or not p.is_file():
            continue
        rel = str(p.relative_to(res))
        digest = sha256(p)
        tree.append(f"{digest}  {rel}\n")
        if not any(m in rel for m in RUNTIME):
            files[rel] = digest
    return {
        "bundle_id": info["CFBundleIdentifier"], "version": info.get("CFBundleShortVersionString"), "build": info.get("CFBundleVersion"),
        "executable_sha256": sha256(f"{app}/Contents/MacOS/{info['CFBundleExecutable']}"),
        "resources_tree_sha256": hashlib.sha256("".join(tree).encode()).hexdigest(), "resources_file_count": len(tree),
        "data_files_sha256": files,
    }


def sample(app, raw, summary, labels):
    lib = ctypes.CDLL("/usr/lib/libproc.dylib")
    pids, path, usage = (ctypes.c_int * 8192)(), ctypes.create_string_buffer(4096), ctypes.create_string_buffer(512)
    inside = str(Path(app).resolve()) + "/Contents/"
    peak = {}  # (process, pid) -> [rss_kb, footprint_kb, samples]

    def stop(*_):
        raise SystemExit

    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    try:
        with open(raw, "a", buffering=1, encoding="utf-8") as out:
            if out.tell() == 0:
                out.write("time\tprocess\tpid\trss_kb\tfootprint_kb\n")
            while True:
                t0 = time.time()
                ts = datetime.datetime.now().astimezone().isoformat(timespec="milliseconds")
                for pid in pids[:lib.proc_listallpids(pids, ctypes.sizeof(pids))]:
                    if lib.proc_pidpath(pid, path, len(path)) <= 0 or not path.value.decode("utf-8", "replace").startswith(inside):
                        continue
                    if lib.proc_pid_rusage(pid, 2, usage) != 0:
                        continue
                    # rusage_info_v2: uuid[16], then uint64s; ri_resident_size is the 7th, ri_phys_footprint the 8th
                    rss, footprint = (int.from_bytes(usage.raw[o:o + 8], "little") // 1024 for o in (64, 72))
                    name = path.value.decode("utf-8", "replace").rsplit("/", 1)[-1]
                    out.write(f"{ts}\t{name}\t{pid}\t{rss}\t{footprint}\n")
                    p = peak.setdefault((name, pid), [0, 0, 0])
                    p[0], p[1], p[2] = max(p[0], rss), max(p[1], footprint), p[2] + 1
                time.sleep(max(0.0, 1 - (time.time() - t0)))
    finally:
        new = not Path(summary).exists()
        with open(summary, "a", encoding="utf-8", newline="\n") as f:
            if new:
                f.write("condition\tcode\tprocess\tpid\tpeak_rss_mb\tpeak_footprint_mb\tsamples\n")
            for (name, pid), (rss, footprint, n) in sorted(peak.items(), key=lambda kv: kv[0][1]) or [(("", ""), (0, 0, 0))]:
                f.write("\t".join(labels + [name, str(pid), f"{rss / 1024:.1f}", f"{footprint / 1024:.1f}", str(n)]) + "\n")


if __name__ == "__main__":
    if sys.argv[1] == "bundle":
        json.dump(bundle(sys.argv[2]), sys.stdout, ensure_ascii=False, indent=1)
    else:
        sample(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5:])
