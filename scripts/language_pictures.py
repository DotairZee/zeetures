#!/usr/bin/env python3
"""Opens every window and tab of the program in a language, off screen, takes
a picture of each, and lists the text found untranslated or cut off.

  scripts/language_pictures.py --bin build/openc2e --world TESTWORLD --home SEEDHOME
      [--language de] [--size 1440x900] [--size 1024x700] [--only NAME,...]
      [--jobs 5] [--out pictures]

TESTWORLD is a world's folder and SEEDHOME a home folder with the game set up
(.openc2e); both are copied, never changed. The program must be a developer
build (OPENC2E_DEV_HOOKS). Pictures go to OUT/LANGUAGE-SIZE/NAME.jpg and what
was found to OUT/LANGUAGE-SIZE/report.txt; text that is cut off in English at
the same size, too, is left out of it (run it once with --language en).
About a minute and a half for both sizes. src/openc2e/UiTour.h has the steps.
"""
import argparse
import concurrent.futures
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

KITS = {
    "health": ["Fitness", "Drives", "Body", "Doctor"],
    "owners": ["Registration", "Photos", "Family", "Temperament", "Relationships", "Life Story"],
    "science": ["Physical", "dDNA", "Biochemistry", "Syringe"],
    "breeders": ["Reproductive", "Insemination", "Aphrodisiacs"],
    "observation": ["Details", "Popularity", "Alarms"],
    "chronicles": ["History", "Statistics"],
    "graveyard": [""],
    "mind": ["Feelings", "Choosing", "Learned", "Genes", "Places", "Words"],
    "ecology": ["Map", "Monitor", "Census", "Analyse"],
    "cryolab": [""],
    "achievements": ["This world", "All worlds"],
}


def slug(s):
    return "".join(c if c.isalnum() else "-" for c in s.lower()).strip("-")


def tours():
    """name -> (steps, needs a world, environment); a step "shot NAME" is a picture"""
    t = {}

    def add(name, steps, world=True, **env):
        t[name] = (steps, world, env)

    def kits(name, ids):
        steps = []
        for k in ids:
            for page in KITS[k]:
                steps += [f"kit {k} {page}".strip(), "wait 20", "away", f"shot {k}-{slug(page)}".rstrip("-"), "sweep", "away"]
            steps.append("kits off")
        add(name, steps)

    kits("kits-1", ["health", "science"])
    kits("kits-2", ["owners", "breeders", "observation"])
    kits("kits-3", ["mind", "chronicles", "graveyard"])
    kits("kits-4", ["ecology", "cryolab", "achievements"])
    s = ["press File", "press Preferences...", "wait 10"]
    for tab in ("World", "Creatures", "Words", "Display", "Sound", "Status Bar", "Keys", "Files", "Updates"):
        s += [f"press {tab}", "away", f"shot preferences-{slug(tab)}", "sweep", "away"]
    add("preferences", s)
    s = []
    for m in ("File", "View", "Camera", "Tools", "Creatures", "Help"):
        s += [f"press {m}", f"shot menu-{slug(m)}", "close"]
    for m, sub in (("File", "Open World"), ("File", "Sound"), ("View", "Toolbars"), ("View", "Thought Bubbles")):
        s += [f"press {m}", f"press {sub}", f"shot menu-{slug(m)}-{slug(sub)}", "close"]
    for m, item in (("File", "New World..."), ("File", "Save World As..."), ("File", "Save as Base World..."), ("File", "World Picker..."), ("File", "Export Current Creature..."),
                    ("File", "Import Creature..."), ("Camera", "Add Favourite Place..."), ("Help", "Tip of the Day"), ("Help", "Report a Crash..."), ("Help", "Record a Clip..."),
                    ("Help", "Sound Report..."), ("Help", "Help Topics"), ("View", "Creature's View"), ("Help", "About Zeetures...")):
        close = {"World Picker...": "Close", "Tip of the Day": "Close", "Report a Crash...": "Close", "Record a Clip...": "Close", "Sound Report...": "Close"}.get(item)
        s += [f"press {m}", f"press {item}", "wait 15", "away", f"shot window-{slug(item)}", "sweep", "away"]
        s += [f"press {close}"] if close else ["close"]
        if item in ("Creature's View",):
            s += [f"press {m}", f"press {item}"]
    s += ["press Help", "press About Zeetures...", "press Research behind Zeetures", "away", "shot window-citations", "close"]
    add("menus", s)
    add("tools", ["press Tools", "press Hatchery", "wait 40", "away", "shot hatchery-eggs", "sweep", "press Breeds", "away", "shot hatchery-breeds", "sweep", "away", "close"])
    add("injector", ["press Tools", "press Agent Injector", "wait 40", "away", "shot injector", "sweep", "away"])
    steps = ["Start", "Look", "Colour", "Nature", "Abilities", "Egg and voice", "Finish"]
    s = ["wait 40", "away", "shot breed-builder", "sweep", "press Step by step", "wait 20"]
    for i, name in enumerate(steps):
        s += ([f"press {name}", "wait 20"] if i else []) + ["away", f"shot breed-builder-step-{i + 1}", "sweep", "away"]
    add("breed-steps", s, OPENC2E_TEST_BREED_BUILDER="")
    s = ["wait 40", "press Step by step", "wait 20", "press Advanced...", "wait 20"]
    for tab in ("Sprites", "Genome", "Rules", "Colour", "Egg", "Voice", "Description"):
        s += [f"press {tab}", "wait 20", "away", f"shot breed-builder-{slug(tab)}", "sweep", "away"]
    s += ["press Checklist*", "wait 10", "away", "shot breed-builder-checklist", "sweep"]
    add("breed-advanced", s, OPENC2E_TEST_BREED_BUILDER="")
    add("chooser", ["wait 20", "shot world-chooser", "sweep", "away", "press New World...", "wait 10", "shot world-chooser-new", "sweep"], world=False)
    add("welcome", ["wait 20", "shot welcome", "sweep"], world=False, OPENC2E_TEST_WELCOME="ask")
    return t


