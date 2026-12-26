#!/usr/bin/env python3
"""Automated device test runner for SONORA [env:sonora-test] over USB serial."""
import argparse
import collections
import json
import os
import random
import subprocess
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    print("ERROR: pyserial is required. Install with: pip install pyserial", file=sys.stderr)
    sys.exit(2)


MIN_FREE_HEAP = 30 * 1024
MAX_FRAME_MS = 120


def find_device_port(explicit_port=None):
    if explicit_port:
        return explicit_port
    ports = list(serial.tools.list_ports.comports())
    for p in ports:
        desc = f"{p.description} {p.hwid}".lower()
        if any(k in desc for k in ("esp32", "usb jtag", "303a:1001", "cp210", "ch340", "ch910")):
            return p.device
    return ports[0].device if len(ports) == 1 else None


class SonoraDevice:
    def __init__(self, port, baud=115200, log_path=None):
        self.ser = serial.Serial(port, baud, timeout=0.2)
        self.log_lines = []
        self.last_cmds = collections.deque(maxlen=50)
        self.log_path = log_path
        self.samples = []  # (t_s, heap, frame_ms)

    def close(self):
        self.ser.close()

    def _read_available(self, wait_s=0.05):
        deadline = time.time() + wait_s
        lines = []
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            line = raw.decode("utf-8", errors="replace").strip()
            if line:
                self.log_lines.append(line)
                lines.append(line)
        return lines

    def wait_for_ready(self, timeout_s=3.0):
        t0 = time.time()
        while time.time() - t0 < timeout_s:
            for line in self._read_available(0.1):
                if "SONORA_TEST_READY" in line:
                    return time.time() - t0
        raise RuntimeError(f"Device did not reach home screen within {timeout_s:.1f}s")

    def cmd(self, text, wait_s=0.15):
        self.last_cmds.append(text)
        self.ser.write((text + "\n").encode("utf-8"))
        self.ser.flush()
        time.sleep(wait_s)
        return self._read_available(0.05)

    def status(self):
        self.last_cmds.append("status")
        self.ser.write(b"status\n")
        self.ser.flush()
        deadline = time.time() + 1.5
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            line = raw.decode("utf-8", errors="replace").strip()
            if line:
                self.log_lines.append(line)
            if line.startswith("{") and line.endswith("}"):
                return json.loads(line)
        raise RuntimeError("No JSON status response from device")


def check_health(st, baseline_underruns, baseline_clipped, prev_uptime, min_heap_seen):
    if st["uptime_ms"] < prev_uptime:
        raise RuntimeError(f"Unexpected reboot detected (uptime {prev_uptime} -> {st['uptime_ms']})")
    if st["underruns"] > baseline_underruns:
        raise RuntimeError(f"Audio underrun detected ({baseline_underruns} -> {st['underruns']})")
    if st["clipped"] > baseline_clipped:
        raise RuntimeError(f"Clipped samples detected ({baseline_clipped} -> {st['clipped']})")
    if st["heap"] < MIN_FREE_HEAP:
        raise RuntimeError(f"Free heap dropped below 30 KB: {st['heap']} B")
    if st["frame_ms"] > MAX_FRAME_MS:
        raise RuntimeError(f"Frame time exceeded {MAX_FRAME_MS} ms: {st['frame_ms']} ms")
    if min_heap_seen - st["heap"] > 24576 and st["heap"] < 45000:
        raise RuntimeError(f"Possible steady heap leak: started={min_heap_seen} now={st['heap']}")


def save_failure_bundle(out_dir, dev, seed, err):
    os.makedirs(out_dir, exist_ok=True)
    ts = time.strftime("%Y%m%d_%H%M%S")
    log_file = os.path.join(out_dir, f"failure_{ts}.log")
    with open(log_file, "w", encoding="utf-8") as f:
        f.write(f"ERROR: {err}\nSEED: {seed}\n\n=== LAST 50 COMMANDS ===\n")
        for c in dev.last_cmds:
            f.write(c + "\n")
        f.write("\n=== SERIAL LOG ===\n")
        for l in dev.log_lines[-1000:]:
            f.write(l + "\n")
    # Attempt backtrace decode if pio is available
    bt_file = os.path.join(out_dir, f"failure_{ts}_backtrace.txt")
    elf = os.path.join(".pio", "build", "sonora-test", "firmware.elf")
    if os.path.exists(elf):
        bt_lines = [l for l in dev.log_lines if "Backtrace:" in l]
        if bt_lines:
            with open(bt_file, "w", encoding="utf-8") as f:
                f.write("\n".join(bt_lines) + "\n")
    return log_file


