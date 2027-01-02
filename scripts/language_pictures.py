#!/usr/bin/env python3
"""Opens every window and tab of the program in a language, off screen, takes
a picture of each, and lists the text found untranslated, cut off, or wrapped
with one or two letters on a line that is not its last ("narrow") or a word
broken for want of room ("broken").

  scripts/language_pictures.py --bin build/openc2e --world TESTWORLD --home SEEDHOME
      [--language de] [--size 1440x900] [--size 1024x700] [--only NAME,...]
      [--jobs 6] [--out pictures]

TESTWORLD is a world's folder and SEEDHOME a home folder with the game set up
(.openc2e); both are copied, never changed. The program must be a developer
build (OPENC2E_DEV_HOOKS). Pictures go to OUT/LANGUAGE-SIZE/NAME.jpg and what
was found to OUT/LANGUAGE-SIZE/report.txt; text that is cut off in English at
the same size, too, is left out of it (run it once with --language en) and
listed in english-too.txt; "cut too" is a text whose English would not fit
in the same room, though it is another text there.
About a minute and a half for each size. src/openc2e/UiTour.h has the steps.
"""
import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time

import languages

languages.LANGS = pathlib.Path(__file__).resolve().parent.parent / "data/languages"  # (from any folder)

KITS = {
    "health": ["Fitness", "Drives", "Body", "Doctor"],
    "owners": ["Registration", "Photos", "Family", "Temperament", "Relationships", "Life Story"],
    "science": ["Physical", "dDNA", "Biochemistry", "Syringe"],
    "breeders": ["Reproductive", "Insemination", "Aphrodisiacs"],
    "observation": ["Details", "Popularity", "Alarms"],
    "chronicles": ["History", "Statistics"],
    "graveyard": [""],
    "mind": ["Feelings", "Choosing", "Learned", "Genes", "Places", "Words"],
    "ecology": ["Map", "Monitor", "Census", "Generations", "Analyse"],
    "cryolab": [""],
    "achievements": ["This world", "All worlds"],
}


# (the list of research stays in English)
ENGLISH_WINDOWS = [["Research behind Zeetures"]]

# of the Help's topics, these: the longest titles, lists, and steps, and a search
HELP = ["Welcome", "Keys and mouse", "Preferences", "The hand", "Words and languages", "Quirks", "Pheromone Guide", "Grendel and ettin personalities", "Breed Builder Tutorial", "Food and hunger|ei"]

# files, monikers, and names, which are in no language
NAMES = re.compile(r"/\S+|\S+\.(gen|s16|sfc)|[0-9][A-Z]{3}|\S+  \(\S+\)  \*")


def slug(s):
    return "".join(c if c.isalnum() else "-" for c in s.lower()).strip("-")


