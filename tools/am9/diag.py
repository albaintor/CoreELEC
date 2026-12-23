#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Diagnostic du decodeur MVC de l'AM9 Pro, a lancer pendant la lecture d'un film 3D.

Sans option, le decodeur n'est pas modifie. Avec --essais, deux reglages du decodeur
H.264 recent sont essayes en direct puis retires. Au pire le film se fige : le relancer
reinitialise le decodeur.
Usage : python3 diag.py [--essais]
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
DEBUG = "/sys/class/vdec/debug"
SECONDS = float(os.environ.get("AM9_SECONDS", "4"))
POWER_CTL_VLD, IQIDCT_CONTROL = 0x0C08, 0x0E0E
REGISTERS = {
    "POWER_CTL_VLD": POWER_CTL_VLD, "IQIDCT_CONTROL": IQIDCT_CONTROL,
    "DCAC_DDR_BYTE64_CTL": 0x0E1D, "MDEC_PIC_DC_CTRL": 0x098E, "MDEC_PIC_DC_MUX_CTRL": 0x098D,
    "MDEC_PIC_DC_THRESH": 0x09B8, "MC_CTRL1": 0x090B, "GCLK_EN": 0x0983, "DOS_GCLK_EN0": 0x3F01,
    "DOS_VDEC_MCRCC_STALL_CTRL": 0x3F40, "VLD_DECODE_CONTROL": 0x0C18,
}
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
    say("48 Hz annonce : " + (", ".join(offered) or "NON"))
    sink = re.search(r"Rx Product Name:\s*(.+)", edid)
    say("appareil HDMI : " + (sink.group(1).strip() if sink else "inconnu"))


