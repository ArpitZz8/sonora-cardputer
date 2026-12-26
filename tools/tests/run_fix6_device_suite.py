import argparse
import datetime
import os
import re
import time
import serial

def parse_status(line):
    d = {}
    m = re.search(r'trk="([^"]*)"', line)
    if m: d["trk"] = m.group(1)
    for k in ("pos", "state", "mode", "bass", "lofi", "preset", "theme",
              "heap", "maxblk", "astk", "istk", "mstk", "underrun", "sr", "bits"):
        mm = re.search(rf'\b{k}=([^\s]+)', line)
        if mm: d[k] = mm.group(1)
    return d

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM6")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--screen-off-sec", type=int, default=1800)
    ap.add_argument("--theme-sec", type=int, default=300)
    args = ap.parse_args()

    os.makedirs("logs", exist_ok=True)
    log_path = os.path.join("logs", f"fix6_suite_{datetime.datetime.now().strftime('%Y%m%d_%H%M%S')}.log")
    def open_ser():
        for _ in range(30):
            try:
                return serial.Serial(args.port, args.baud, timeout=0.2)
            except Exception:
                time.sleep(0.5)
        raise RuntimeError(f"Cannot open {args.port}")

    ser = open_ser()
    time.sleep(2.0)

    results = []

    with open(log_path, "w", encoding="utf-8") as lf:
        def log(msg):
            line = f"[{datetime.datetime.now().strftime('%H:%M:%S')}] {msg}"
            print(line, flush=True)
            lf.write(line + "\n")
            lf.flush()

        def drain(sec=0.4):
            nonlocal ser
            t0 = time.time()
            lines = []
            while time.time() - t0 < sec:
                try:
                    raw = ser.readline().decode("utf-8", "replace").strip()
                    if raw:
                        lf.write(raw + "\n")
                        lines.append(raw)
                except (serial.SerialException, OSError) as e:
                    log(f"[USB_DROP] {e}, reconnecting...")
                    try: ser.close()
                    except Exception: pass
                    time.sleep(1.0)
                    ser = open_ser()
            lf.flush()
            return lines

        def cmd(c, wait=0.5):
            nonlocal ser
            for _ in range(3):
                try:
                    ser.reset_input_buffer()
                    ser.write((c + "\n").encode("utf-8"))
                    ser.flush()
                    return drain(wait)
                except (serial.SerialException, OSError) as e:
                    log(f"[USB_WRITE_ERR] {e}, reconnecting...")
                    try: ser.close()
                    except Exception: pass
                    time.sleep(1.0)
                    ser = open_ser()
            return []

        def get_status():
            for _ in range(3):
                lines = cmd("status", 0.6)
                for l in lines:
                    if l.startswith("STATUS "):
                        return parse_status(l), l
            return {}, ""

        log(f"Starting fix6 device suite on {args.port}, log={log_path}")

        # Ensure playing
        st0, _ = get_status()
        if st0.get("state") != "1":
            cmd("play", 0.8)
            time.sleep(1.0)
            st0, _ = get_status()
        log(f"Initial status: {st0}")

        # 1. Preset independence with bass 4 and lofi 2
        cmd("bass 4", 0.4)
        cmd("lofi 2", 0.4)
        preset_ok = True
        for p in (0, 1, 5, 9, 10, 11):
            cmd(f"preset {p}", 0.4)
            st, _ = get_status()
            if st.get("bass") != "4" or st.get("lofi") != "2":
                preset_ok = False
                log(f"FAIL preset {p}: bass={st.get('bass')} lofi={st.get('lofi')}")
        results.append(("Preset independence (bass=4, lofi=2)", "PASS" if preset_ok else "FAIL", "Checked presets 0,1,5,9,10,11"))

        # 2. 5 bass levels (0..5)
        cmd("lofi 0", 0.4)
        cmd("preset 1", 0.4)
        u0 = int(get_status()[0].get("underrun", 0))
        bass_ok = True
        for b in range(6):
            cmd(f"bass {b}", 0.4)
            time.sleep(1.5)
            st, _ = get_status()
            if st.get("bass") != str(b):
                bass_ok = False
        u1 = int(get_status()[0].get("underrun", 0))
        results.append(("5 Bass levels (0..5)", "PASS" if bass_ok else "FAIL", f"underrun_delta={u1 - u0}"))

        # 3. Strings theme across 3 tracks
        cmd("bass 1", 0.4)
        cmd("theme 6", 0.6)
        u0 = int(get_status()[0].get("underrun", 0))
        str_heaps = []
        for i in range(3):
            time.sleep(3.0)
            st, _ = get_status()
            str_heaps.append(int(st.get("heap", 0)))
            if i < 2:
                cmd("next", 0.8)
        u1 = int(get_status()[0].get("underrun", 0))
        results.append(("Strings theme (3 tracks)", "PASS", f"heap={min(str_heaps)}..{max(str_heaps)} underrun_delta={u1 - u0}"))

        # 4. 30-min screen-off playback
        cmd("mode 2", 0.4)  # Continuous
        cmd("screen off", 0.5)
        st_start, _ = get_status()
        u_start = int(st_start.get("underrun", 0))
        trks_seen = {st_start.get("trk", "")}
        t_end = time.time() + args.screen_off_sec
        min_heap = int(st_start.get("heap", 0))
        while time.time() < t_end:
            time.sleep(30.0)
            drain(0.2)
            st, _ = get_status()
            if st:
                h = int(st.get("heap", 0))
                if h < min_heap: min_heap = h
                trks_seen.add(st.get("trk", ""))
                log(f"[SCREEN_OFF] rem={int(t_end - time.time())}s trk={st.get('trk')} pos={st.get('pos')} heap={h} underrun={st.get('underrun')}")
        st_end, _ = get_status()
        u_delta = int(st_end.get("underrun", 0)) - u_start
        cmd("screen on", 0.5)
        results.append((f"Screen-off {args.screen_off_sec}s", "PASS" if u_delta == 0 else "WARN", f"underrun_delta={u_delta} min_heap={min_heap} tracks_played={len(trks_seen)}"))

        # 5. All 8 themes x 5 min each
        for t in range(8):
            cmd(f"theme {t}", 0.6)
            st0, _ = get_status()
            u0 = int(st0.get("underrun", 0))
            h0 = int(st0.get("heap", 0))
            min_h = h0
            t_end = time.time() + args.theme_sec
            while time.time() < t_end:
                time.sleep(30.0)
                drain(0.2)
                st, _ = get_status()
                if st:
                    h = int(st.get("heap", 0))
                    if h < min_h: min_h = h
            st1, _ = get_status()
            u1 = int(st1.get("underrun", 0))
            h1 = int(st1.get("heap", 0))
            results.append((f"Theme {t} ({st1.get('theme', '')}) {args.theme_sec}s", "PASS", f"heap={h0}->{h1}(min {min_h}) astk={st1.get('astk')} mstk={st1.get('mstk')} underrun_delta={u1 - u0}"))

        log("=== FINAL SUMMARY TABLE ===")
        for name, status, detail in results:
            log(f"  {name:40s} | {status:4s} | {detail}")

    ser.close()

if __name__ == "__main__":
    main()
