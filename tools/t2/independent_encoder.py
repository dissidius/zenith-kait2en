#!/usr/bin/env python3
"""Independent T2 Sidecar test: no KMS, game, Moonlight, or network transport."""
import argparse
import collections
import datetime
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

SERVICE = "app-io.github.jacksonpate.Zenith.service"
TRACEFS = Path("/sys/kernel/tracing")

def run(argv, **kwargs):
    return subprocess.run([str(x) for x in argv], check=True, **kwargs)

def root(*args, **kwargs):
    return run(["sudo", "-n", *args], **kwargs)

def write(path, value):
    root("tee", path, input=str(value) + "\n", text=True, stdout=subprocess.DEVNULL)

def capture(path, argv):
    with path.open("w") as f:
        return subprocess.run(argv, stdout=f, stderr=subprocess.STDOUT).returncode

def summarize_trace(path):
    q, d = collections.Counter(), collections.Counter()
    errors = last = 0
    events = collections.Counter()
    text = path.read_text(errors="replace")
    header = re.search(r"entries-in-buffer/entries-written:\s*(\d+)/(\d+)", text)
    for line in text.splitlines():
        m = re.search(r"\b(v4l2_qbuf|v4l2_dqbuf):.*?type = (VIDEO_(?:OUTPUT|CAPTURE)(?:_MPLANE)?).*?flags = ([^,]*).*?timestamp = (\d+)", line)
        if not m:
            continue
        event, kind, flags, stamp = m.groups()
        events[event + ":" + kind] += 1
        if event == "v4l2_qbuf" and "OUTPUT" in kind:
            q[int(stamp)] += 1
        if event == "v4l2_dqbuf" and "CAPTURE" in kind:
            errors += "ERROR" in flags
            last += "LAST" in flags
            # LAST may carry payload or be an empty drain marker; preserve
            # it in raw counts rather than silently excluding a real frame.
            d[int(stamp)] += 1
    return {"events": dict(events), "output_qbuf": sum(q.values()),
            "capture_dqbuf": sum(d.values()), "capture_error_flags": errors,
            "capture_last_flags": last, "output_duplicate_timestamps": sum(q.values())-len(q),
            "capture_duplicate_timestamps": sum(d.values())-len(d),
            "unpaired_output_timestamps": sum((q-d).values()),
            "unpaired_capture_timestamps": sum((d-q).values()),
            "trace_entries": list(map(int, header.groups())) if header else None,
            "trace_truncated": int(header[1]) < int(header[2]) if header else None}