def run(a, name, steps, world, env, size, out):
    home = pathlib.Path(tempfile.mkdtemp(prefix="zt-pictures-", dir=a.scratch))
    try:
        shutil.copytree(a.home / ".openc2e", home / ".openc2e", symlinks=True)
        worlds = home / ".openc2e/Creatures 2/Worlds"
        shutil.copytree(a.world, worlds / "Test", ignore=shutil.ignore_patterns("photos"))
        photos = a.world / "photos"
        if photos.is_dir():  # (a few of them are enough)
            (worlds / "Test/photos").mkdir()
            for p in sorted(photos.iterdir())[:40]:
                if p.is_file():
                    shutil.copy(p, worlds / "Test/photos")
        shots, lines = [], []
        for s in steps:
            if s.startswith("shot "):
                shots.append(s[5:])
                s = f"shot {home}/{s[5:]}.bmp"
            lines.append(s)
        (home / "tour.txt").write_text("\n".join(lines + ["quit"]) + "\n")
        e = dict(os.environ, HOME=str(home), SDL_VIDEODRIVER="offscreen", SDL_VIDEO_DRIVER="offscreen", SDL_AUDIODRIVER="dummy", OPENC2E_NO_BREED_PACKS="1",
                 OPENC2E_WINDOW_SIZE=size, OPENC2E_LANGUAGE=a.language, OPENC2E_LANGUAGE_LOG=str(home / "language.txt"), OPENC2E_UI_TOUR=str(home / "tour.txt"), OPENC2E_OPEN_KITS="none", **env)
        cmd = [str(a.bin)] + (["--world", "Test", "--no-world-chooser"] if world else [])
        try:
            r = subprocess.run(cmd, env=e, cwd=home, capture_output=True, timeout=a.timeout)
            log, code = r.stdout + r.stderr, r.returncode
        except subprocess.TimeoutExpired as x:
            log, code = (x.stdout or b"") + b"\n* Tour: ran out of time\n", -1
        log = log.decode(errors="replace")
        notes = [l for l in log.splitlines() if l.startswith("* Tour: ") and "steps from" not in l and l != "* Tour: done"]
        if code:
            notes.append(f"ended with {code}: " + " / ".join(log.splitlines()[-3:]))
        for s in shots:
            bmp = home / (s + ".bmp")
            if bmp.exists():
                subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(bmp), "-q:v", "2", str(out / (s + ".jpg"))], check=True)
            else:
                notes.append(f"no picture of {s}")
        found = home / "language.txt"
        return name, notes, found.read_text(errors="replace").splitlines() if found.exists() else []
    finally:
        shutil.rmtree(home, ignore_errors=True)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--bin", type=pathlib.Path, required=True)
    p.add_argument("--world", type=pathlib.Path, required=True)
    p.add_argument("--home", type=pathlib.Path, required=True)
    p.add_argument("--language", default="de")
    p.add_argument("--size", action="append")
    p.add_argument("--only")
    p.add_argument("--jobs", type=int, default=5)
    p.add_argument("--timeout", type=int, default=150)
    p.add_argument("--scratch", default=None)
    p.add_argument("--out", type=pathlib.Path, default=pathlib.Path("pictures"))
    a = p.parse_args()
    a.bin, a.world, a.home = a.bin.resolve(), a.world.resolve(), a.home.resolve()
    which = {k: v for k, v in tours().items() if not a.only or k in a.only.split(",")}
    bad = 0
    code = pathlib.Path(a.language).stem
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        jobs = []
        for size in a.size or ["1440x900", "1024x700"]:
            out = a.out / f"{code}-{size}"
            out.mkdir(parents=True, exist_ok=True)
            jobs.append((size, out, [pool.submit(run, a, n, s, w, e, size, out) for n, (s, w, e) in which.items()]))
        for size, out, fs in jobs:
            found = set()
            for f in fs:
                name, notes, lines = f.result()
                found.update(lines)
                for n in notes:
                    print(f"{size} {name}: {n}")
                    bad += 1
            known = set()
            english = a.out / f"en-{size}/found.txt"
            if code != "en" and english.exists():
                known = {"\t".join(l.split("\t")[:3]) for l in english.read_text().splitlines()}
            before = out / "found.txt"
            if a.only and before.exists():
                found |= set(before.read_text().splitlines())
            before.write_text("\n".join(sorted(found)) + "\n")
            mine = sorted(l for l in found if "\t".join(l.split("\t")[:3]) not in known)
            (out / "report.txt").write_text("\n".join(mine) + "\n")
            missing, cut = sum(l.startswith("missing") for l in mine), sum(l.startswith("cut") for l in mine)
            print(f"{size}: {len(list(out.glob('*.jpg')))} pictures, {missing} texts not (all) translated, {cut} cut off: {out}/report.txt")
            bad += cut
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