def svg_chart(points, title, color, y_label):
    if not points:
        return ""
    w, h = 640, 180
    pad = 32
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    xmax = max(xs) or 1.0
    ymin, ymax = min(ys), max(ys)
    if ymax == ymin:
        ymax = ymin + 1
    coords = []
    for x, y in points:
        px = pad + (x / xmax) * (w - 2 * pad)
        py = (h - pad) - ((y - ymin) / (ymax - ymin)) * (h - 2 * pad)
        coords.append(f"{px:.1f},{py:.1f}")
    return (
        f"<h3>{title} (min={ymin}, max={ymax} {y_label})</h3>"
        f"<svg width='{w}' height='{h}' style='background:#111;border:1px solid #333'>"
        f"<polyline fill='none' stroke='{color}' stroke-width='2' points='{' '.join(coords)}'/>"
        f"</svg>"
    )


def write_reports(out_dir, results, samples, seed):
    os.makedirs(out_dir, exist_ok=True)
    md_path = os.path.join(out_dir, "device_report.md")
    html_path = os.path.join(out_dir, "device_report.html")

    with open(md_path, "w", encoding="utf-8") as f:
        f.write(f"# SONORA Device Test Report\n\n- Seed: `{seed}`\n\n")
        f.write("| Scenario | Status | Details |\n| :--- | :--- | :--- |\n")
        for name, ok, detail in results:
            f.write(f"| {name} | {'PASS' if ok else 'FAIL'} | {detail} |\n")

    heap_pts = [(t, hp) for (t, hp, _) in samples]
    frm_pts = [(t, fm) for (t, _, fm) in samples]
    rows = "\n".join(
        f"<tr><td>{n}</td><td style='color:{'#4f8' if ok else '#f55'}'>{'PASS' if ok else 'FAIL'}</td><td>{d}</td></tr>"
        for n, ok, d in results
    )
    html = (
        f"<!doctype html><html><body style='background:#0b0e18;color:#eee;font-family:sans-serif;padding:20px'>"
        f"<h1>SONORA Device Test Report</h1><p>Seed: <code>{seed}</code></p>"
        f"<table border='1' cellpadding='6' cellspacing='0' style='border-collapse:collapse'>"
        f"<tr><th>Scenario</th><th>Status</th><th>Details</th></tr>{rows}</table>"
        + svg_chart(heap_pts, "Free Heap Over Time", "#00e5ff", "B")
        + svg_chart(frm_pts, "Frame Time Over Time", "#ffb820", "ms")
        + "</body></html>"
    )
    with open(html_path, "w", encoding="utf-8") as f:
        f.write(html)
    return md_path, html_path