def summarize_crc(path):
    lines = path.read_text(errors="replace").splitlines()
    pts = []
    for line in lines:
        if not line or line.startswith("#"):
            continue
        fields = line.split(",")
        if len(fields) >= 6 and fields[0].strip() == "0":
            try:
                pts.append(int(fields[2]))
            except ValueError:
                pass
    unique = set(pts)
    return {"packet_count": len(pts), "distinct_pts": len(unique),
            "duplicate_pts": len(pts)-len(unique),
            "pts_min": min(pts) if pts else None, "pts_max": max(pts) if pts else None,
            "timebase": next((x for x in lines if x.startswith("#tb 0:")), None)}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--codec", choices=["h264", "hevc", "both"], default="both")
    p.add_argument("--size", choices=["1280x720", "1920x1080"], default="1280x720")
    p.add_argument("--seconds", type=int, default=20)
    p.add_argument("--bitrate", type=int, default=3428000)
    p.add_argument("--no-trace", action="store_true", help="Explicitly run without V4L2 tracepoints")
    p.add_argument("--stop-zenith", action="store_true", help="Stop active user service, restore it on exit; quit streaming first")
    p.add_argument("--output", type=Path, default=Path.home()/"Downloads")
    args = p.parse_args()
    if not 5 <= args.seconds <= 60 or not 100000 <= args.bitrate <= 100000000:
        p.error("seconds must be 5-60, bitrate 100000-100000000")
    if os.geteuid() == 0:
        p.error("Run as your normal desktop user, not root")
    for cmd in ("ffmpeg", "v4l2-ctl", "sudo", "systemctl"):
        if not shutil.which(cmd):
            p.error("Missing command: " + cmd)
    devices = []
    for entry in Path("/sys/class/video4linux").glob("video*"):
        try:
            if (entry/"name").read_text().strip() in ("t2-sidecar", "Apple T2 Sidecar Encoder"):
                dev = Path("/dev")/entry.name
                if dev.exists():
                    devices.append(dev)
        except OSError:
            pass
    if len(devices) != 1:
        p.error("Expected exactly one visible T2 Sidecar; found " + str(devices))
    device = devices[0]
    minor = os.minor(device.stat().st_rdev)
    active = subprocess.run(["systemctl", "--user", "is-active", "--quiet", SERVICE]).returncode == 0
    if active and not args.stop_zenith:
        p.error("Quit streaming, then use --stop-zenith or stop Zenith yourself")
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    dest = args.output / ("T2-Independent-" + stamp)
    dest.mkdir(parents=True, exist_ok=False)
    start = datetime.datetime.now().isoformat(timespec="seconds")
    run(["sudo", "-v"])
    instance = TRACEFS/"instances"/("zenith-t2-" + str(os.getpid()))
    created = stopped = False
    results = []
    try:
        if active:
            run(["systemctl", "--user", "stop", SERVICE])
            stopped = True
        for name, cmd in [
            ("kernel", ["uname", "-a"]), ("ffmpeg-version", ["ffmpeg", "-version"]),
            ("sidecar-module", ["modinfo", "t2-sidecar"]),
            ("device", ["v4l2-ctl", "-d", str(device), "--all"]),
            ("video-devices", ["v4l2-ctl", "--list-devices"])]:
            capture(dest/(name+".txt"), cmd)
        (dest/"settings.json").write_text(json.dumps({"device": str(device), "minor": minor,
            "fps": 60, "size": args.size, "seconds": args.seconds, "bitrate": args.bitrate,
            "trace": not args.no_trace}, indent=2))
        if not args.no_trace:
            root("mkdir", instance)
            created = True
            write(instance/"tracing_on", 0)
            write(instance/"buffer_size_kb", 2048)
            for event in ("v4l2_qbuf", "v4l2_dqbuf"):
                eventdir = instance/"events"/"v4l2"/event
                fmt = root("cat", eventdir/"format", capture_output=True, text=True).stdout
                (dest/(event+"-format.txt")).write_text(fmt)
                write(eventdir/"filter", "minor == " + str(minor))
                write(eventdir/"enable", 1)
        codecs = ("h264", "hevc") if args.codec == "both" else (args.codec,)
        for codec in codecs:
            for interval in (0, 500, 750):
                case = dest / (codec + "-" + (str(interval)+"ms" if interval else "initial-only"))
                case.mkdir()
                crc = case/"packets.framecrc"
                command = ["ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "verbose", "-debug_ts",
                    "-re", "-f", "lavfi", "-i",
                    "testsrc2=size="+args.size+":rate=60:duration="+str(args.seconds),
                    "-an", "-vf", "format=nv12", "-c:v", codec+"_v4l2m2m",
                    "-b:v", str(args.bitrate), "-g", "6000", "-bf", "0", "-fps_mode", "passthrough"]
                if interval:
                    command += ["-force_key_frames", "expr:gte(t,n_forced*"+str(interval/1000)+")"]
                command += ["-f", "framecrc", str(crc)]
                (case/"command.json").write_text(json.dumps(command, indent=2))
                print("Running", case.name, flush=True)
                if created:
                    write(instance/"trace", "")
                    write(instance/"tracing_on", 1)
                try:
                    with (case/"ffmpeg.log").open("w") as f:
                        result = subprocess.run(command, stdout=f, stderr=subprocess.STDOUT,
                                                timeout=args.seconds+45)
                finally:
                    if created:
                        write(instance/"tracing_on", 0)
                        with (case/"v4l2.trace").open("w") as f:
                            root("cat", instance/"trace", stdout=f)
                log = (case/"ffmpeg.log").read_text(errors="replace")
                selected = re.findall(r"Using device (/dev/video\d+)", log)
                verified = bool(selected) and set(selected) == {str(device)} and "t2-sidecar" in log
                summary = {"case": case.name, "returncode": result.returncode,
                           "verified_sidecar": verified, "selected_devices": selected,
                           "expected_source_frames": args.seconds*60}
                if crc.exists():
                    summary.update(summarize_crc(crc))
                if created:
                    summary["v4l2"] = summarize_trace(case/"v4l2.trace")
                results.append(summary)
                (dest/"summary.json").write_text(json.dumps(results, indent=2))
                print(json.dumps(summary), flush=True)
                if not verified or result.returncode:
                    raise RuntimeError("Test did not complete with verified Sidecar; see logs")
                time.sleep(2)
    finally:
        try:
            if created:
                root("rmdir", instance)
        finally:
            try:
                if stopped:
                    run(["systemctl", "--user", "start", SERVICE])
            finally:
                with (dest/"kernel.log").open("w") as f:
                    subprocess.run(["sudo", "-n", "journalctl", "-k", "-b", "--since", start,
                                    "--no-pager", "-o", "short-iso-precise"], stdout=f, stderr=subprocess.STDOUT)
                archive = shutil.make_archive(str(dest), "gztar", root_dir=dest.parent, base_dir=dest.name)
                print("Diagnostic archive:", archive, flush=True)
    return 0

if __name__ == "__main__":
    sys.exit(main())