def tours():
    """name -> (steps, needs a world, environment); a step "shot NAME" is a picture"""
    t = {}

    def add(name, steps, world=True, **env):
        t[name] = (steps, world, env)

    # the kits, a few at a time (a world takes longer to load than to look at)
    for some in (("health", "graveyard"), ("science",), ("owners", "achievements"), ("breeders", "observation"), ("chronicles",), ("mind",), ("ecology",)):
        s = []
        for k in some:
            for page in KITS[k]:
                # (Chronicles counts all its records again for each frame)
                s += [f"kit {k} {page}".strip(), "wait 20", "away", f"shot {k}-{slug(page)}".rstrip("-"), "sweep 40" if k == "chronicles" else "sweep", "away"]
        if "observation" in some:
            s += ["press Add an alarm", "wait 60", "away", "shot observation-alarm-row", "sweep", "away"]
        add("kit-" + "-".join(some), s)
    # (the bag: with things in it, if the world has them)
    add("kit-bag", [x for v in ("Tiles", "Small tiles", "List", "Space") for x in (["kit bag Things", "wait 20", f"press {v}", "wait 10", "away", f"shot bag-{slug(v)}", "sweep", "away"])]
        + ["kit bag Sets", "wait 20", "away", "shot bag-sets", "sweep", "away"])
    # (an order, and what the creature makes of it; the page says so for two minutes)
    add("mind-told", ["wait 20", "say push", "wait 90", "kit mind Choosing", "wait 20", "away", "shot mind-told", "sweep", "away"])
    # (a tickle and a slap, what each is taken to be for, and the marks in the lists)
    add("mind-touched", ["wait 60", "tickle", "wait 60", "kit mind Choosing", "wait 20", "away", "shot mind-tickled", "sweep", "away", "slap", "wait 400", "away", "shot mind-slapped", "sweep", "away",
                         "kit mind Learned", "wait 20", "away", "shot mind-learned-touched", "sweep", "away"])
    add("kit-cryolab", ["freeze", "kit cryolab", "wait 40", "away", "shot cryolab", "sweep", "away"])
    tabs = ("World", "Creatures", "Words", "Display", "Sound", "Status Bar", "Keys", "Files", "Updates")
    s = ["press File", "press Preferences...", "wait 10"]
    for tab in tabs:
        s += [f"press {tab}", "away", f"shot preferences-{slug(tab)}", "sweep", "away"]
        if tab == "World":  # (its lower half)
            s += ["hover Open Test at launch", "wheel 40", "wait 10", "away", "shot preferences-world-2", "sweep", "away"]
    add("preferences", s)
    add("words-list", ["press File", "press Preferences...", "wait 10", "press Words", "wait 10", "press Load words from...", "hover English, from the game", "wheel 2", "shot words-list", "wheel 30", "shot words-list-end"])
    s = []
    for m in ("File", "View", "Camera", "Tools", "Creatures", "Help"):
        s += [f"press {m}", f"shot menu-{slug(m)}", "close"]
    for m, sub in (("File", "Open World"), ("File", "Sound"), ("View", "Toolbars"), ("View", "Thought Bubbles")):
        s += [f"press {m}", f"press {sub}", "wait 10", f"shot menu-{slug(m)}-{slug(sub)}", "close"]
    add("menus", s)
    add("bars", ["away", "shot bars", "sweep MainMenuBar", "sweep Statusbar", "away"])

    def windows(name, items):
        s = []
        for m, item, how in items:
            s += [f"press {m}", f"press {item}", "wait 15", "away", f"shot window-{slug(item)}", "sweep", "away", how]
        add(name, s)
    windows("windows-1", [("File", "New World...", "close"), ("File", "Save World As...", "close"), ("File", "Save as Base World...", "close"), ("File", "World Picker...", "x"),
                          ("File", "Export Current Creature...", "close"), ("Camera", "Add Favourite Place...", "close")])
    windows("windows-2", [("Help", "Tip of the Day", "x"), ("Help", "Report a Crash...", "x"), ("Help", "Record a Clip...", "x"), ("Help", "Sound Report...", "x"),
                          ("Help", "Help Topics", "x"), ("View", "Creature's View", "x"), ("Help", "About Zeetures...", "close")])
    add("hatchery", ["press Tools", "press Hatchery", "wait 40", "away", "shot hatchery-eggs", "sweep", "press Breeds", "away", "shot hatchery-breeds", "sweep", "away"])
    add("injector", ["press Tools", "press Agent Injector", "wait 40", "away", "shot injector", "sweep", "away"])
    add("breed-start", ["wait 40", "away", "shot breed-builder", "sweep"], OPENC2E_TEST_BREED_BUILDER=";;;;wizard:0")
    steps = ("Start", "Look", "Colour", "Nature", "Abilities", "Egg and voice", "Finish")
    for i, some in enumerate((steps[:4], steps[4:])):
        s = ["wait 40"]
        for name in some:
            s += [f"press {name}", "wait 20", "away", f"shot breed-builder-step-{steps.index(name) + 1}", "sweep", "away"]
        add(f"breed-steps-{i + 1}", s, OPENC2E_TEST_BREED_BUILDER="Test;;;;wizard:1")
    add("breed-draw", ["wait 40", "press Start", "wait 20", "press Draw them yourself", "wait 20", "press Look", "wait 20", "away", "shot breed-builder-draw", "sweep", "away", "press Front", "wait 20", "away", "shot breed-builder-draw-front"], OPENC2E_TEST_BREED_BUILDER="Test;;;;wizard:1")
    add("breed-sheet", ["wait 40", "press Sprites", "wait 20", "press Sprite sheet", "wait 40", "away", "shot breed-builder-sprite-sheet", "sweep", "away"], OPENC2E_TEST_BREED_BUILDER="Test;;;;")
    tabs = ("Sprites", "Genome", "Rules", "Colour", "Egg", "Voice", "Description")
    for i, some in enumerate((tabs[:3], tabs[3:])):
        s = ["wait 40"]
        for tab in some:
            s += [f"press {tab}", "wait 20", "away", f"shot breed-builder-{slug(tab)}", "sweep", "away"]
        add(f"breed-advanced-{i + 1}", s, OPENC2E_TEST_BREED_BUILDER="Test;;;;")
    add("breed-checklist", ["wait 40", "away", "shot breed-builder-checklist", "sweep"], OPENC2E_TEST_BREED_BUILDER="Test;;;;checklist")
    add("breed-export", ["wait 40", "away", "shot breed-builder-export", "sweep"], OPENC2E_TEST_BREED_BUILDER="Test;;;;exportwindow")
    add("breed-tutorial", ["wait 40", "away", "shot breed-builder-tutorial"], OPENC2E_TEST_BREED_BUILDER="Test;;;;lesson:1/1")
    # questions
    add("questions", ["press File", "press Preferences...", "wait 10", "press World", "press Copy to...", "wait 5", "shot question-copy-preferences-list", "press Full", "wait 8",
                      "shot question-copy-preferences", "press Cancel", "press Files", "folder /tmp", "wait 10", "shot question-move-files", "sweep", "press Cancel",
                      "press Updates", "press Check for updates now", "wait 60", "shot window-update", "sweep", "close"])
    add("picker-protect", ["press File", "press World Picker...", "wait 10", "shot window-world-picker-protect", "sweep"], OPENC2E_TEST_PICKER_ASK="protect")
    add("picker-delete", ["press File", "press World Picker...", "wait 10", "shot window-world-picker-delete", "sweep"], OPENC2E_TEST_PICKER_ASK="delete")
    add("chooser", ["wait 20", "shot world-chooser", "sweep", "away", "press New World...", "wait 10", "shot world-chooser-new", "sweep"], world=False)
    # (what the first window asks; a world with a password; one with a long name)
    add("chooser-protect", ["wait 20", "shot world-chooser-protect", "sweep", "away", "type secret", "wait 5", "key tab", "wait 5", "type secret", "wait 5", "key enter", "wait 20",
                            "shot world-chooser-protected", "sweep", "away", "press Unprotect...", "wait 10", "shot world-chooser-unprotect", "press Delete...", "wait 10", "shot world-chooser-delete-protected", "sweep"],
        world=False, OPENC2E_TEST_CHOOSER_ASK="protect")
    add("chooser-copy", ["wait 20", "shot world-chooser-copy", "type The Long Garden of Norns by the Western Sea", "wait 5", "key enter", "wait 30", "press Delete...", "wait 10", "shot world-chooser-delete-long", "sweep"],
        world=False, OPENC2E_TEST_CHOOSER_ASK="copy")
    add("chooser-delete", ["wait 20", "shot world-chooser-delete", "sweep"], world=False, OPENC2E_TEST_CHOOSER_ASK="delete")
    # (a key that cannot be a shortcut, and what the list says of it)
    add("keys-note", ["press File", "press Preferences...", "wait 10", "press Keys", "wait 10", "hover Action", "wheel 60", "wait 10", "press Add a shortcut", "wait 10", "shot preferences-keys-add",
                      "key comma", "wait 10", "shot preferences-keys-refused", "sweep"])
    add("welcome", ["wait 20", "shot welcome", "sweep"], world=False, OPENC2E_TEST_WELCOME="ask", OPENC2E_TEST_ASK_LANGUAGE="{language} {home}/first-language.bmp")
    add("help", [s for t in HELP for s in ("help " + t, "wait 10", "away", "shot help-" + re.sub(r"\W+", "-", t.lower()))] + ["sweep"])
    return t