class Kernel:
    """Messages du noyau posterieurs a l'ouverture, avec leur horodatage en ms."""

    def __init__(self):
        self.log = os.open(ROOT + "/dev/kmsg", os.O_RDONLY | os.O_NONBLOCK)
        os.lseek(self.log, 0, os.SEEK_END)
        self.printk = (read("/proc/sys/kernel/printk") or "").split()
        if self.printk:
            write("/proc/sys/kernel/printk", "1")  # pas de copie sur le port serie

    def close(self):
        if self.printk:
            write("/proc/sys/kernel/printk", self.printk[0])
        os.close(self.log)

    def messages(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            try:
                record = os.read(self.log, 8192).decode(errors="replace")
            except BlockingIOError:
                time.sleep(0.005)
                continue
            except BrokenPipeError:  # messages perdus, reprendre au suivant
                yield None, ""
                continue
            head, _, text = record.partition(";")
            fields = head.split(",")
            if len(fields) > 2 and fields[2].isdigit():
                yield int(fields[2]) / 1000.0, text

    def register(self, address):
        if not write(DEBUG, f"rd {address:x}"):
            return None
        for _, text in self.messages(0.5):
            found = re.search(r"READ_VREG\(0x([0-9a-f]+)\) = 0x([0-9a-f]+)", text)
            if found and int(found.group(1), 16) == address:
                return int(found.group(2), 16)
        return None

    def events(self, seconds):
        """D = vue decodee, P = paire rendue par Kodi, R = vue recyclee."""
        old = (read(MVC + "dbg_mode") or "").strip()
        out = []
        if not old:
            return out
        try:
            write(MVC + "dbg_mode", 0x301)
            for at, text in self.messages(seconds):
                shown = re.search(r"frame ready - View : (\d+)", text)
                if at is None:
                    out.append((None, "perte"))
                elif shown:
                    out.append((at, "D" + shown.group(1)))
                elif "valid: dirty_frame_num is @@@" in text:
                    out.append((at, "P"))
                elif "round 0:" in text:
                    out.append((at, "R0"))
                elif "round 1:" in text:
                    out.append((at, "R1"))
        finally:
            write(MVC + "dbg_mode", old)
        return out


def clocks():
    say("== Horloges mesurees")
    for path in ("/sys/kernel/debug/meson-clk-msr/measure_summary", "/dev/measure_summary"):
        text = read(path)
        if text:
            break
    wanted = [l.strip() for l in (text or "").splitlines() if re.search(r"vdec|mali_clk|nna|npu|ddr", l)]
    for line in wanted or ["mesure indisponible"]:
        say("  " + line)
    for line in (read("/sys/kernel/debug/clk/clk_summary", "") or "").splitlines():
        if "vdec" in line:
            say("  " + " ".join(line.split()))


def registers(kernel):
    say("== Registres")
    for name, address in REGISTERS.items():
        value = kernel.register(address)
        say(f"  {name:26s} " + ("illisible" if value is None else f"{value:#010x}"))
    # Le cache des references change a chaque image s'il est pilote par le micro-code.
    samples = [tuple(kernel.register(a) for a in (0x0980, 0x0981, 0x0982)) for _ in range(12)]
    say("  MCRCC_CTL1/2/3 : " + " ".join(
        "/".join("?" if v is None else f"{v:x}" for v in t) for t in dict.fromkeys(samples)))


def decoding(events):
    """Duree entre deux vues sorties : le temps de decodage quand Kodi attend."""
    views = [(at, name) for at, name in events if at is not None and name[0] == "D"]
    return sorted(b[0] - a[0] for a, b in zip(views, views[1:]))


def summary(events):
    times = decoding(events)
    if len(times) < 10:
        return None
    pick = lambda share: times[int(share * (len(times) - 1))]
    return (f"{500.0 / statistics.mean(times):6.2f} paires/s  par vue : moyenne="
            f"{statistics.mean(times):5.1f} ms  10%={pick(.1):5.1f}  mediane={pick(.5):5.1f}  90%={pick(.9):5.1f}")


def timeline(kernel):
    say("== Chronologie du decodeur")
    events = kernel.events(SECONDS)
    text = summary(events)
    if text is None:
        say("  trop peu d'images : le film doit etre en lecture, en 3D, sans pause")
        return False
    say("  " + text)
    shown = [(at, n) for at, n in events if at is not None and n[0] == "D"][:60]
    say("  vues : " + " ".join(f"{b[0] - a[0]:.0f}" for a, b in zip(shown, shown[1:])))
    return True


def trial(kernel, label, address, bit):
    """Retire un bit par alternance, car le debit depend aussi de la scene."""
    def assign(on):
        # Le micro-code peut modifier le reste du registre : relire avant d'ecrire.
        now = kernel.register(address)
        if now is not None:
            write(DEBUG, f"wr {address:x} {now | bit if on else now & ~bit:x}")
        return kernel.register(address)

    original = kernel.register(address)
    if original is None or not original & bit:
        say(f"  {label} : " + ("registre illisible" if original is None else "deja en place"))
        return True
    alive = True
    try:
        for on in (True, False) * 3:
            now = assign(on)
            text = summary(kernel.events(SECONDS))
            ignored = now is not None and bool(now & bit) != on
            say(f"  {'origine' if on else label:28s} " + (text or "DECODEUR ARRETE")
                + ("  (ecriture sans effet)" if ignored else ""))
            if text is None:
                alive = False
                break
    finally:
        assign(True)
    if not alive:
        say("  relancer le film, qui reinitialise le decodeur")
    return alive


def main():
    for number in (signal.SIGTERM, signal.SIGHUP):  # session SSH fermee comprise
        signal.signal(number, lambda *_: sys.exit(1))
    say("AM9 diag version 2 " + time.strftime("%Y-%m-%d %H:%M:%S"))
    kernel = None
    try:
        hdmi()
        if frame_count() is None:
            say("Aucun film 3D MVC en lecture : relancer pendant un film pour la suite.")
            return
        say("== Decodeur")
        say("  horloge " + " ".join((read("/sys/class/vdec/clock_level", "?") or "?").split()))
        usage = (read(DDR + "bandwidth", "") or "").splitlines()
        say("  memoire " + next((u for u in usage if "Total" in u), "non mesuree"))
        clocks()
        kernel = Kernel()
        registers(kernel)
        if timeline(kernel) and "--essais" in sys.argv:
            say("== Essais (environ une minute)")
            if trial(kernel, "CABAC 2 bits par cycle", POWER_CTL_VLD, 1 << 10):
                trial(kernel, "cache de lecture DCAC", IQIDCT_CONTROL, 1 << 16)
            say("  valeurs d'origine remises")
        say("== Etat final")
        say((read("/sys/class/vdec/vdec_status", "") or "").strip())
    except KeyboardInterrupt:
        say("interrompu")
    finally:
        if kernel:
            kernel.close()
        try:
            with open(REPORT, "w") as f:
                f.write("\n".join(lines) + "\n")
            print("\n=== FIN. Tout copier jusqu'ici, ou envoyer " + REPORT)
        except OSError as error:
            print(f"rapport non enregistre : {error}")


if __name__ == "__main__":
    main()