def main():
    ap = argparse.ArgumentParser(description="Run SONORA automated device test suite")
    ap.add_argument("--port", default=None, help="Serial port (auto-detected if omitted)")
    ap.add_argument("--no-flash", action="store_true", help="Skip flashing env:sonora-test")
    ap.add_argument("--soak-sec", type=int, default=7200, help="Random soak duration in seconds (default 7200 = 2h)")
    ap.add_argument("--seed", type=int, default=int(time.time()), help="Random seed for soak test")
    ap.add_argument("--music-dir", default="/test_music", help="Folder on SD card containing generated test audio")
    ap.add_argument("--out", default="test_reports", help="Report output directory")
    args = ap.parse_args()

    port = find_device_port(args.port)
    if not port:
        print("ERROR: No ESP32-S3 / Cardputer ADV serial port found. Pass --port COMx.", file=sys.stderr)
        sys.exit(2)

    if not args.no_flash:
        print(f"Flashing env:sonora-test to {port}...")
        subprocess.run([sys.executable, "-m", "platformio", "run", "-e", "sonora-test", "-t", "upload", "--upload-port", port], check=True)

    dev = SonoraDevice(port)
    results = []
    t_start = time.time()
    rng = random.Random(args.seed)

    try:
        boot_s = dev.wait_for_ready(3.0)
        results.append(("Boot <= 3s", True, f"{boot_s:.2f}s"))
        st = dev.status()
        base_u, base_c = st["underruns"], st["clipped"]
        prev_up = st["uptime_ms"]
        start_heap = st["heap"]
        dev.samples.append((0.0, st["heap"], st["frame_ms"]))

        def step(name, fn):
            nonlocal prev_up
            fn()
            s = dev.status()
            dev.samples.append((time.time() - t_start, s["heap"], s["frame_ms"]))
            check_health(s, base_u, base_c, prev_up, start_heap)
            prev_up = s["uptime_ms"]
            results.append((name, True, f"heap={s['heap']} frame={s['frame_ms']}ms"))

        step("Play MP3", lambda: dev.cmd(f"play {args.music_dir}/01_test.mp3", 0.5))
        step("100 quick theme switches", lambda: [dev.cmd(f"theme {i % 5}", 0.04) for i in range(100)])
        step("500 fast skips", lambda: [dev.cmd("key 0", 0.03) for _ in range(500)])
        step("All play modes", lambda: [dev.cmd(f"mode {m}", 0.15) for m in range(4)])
        step("EQ x Bass x Lo-Fi", lambda: [
            (dev.cmd(f"eq {p}", 0.05), dev.cmd(f"bass {b}", 0.05), dev.cmd(f"lofi {l}", 0.05))
            for p in range(9) for b in range(4) for l in range(4)
        ])
        step("Seek forward/back + hold", lambda: (dev.cmd("seek 5", 0.2), dev.cmd("seek -3", 0.2), dev.cmd("hold right 2200", 2.3)))
        step("Queue & Search", lambda: (dev.cmd("key 5", 0.2), dev.cmd("key `", 0.15), dev.cmd("key y", 0.2), dev.cmd("key `", 0.15)))
        step("Shake patterns", lambda: (
            dev.cmd("key 9", 0.15),
            [dev.cmd(f"inject_gyro {pat}", 1.6) for pat in ("twist_next", "twist_prev", "walk", "bump", "pickup")],
            dev.cmd("inject_gyro off", 0.1),
        ))
        step("Damaged file & UTF-8 title", lambda: (
            dev.cmd(f"play {args.music_dir}/99_damaged.mp3", 0.5),
            dev.cmd(f"play {args.music_dir}/08_This_Is_A_Very_Long_Song_Title_For_Scroll_And_UTF8_Check_日本語_テスト_Москва_Café.mp3", 0.5),
        ))

        if args.soak_sec > 0:
            def run_soak():
                end_t = time.time() + args.soak_sec
                actions = [
                    lambda: dev.cmd(f"theme {rng.randint(0, 4)}", 0.15),
                    lambda: dev.cmd("key 0", 0.2),
                    lambda: dev.cmd("key 1", 0.2),
                    lambda: dev.cmd(f"eq {rng.randint(0, 8)}", 0.1),
                    lambda: dev.cmd(f"bass {rng.randint(0, 3)}", 0.1),
                    lambda: dev.cmd(f"lofi {rng.randint(0, 3)}", 0.1),
                    lambda: dev.cmd(f"seek {rng.choice([-5, 5])}", 0.2),
                    lambda: dev.cmd(f"volume {rng.randint(25, 90)}", 0.1),
                ]
                while time.time() < end_t:
                    rng.choice(actions)()
                    s = dev.status()
                    dev.samples.append((time.time() - t_start, s["heap"], s["frame_ms"]))
                    check_health(s, base_u, base_c, prev_up, start_heap)
                    time.sleep(0.5)
            step(f"Soak ({args.soak_sec}s)", run_soak)

    except Exception as e:
        results.append(("FAILED", False, str(e)))
        fail_log = save_failure_bundle(args.out, dev, args.seed, e)
        md_p, html_p = write_reports(args.out, results, dev.samples, args.seed)
        print(f"FAIL: {e}\nSaved failure bundle: {fail_log}\nReports: {md_p}, {html_p}", file=sys.stderr)
        dev.close()
        sys.exit(1)

    md_p, html_p = write_reports(args.out, results, dev.samples, args.seed)
    print(f"ALL DEVICE TESTS PASS. Reports: {md_p}, {html_p}")
    dev.close()


if __name__ == "__main__":
    main()
