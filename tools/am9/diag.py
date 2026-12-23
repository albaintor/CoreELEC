#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Diagnostic du decodeur MVC de l'AM9 Pro, a lancer pendant la lecture d'un film 3D.

Aucun reglage n'est conserve : tout est remis en etat a la fin, meme apres Ctrl-C.
Usage : python3 diag.py [--sans-priorites]
"""
import os
import re
import signal
import statistics
import sys
import time

ROOT = os.environ.get("AM9_ROOT", "")  # tests hors de la box
REPORT = ROOT + "/storage/am9-diag.txt"
HDMI = "/sys/class/amhdmitx/amhdmitx0/"
DDR = "/sys/class/aml_ddr/"
MVC = "/sys/module/amvdec_h264mvc/parameters/"
VDEC, MALI, VGE, NNA = 8, 12, 13, 18
TRACE_SECONDS = float(os.environ.get("AM9_TRACE", "3"))
RATE_SECONDS = float(os.environ.get("AM9_RATE", "8"))
lines = []


def say(text=""):
    print(text, flush=True)
    lines.append(str(text))


def read(path, default=None):
    try:
        with open(ROOT + path, errors="replace") as f:
            return f.read()
    except OSError:
        return default


def write(path, value):
    try:
        with open(ROOT + path, "w") as f:
            f.write(str(value))
        return True
    except OSError as error:
        say(f"  ecriture refusee {path} : {error}")
        return False


def frame_count():
    status = read("/sys/class/vdec/vdec_status", "") or ""
    for block in status.split("statistics:"):
        if "h264mvc" in block:
            found = re.search(r"frame count\s*:\s*(\d+)", block)
            if found:
                return int(found.group(1))
    return None


def rate(seconds):
    first, start = frame_count(), time.monotonic()
    time.sleep(seconds)
    last, end = frame_count(), time.monotonic()
    if first is None or last is None or last < first:
        return None
    return (last - first) / (end - start)


def priorities():
    table = {}
    for line in (read(DDR + "priority", "") or "").splitlines():
        found = re.match(r"\s*(\d+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s*$", line)
        if found and found.group(3) != "N/A" and found.group(5) != "N/A":
            table[int(found.group(1))] = (found.group(2), int(found.group(3), 16),
                                          int(found.group(5), 16))
    return table


def set_priority(port, w, r):
    if w == r:
        return write(DDR + "priority", f"{port} {w:x}")
    return write(DDR + "priority", f"{port} {w:x} w") and write(DDR + "priority", f"{port} {r:x} r")


def hdmi():
    say("== HDMI")
    say("modes : " + " ".join((read(HDMI + "disp_cap", "illisible") or "").split()))
    edid = read(HDMI + "edid", "") or ""
    vics = set()
    for line in edid.splitlines():
        if re.fullmatch(r"\s*(\d+\s+)+\d+\s*", line):
            vics.update(int(v) for v in line.split())
    known = {111: "1080p48", 112: "1080p48 21:9", 114: "2160p48", 116: "2160p48 21:9"}
    offered = [name for vic, name in known.items() if vic in vics]
    say("VIC annonces : " + (" ".join(map(str, sorted(vics))) or "non trouves"))
    say("48 Hz annonce par le projecteur : " + (", ".join(offered) or "NON"))
    say(edid.strip())


def trace():
    """Horodate chaque vue sortie, chaque retour de Kodi et chaque recyclage."""
    say("== Chronologie du decodeur")
    old = (read(MVC + "dbg_mode") or "").strip()
    printk = (read("/proc/sys/kernel/printk") or "").split()
    if not old:
        say("parametres du module amvdec_h264mvc introuvables")
        return
    events = []
    try:
        log = os.open(ROOT + "/dev/kmsg", os.O_RDONLY | os.O_NONBLOCK)
    except OSError as error:
        say(f"journal du noyau illisible : {error}")
        return
    try:
        os.lseek(log, 0, os.SEEK_END)
        if printk:
            write("/proc/sys/kernel/printk", "1")  # pas de copie sur le port serie
        write(MVC + "dbg_mode", 0x301)
        end = time.monotonic() + TRACE_SECONDS
        while time.monotonic() < end:
            try:
                record = os.read(log, 8192).decode(errors="replace")
            except BlockingIOError:
                time.sleep(0.005)
                continue
            except BrokenPipeError:  # messages perdus, reprendre au suivant
                events.append((None, "perte"))
                continue
            if not record:
                time.sleep(0.005)
                continue
            head, _, text = record.partition(";")
            fields = head.split(",")
            if len(fields) < 3 or not fields[2].isdigit():
                continue
            at = int(fields[2]) / 1000.0
            shown = re.search(r"frame ready - View : (\d+)", text)
            if shown:
                events.append((at, "D" + shown.group(1)))
            elif "valid: dirty_frame_num is @@@" in text:
                events.append((at, "P"))
            elif "round 0:" in text:
                events.append((at, "R0"))
            elif "round 1:" in text:
                events.append((at, "R1"))
    finally:
        write(MVC + "dbg_mode", old)
        if printk:
            write("/proc/sys/kernel/printk", printk[0])
        os.close(log)

    lost = sum(1 for at, _ in events if at is None)
    events = [e for e in events if e[0] is not None]
    count = {k: sum(1 for _, n in events if n == k) for k in ("D0", "D1", "P", "R0", "R1")}
    say(f"evenements : {count} pertes={lost}")
    if count["D0"] < 5:
        say("trop peu d'images : le film doit etre en lecture, en 3D, sans pause")
        return

    def gaps(first, second):
        out, pending = [], None
        for at, name in events:
            if name == second and pending is not None:
                out.append(at - pending)
                pending = None
            if name == first:
                pending = at
        return out

    for first, second, text in (("D0", "D0", "entre deux paires sorties"),
                                ("D0", "D1", "vue 0 -> vue 1"),
                                ("D1", "D0", "vue 1 -> vue 0 suivante"),
                                ("D1", "P", "paire sortie -> rendue par Kodi"),
                                ("P", "R0", "rendue -> vue 0 recyclee"),
                                ("R0", "R1", "vue 0 -> vue 1 recyclee"),
                                ("R1", "D0", "vue 1 recyclee -> paire suivante")):
        g = gaps(first, second)
        if g:
            g.sort()
            say(f"  {text:34s} mediane={statistics.median(g):6.1f} ms  "
                f"min={g[0]:6.1f}  max={g[-1]:6.1f}  n={len(g)}")
    # Une paire rendue mais pas encore recyclee manque au decodeur.
    waiting, worst, area, last = 0, 0, 0.0, None
    for at, name in events:
        if last is not None:
            area += waiting * (at - last)
        last = at
        if name == "P":
            waiting += 1
        elif name == "R1" and waiting:
            waiting -= 1
        worst = max(worst, waiting)
    say(f"  paires en attente de recyclage     moyenne="
        f"{area / max(1.0, events[-1][0] - events[0][0]):.2f}  max={worst}")
    start = events[0][0]
    say("  debut : " + " ".join(f"{n}@{a - start:.1f}" for a, n in events[:60]))


def compare():
    """Alterne les reglages, car le debit depend aussi de la scene."""
    say("== Priorites memoire")
    table = priorities()
    if VDEC not in table:
        say("priorites non lisibles")
        return
    say("  " + "  ".join(f"{name}={w:x}/{r:x}" for name, w, r in table.values()))
    setups = {
        "origine": {},
        "VDEC prioritaire": {VDEC: 0xF},
        "VDEC prioritaire, NPU/GPU/GE2D bas": {VDEC: 0xF, NNA: 0, MALI: 0, VGE: 0},
    }
    results = {name: [] for name in setups}

    def apply(changes):
        for port, (_, w, r) in table.items():
            if port in (VDEC, MALI, VGE, NNA):
                set_priority(port, *((changes[port],) * 2 if port in changes else (w, r)))

    try:
        for turn in range(3):
            for name, changes in setups.items():
                apply(changes)
                if turn == 0 and changes:
                    now = priorities()
                    say(f"  relu avec {name} : " + "  ".join(
                        f"{now[p][0]}={now[p][1]:x}/{now[p][2]:x}" for p in changes if p in now))
                time.sleep(1)
                value = rate(RATE_SECONDS)
                if value is None:
                    say("  lecture interrompue")
                    return
                results[name].append(value)
                usage = (read(DDR + "bandwidth", "") or "").strip().splitlines()
                say(f"  {name:36s} {value:6.2f} paires/s  "
                    f"{next((u for u in usage if 'Total' in u), '')}")
    finally:
        apply({})
        restored = priorities()
        say("  priorites d'origine " + ("restaurees" if all(
            restored.get(p) == v for p, v in table.items()) else "NON restaurees, redemarrer la box"))
        for name, values in results.items():
            if values:
                say(f"  => {name:36s} moyenne {statistics.mean(values):6.2f} paires/s")


def main():
    for number in (signal.SIGTERM, signal.SIGHUP):  # session SSH fermee comprise
        signal.signal(number, lambda *_: sys.exit(1))
    say("AM9 diag " + time.strftime("%Y-%m-%d %H:%M:%S"))
    mode = (read(DDR + "mode", "") or "").strip()[:1]
    try:
        hdmi()
        if frame_count() is None:
            say("Aucun film 3D MVC en lecture : relancer pendant un film pour la suite.")
            return
        if mode and mode != "1":
            write(DDR + "mode", 1)
        say("== Decodeur")
        say("  horloge " + " ".join((read("/sys/class/vdec/clock_level", "?") or "?").split()))
        for name in ("dynamic_buf_num_margin", "view_mode", "drop_thread_hold", "drop_rate"):
            say(f"  {name}={(read(MVC + name, '?') or '?').strip()}")
        governor = read("/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "?") or "?"
        say(f"  processeur {governor.strip()}")
        trace()
        if "--sans-priorites" not in sys.argv:
            compare()
        say("== Etat final")
        say((read("/sys/class/vdec/vdec_status", "") or "").strip())
    except KeyboardInterrupt:
        say("interrompu")
    finally:
        if mode and mode != "1":
            write(DDR + "mode", mode)
        try:
            with open(REPORT, "w") as f:
                f.write("\n".join(lines) + "\n")
            print("\nRapport : " + REPORT)
        except OSError as error:
            print(f"rapport non enregistre : {error}")


if __name__ == "__main__":
    main()