def run(a, name, steps, world, env, size, out):
    begun = time.time()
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
        # (a player who has earned the Cryolab: its choice in Preferences shows only then)
        with (home / ".openc2e/Creatures 2/settings.txt").open("a") as f:
            f.write("cryolab-earned 1\ncryolab-everywhere 0\n")
        if not world:  # (no world opens by itself)
            f = home / ".openc2e/Creatures 2/settings.txt"
            f.write_text("".join(l for l in f.read_text().splitlines(True) if not l.startswith("default-world")))
        # (a new version, for the update window: no download, nothing asked of the net)
        (home / "zeetures-update.txt").write_text("version 99.0.0\n" + "".join(f"file {n} 52428800 {'0' * 64}\n" for n in ("Zeetures-x86_64.AppImage", "Zeetures-Setup.exe", "Zeetures-macOS.dmg")))
        if name == "questions":
            env = dict(env, OPENC2E_UPDATE_URL=f"file://{home}/")
        if a.texts:  # (what is drawn, and where, and no tips: to compare two builds)
            env = dict(env, OPENC2E_UI_TOUR_TEXTS="1")
        env = {k: v.replace("{home}", str(home)).replace("{language}", a.language) for k, v in env.items()}
        shots, lines = ["first-language"] if "OPENC2E_TEST_ASK_LANGUAGE" in env else [], []
        for s in steps:
            if a.texts and s.startswith("sweep"):
                continue
            if s.startswith("shot "):
                shots.append(s[5:])
                s = f"shot {home}/{s[5:]}.bmp"
            lines.append(s)
        (home / "tour.txt").write_text("\n".join(lines + ["quit"]) + "\n")
        e = dict(os.environ, HOME=str(home), SDL_VIDEODRIVER="offscreen", SDL_VIDEO_DRIVER="offscreen", SDL_AUDIODRIVER="dummy", OPENC2E_NO_BREED_PACKS="1",
                 OPENC2E_WINDOW_SIZE=size, OPENC2E_LANGUAGE=a.language, OPENC2E_LANGUAGE_LOG=str(home / "language.txt"), OPENC2E_UI_TOUR=str(home / "tour.txt"), OPENC2E_OPEN_KITS="none", LP_NUM_THREADS="1", **env)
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
        for l in log.splitlines():  # (where the windows are in each picture)
            if l.startswith("* Tour picture: "):
                file, *at = l[16:].rsplit(None, 4)
                (out / "places").mkdir(exist_ok=True)
                (out / "places" / (pathlib.Path(file).stem + ".txt")).write_text(" ".join(at) + "\n")
        for s in shots:
            bmp = home / (s + ".bmp")
            words = home / (s + ".bmp.txt")
            if words.exists():
                (out / "texts").mkdir(exist_ok=True)
                shutil.copy(words, out / "texts" / (s + ".txt"))
            if bmp.exists():
                subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(bmp), "-q:v", "2", str(out / (s + ".jpg"))], check=True)
            else:
                notes.append(f"no picture of {s}")
        found = home / "language.txt"
        if a.times:
            notes.append(f"{time.time() - begun:.0f} s")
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
    p.add_argument("--jobs", type=int, default=6)
    p.add_argument("--timeout", type=int, default=150)
    p.add_argument("--times", action="store_true", help="how long each part took")
    p.add_argument("--texts", action="store_true", help="write every text drawn and its place too, and look at no tips")
    p.add_argument("--scratch", default=None)
    p.add_argument("--out", type=pathlib.Path, default=pathlib.Path("pictures"))
    a = p.parse_args()
    a.bin, a.world, a.home = a.bin.resolve(), a.world.resolve(), a.home.resolve()
    which = {k: v for k, v in tours().items() if not a.only or k in a.only.split(",")}
    bad = 0
    code = pathlib.Path(a.language).stem
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        jobs = []
        # (the longest first)
        order = sorted(which.items(), key=lambda t: -sum(6 if s == "sweep" else 1 for s in t[1][0]) - 30 * ("chronicles" in t[0]))
        for size in a.size or ["1440x900", "1024x700"]:
            out = a.out / f"{code}-{size}"
            out.mkdir(parents=True, exist_ok=True)
            jobs.append((size, out, [pool.submit(run, a, n, s, w, e, size, out) for n, (s, w, e) in order]))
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
                # (cut off in English too: the same button, in its own words)
                texts = {(w, x): y for w, x, y in languages.read_language(code)[0]}
                for l in list(known):
                    kind, window, text = (l.split("\t") + ["", ""])[:3]
                    if kind.startswith("cut") and (theirs := texts.get((window, text)) or texts.get(("", text))):
                        known |= {f"cut\t{window}\t{theirs}", f"cut too\t{window}\t{theirs}"}
            before = out / "found.txt"
            if a.only and before.exists():
                found |= set(before.read_text().splitlines())
            before.write_text("\n".join(sorted(found)) + "\n")
            mine = sorted(l for l in found if len(l.split("\t")) > 2 and "\t".join(l.split("\t")[:3]) not in known and l.split("\t")[1:2] not in ENGLISH_WINDOWS and not NAMES.fullmatch(l.split("\t")[2]))
            (out / "report.txt").write_text("\n".join(mine) + "\n")
            too = sorted(l for l in found if l.startswith(("cut", "broken")) and l not in mine)
            (out / "english-too.txt").write_text("\n".join(too) + "\n")
            missing, cut, narrow, broken = (sum(l.startswith(k) for l in mine) for k in ("missing", "cut", "narrow", "broken"))
            print(f"{size}: {len(list(out.glob('*.jpg')))} pictures, {missing} texts not (all) translated, {cut} cut off, {narrow} with a line of one or two letters, {broken} with a word broken, {len(too)} more as in English: {out}/report.txt")
            bad += cut + broken  # (a short word alone on a line may be right, where the next is long: look at those)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
