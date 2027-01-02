#!/usr/bin/env python3
"""The program's own text in other languages (src/openc2e/UiLanguage.h).

    languages.py collect          list the English in the source, into
                                  scripts/languages/english.txt
    languages.py check [CODE...]  each language against the English: entries
                                  missing or no longer used, and places
                                  ({1}) that do not match (exit 1 if any)
    languages.py todo CODE [DIR]  what CODE lacks, numbered, in files of about
                                  400 texts, for a translator
    languages.py add CODE FILE... put a translator's answers ("NUMBER<tab>
                                  TRANSLATION", with the todo files beside
                                  them) into data/languages/CODE.txt
    languages.py todo CODE DIR --names
                                  only the names of buttons, tabs, and such that
                                  other texts mention: to be settled first (they
                                  stand in the other files as hints)
    languages.py answers CODE FILE... [--help-texts]
                                  what is wrong with a translator's answers
    languages.py same CODE [--help-texts]
                                  things that one text names otherwise than
                                  another (to be read by a person)
    languages.py breaks th        mark the ends of words (Thai shows none)
    languages.py tidy CODE        take out what the program no longer says
    languages.py helptodo CODE DIR, helpadd CODE FILE...
                                  the same as "todo" and "add", for the Help
                                  (data/help/help-topics.md and help-CODE.txt)
    languages.py report LOG...    what OPENC2E_LANGUAGE_LOG wrote, sorted
                                  (exit 1 if any text was cut off)

"collect" reads the C++ as text: every string literal that may be shown,
with what is joined to it. fmt::format("{} eggs", n) and "Eggs of " + name
become "{1} eggs" and "Eggs of {1=}"; choices between literals inside one
("egg" or "eggs") become a text each, so that a translator always has whole
sentences. Run it after merging newer work, then "todo" for what is new.
Text that is collected but never shown costs nothing but a translator's
time: scripts/languages/not-shown.txt lists such texts, to be left out.
What the script cannot see (single words in tables, phrases put together
from pieces) is written by hand in scripts/languages/by-hand.txt; the
pictures' report (scripts/language_pictures.py) shows what is still missing.
After merging newer work, for each language:
    languages.py collect; languages.py todo de; (translate); languages.py add de
    ANSWERS; languages.py check; then build and run language_pictures.py
and look at the pictures of the windows that changed. A text whose English was
reworded counts as new; "tidy" takes the old one out.
A new language is a new file in data/languages, begun by "todo" and "add".
Run from the repository's top folder. Nothing here needs more than Python.
"""
import argparse
import ctypes
import functools
import itertools
import os
import pathlib
import re
import signal
import struct
import sys
import zlib

HERE = pathlib.Path("scripts/languages")
ENGLISH = HERE / "english.txt"
NOT_SHOWN = HERE / "not-shown.txt"
BY_HAND = HERE / "by-hand.txt"
LANGS = pathlib.Path("data/languages")
HELP = pathlib.Path("data/help")

# files with nothing the player sees (or only in logs)
SKIP_DIRS = ("src/tools/", "src/openc2e/tests/", "src/openc2e/caos/", "src/fileformats/", "src/libmngmusic/", "src/openc2e/net/",
             "src/openc2e/madeart/", "src/common/", "src/sdlbackend/")
SKIP_FILES = {"SFCFile.cpp", "caosScript.cpp", "caosVM.cpp", "caosparser.cpp", "caosValue.cpp", "dialect.cpp", "Catalogue.cpp",
              "bytecode.cpp", "CreatureGrapher.cpp", "BrainViewer.cpp", "PathResolver.cpp", "MainMenu.cpp", "prayManager.cpp",
              "UiLanguage.cpp", "UiLanguageCatalogue.cpp", "UiTour.cpp", "BreedBuilderRules.inc", "MusicManager.cpp", "PixelText.cpp", "Port.cpp"}

# calls whose arguments are never shown
SKIP_CALLS = set("""fmt::print print printf fprintf sscanf fscanf devenv getenv std::getenv readPlayerSetting writePlayerSetting forgetPlayerSetting
readSetting writeSetting writeFlag readFlag strcmp std::strcmp strncmp std::strncmp strstr std::strstr strchr std::strchr strrchr
ImGui::PushID ImGui::GetID ImGui::BeginTable ImGui::BeginChild ImGui::BeginTabBar ImGui::FindWindowByName ImGui::ColorButton
ImGui::InvisibleButton ImGui::ImageButton ImHashStr ImGui::SetWindowFocus EmbeddedFile EmbeddedAddition EmbeddedWordList EmbeddedLanguage Additions::text
KitPicture KitSprites KitPartSprites GetTextureFromExeFile LoadImageWithTransparentTopLeft findMainDirectoryFile findMainDirectoryFiles
rfind find find_first_of find_last_of find_first_not_of find_last_not_of starts_with ends_with contains count erase at compare
static_assert assert abort catalogue.getAgentName getAgentName std::regex regex_match std::regex_replace
Heredity::copies Heredity::strength Heredity::findLocus Heredity::shownNames Heredity::carriedNames ImGui::IsPopupOpen
OpenC2Kit OpenC2KitAt OpenHelp OpenHelpAt KitHelpSign MoveC2KitTo award Achievements::award FileDialogs::open_ ShortcutText shortcutKey
KitBeginCard snprintf_ strftime std::fopen fopen caosScript runScript runCaos getline iequals ::iequals istarts_with appendf buf->appendf TakeKitPage
ImGui::BeginPopup ImGui::BeginPopupContextItem ImGui::BeginPopupContextWindow executeCaos parse_caos throw_ Exception creaturesException caosException
fail_log logLine note_log std::runtime_error DLOG""".split())
# methods that end a chain, by their last name
SKIP_METHODS = set("""rfind find find_first_of find_last_of find_first_not_of find_last_not_of starts_with ends_with contains count erase compare""".split())
# calls whose first argument is an id, the rest shown
FIRST_IS_ID = set("KitStatTile".split())
# calls that show their arguments whatever they look like (single lowercase words, too)
FORMATS = {"fmt::format": 0, "ImGui::Text": 0, "ImGui::TextWrapped": 0, "ImGui::TextDisabled": 0, "ImGui::BulletText": 0, "ImGui::TextColored": 1,
           "ImGuiUtils::SetTooltip": 0, "SetTooltip": 0, "ImGui::SetTooltip": 0, "KitNote": 0, "KitNoteColored": 1, "ImGui::LabelText": 1,
           "ImGui::SetItemTooltip": 0, "Note": 0, "snprintf": 2, "slide": 3, "ImGui::TreeNode": 1, "format": 0, "fmt::sprintf": 0,
           "Openc2eImgui::KitNote": 0, "Tip": 0, "tip": 0, "Wrapped": 0, "say": 0}

# what is filled in as it stands: names the player or the game gave
AS_IS = re.compile(r"""(?x) (?: \b(?:\w*[fF]ile\w* | \w*[fF]older\w* | \w*[pP]ath\w* | dir | currentworld | world\w*[nN]ame | moniker\w* | mon | author | url | typed | version)\b(?!\() |
    SDL_GetError | what\(\) | \.string\(\) | KitCreatureName | getMoniker | currentworld | currentName )""")
PRINTF = re.compile(r"%(?:%|[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|z|j|t)?([diouxXeEfFgGcsp]))")
FMT = re.compile(r"\{\{|\}\}|\{(\d*)(?::([^{}]*))?\}")

TOKEN = re.compile(r"""
    (?P<ws>\s+) | (?P<comment>//[^\n]*(?:\\\n[^\n]*)*|/\*.*?\*/) |
    (?P<raw>(?:u8|u|U|L)?R"(?P<delim>[^()\\\s]{0,16})\(.*?\)(?P=delim)") |
    (?P<str>(?:u8|u|U|L)?"(?:\\.|[^"\\\n])*") | (?P<chr>'(?:\\.|[^'\\\n])+') |
    (?P<num>\.?\d(?:[\w.']|(?<=[eEpP])[+-])*) | (?P<id>[A-Za-z_]\w*(?:\s*::\s*~?[A-Za-z_]\w*)*|::[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*) |
    (?P<op>->\*?|<<=|>>=|<=>|\+\+|--|&&|\|\||[-+*/%&|^=!<>]=|<<|>>|::|\.\.\.|.)
""", re.X | re.S)


class Tok:
    __slots__ = ("kind", "text", "line", "match")

    def __init__(self, kind, text, line):
        self.kind, self.text, self.line, self.match = kind, text, line, None

    def __repr__(self):
        return self.text


def unquote(lit):
    """a C++ literal's text"""
    if re.match(r'(?:u8|u|U|L)?R"', lit):
        return re.match(r'(?s).*?R"([^()\\\s]*)\((.*)\)\1"$', lit).group(2)
    s = lit[lit.index('"') + 1:-1]
    out = bytearray()
    i = 0
    simple = {"n": 10, "t": 9, "r": 13, "\\": 92, '"': 34, "'": 39, "a": 7, "b": 8, "f": 12, "v": 11, "?": 63}
    while i < len(s):
        c = s[i]
        if c != "\\":
            out += c.encode()
            i += 1
            continue
        c = s[i + 1]
        if c == "x":
            m = re.match(r"[0-9a-fA-F]+", s[i + 2:])
            out.append(int(m.group(0), 16) & 255)
            i += 2 + len(m.group(0))
        elif c in "01234567":
            m = re.match(r"[0-7]{1,3}", s[i + 1:])
            out.append(int(m.group(0), 8) & 255)
            i += 1 + len(m.group(0))
        elif c == "u":
            out += chr(int(s[i + 2:i + 6], 16)).encode()
            i += 6
        else:
            out.append(simple.get(c, ord(c)))
            i += 2
    return out.decode("utf-8", "replace")


def tokens(src):
    # (preprocessor lines hold no text)
    src = re.sub(r"\bFORK_NAME\b", '"Zeetures"', src)
    src = re.sub(r"(?m)^[ \t]*#(?:[^\n\\]|\\.|\\\n)*", "", src)
    out, line = [], 1
    stack = []
    for m in TOKEN.finditer(src):
        k, t = m.lastgroup, m.group(0)
        if m.group("raw"):
            k = "str"
        if k not in ("ws", "comment"):
            tok = Tok(k, re.sub(r"\s+", "", t) if k == "id" else t, line)
            out.append(tok)
            if t in "([{" and k == "op":
                stack.append((len(out) - 1, t))
            elif t in ")]}" and k == "op" and stack:
                a, _ = stack.pop()
                out[a].match = len(out) - 1
                tok.match = a
        line += t.count("\n")
    return out


# ---- expressions ------------------------------------------------------------
# A text an expression can give is a list of parts: ("t", text) or
# ("s", kind) for a place, with the choices that lead to it: {condition: which}

MAX_FORMS = 24


class Reader:
    def __init__(self, path, toks):
        self.path, self.t = path, toks
        self.found = []  # (parts, line, loud)

    # split [a, b) at the operators given, outside brackets
    def split(self, a, b, ops):
        out, i, start = [], a, a
        while i < b:
            t = self.t[i]
            if t.kind == "op" and t.text in "([{" and t.match and t.match < b:
                i = t.match + 1
                continue
            if t.kind == "op" and t.text in ops:
                out.append((start, i, t.text))
                start = i + 1
            i += 1
        out.append((start, b, None))
        return out

    def text(self, a, b):
        return "".join(t.text for t in self.t[a:b])

    def strip(self, a, b):
        t = self.t
        while True:
            if b - a >= 2 and t[a].text == "(" and t[a].match == b - 1:
                a, b = a + 1, b - 1
            elif b - a >= 5 and t[b - 1].text == ")" and t[b - 2].text == "(" and t[b - 3].text in ("c_str", "str", "data", "string_view") and t[b - 4].text in (".", "->"):
                b -= 4
            else:
                return a, b

    def forms(self, a, b, loud=False):
        """[(choices, parts)] of the text [a, b) gives, or None if it is no
        text with a literal in it. Texts inside its other parts are noted."""
        a, b = self.strip(a, b)
        t = self.t
        if a >= b:
            return None
        # c ? x : y
        i = a
        q = None
        while i < b:
            if t[i].kind == "op" and t[i].text in "([{" and t[i].match and t[i].match < b:
                i = t[i].match
            elif t[i].text == "?":
                q = i
                break
            i += 1
        if q is not None:
            depth, i = 0, q + 1
            while i < b:
                if t[i].kind == "op" and t[i].text in "([{" and t[i].match and t[i].match < b:
                    i = t[i].match
                elif t[i].text == "?":
                    depth += 1
                elif t[i].text == ":":
                    if depth == 0:
                        break
                    depth -= 1
                i += 1
            if i < b:
                cond = self.text(a, q)
                self.scan(a, q)
                yes, no = self.forms(q + 1, i, loud), self.forms(i + 1, b, loud)
                if yes is None and no is None:
                    return None
                out = []
                for which, f, (x, y) in ((True, yes, (q + 1, i)), (False, no, (i + 1, b))):
                    for ch, parts in (f or [({}, [("s", self.kind(x, y))])]):
                        if ch.get(cond, which) != which:
                            continue
                        out.append(({**ch, cond: which}, parts))
                return out[:64]
        # comparisons and the like give no text
        if len(self.split(a, b, ("==", "!=", "&&", "||", "<=", ">=", "=", "+=", "<<", ">>", ","))) > 1:
            self.inside(a, b)
            return None
        # x + y
        plus = self.split(a, b, ("+",))
        if len(plus) > 1 and all(x < y for x, y, _ in plus):
            fs = [self.forms(x, y, True) for x, y, _ in plus]
            if all(f is None for f in fs):
                return None
            return self.join([f or [({}, [("s", self.kind(x, y))])] for f, (x, y, _) in zip(fs, plus)])
        if all(x.kind == "str" for x in t[a:b]):
            return [({}, [("t", "".join(unquote(x.text) for x in t[a:b]))])]
        # NAME(...)
        if t[a].kind == "id" and b - a >= 3 and t[a + 1].text == "(" and t[a + 1].match == b - 1:
            name = t[a].text
            args = [(x, y) for x, y, _ in self.split(a + 2, b - 1, (",",)) if x < y]
            if name in ("std::string", "std::string_view", "string", "UiLanguage::shown") and len(args) == 1:
                return self.forms(*args[0], loud)
            if name in FORMATS and len(args) > FORMATS[name]:
                return self.format(name, args)
        if t[a].kind == "id" and b - a >= 3 and t[a].text == "std::string" and t[a + 1].text == "{" and t[a + 1].match == b - 1:
            return self.forms(a + 2, b - 1, loud)
        self.inside(a, b)
        return None

    def join(self, lists):
        out = [({}, [])]
        for f in lists:
            if len(out) * len(f) > self.most and len(f) > 1:
                # (too many choices at once: this one is a place, and each of
                # its texts stands alone)
                if not all(set(c) <= set(o) for c, _ in f for o, _ in out[:1]):
                    for ch, parts in f:
                        self.note(parts, None, True)
                    f = [({}, [("s", "")])]
            new = []
            for ch, parts in out:
                for ch2, parts2 in f:
                    if any(ch.get(k, v) != v for k, v in ch2.items()):
                        continue
                    if self.clash({**ch, **ch2}):
                        continue
                    new.append(({**ch, **ch2}, parts + parts2))
            out = new or out
        return out

    @staticmethod
    def clash(ch):
        # k == 0 and k == 1 are never both so
        seen = {}
        for c, v in ch.items():
            m = re.match(r"^(.*[^=!<>])==([\w:.']+)$", c)
            if m and v:
                if seen.setdefault(m.group(1), m.group(2)) != m.group(2):
                    return True
        return False

    def kind(self, a, b):
        s = self.text(a, b)
        if re.search(r"(?:\(int\)|\(unsigned\)|size\(\)|std::l?round|lround|std::abs|std::max|std::min|\bcount\b)", s) and "?" not in s:
            return "#" if re.match(r"^\(?(?:int|unsigned|size_t|std::l?round|lround|std::abs)|.*size\(\)$", s) else ""
        if AS_IS.search(s):
            return "="
        return ""

    def format(self, name, args):
        # (a long text in many forms is too much to translate: its choices
        # become places, each with texts of its own)
        kept, self.most = len(self.found), MAX_FORMS
        out = self.format_(name, args)
        if out and len(out) > 2 and sum(len(x[1].split()) for _, parts in out for x in parts if x[0] == "t") > 200:
            del self.found[kept:]
            self.most = 2
            out = self.format_(name, args)
            self.most = MAX_FORMS
        return out

    most = MAX_FORMS

    def format_(self, name, args):
        k = FORMATS[name]
        f = self.forms(*args[k], True)
        rest = args[k + 1:]
        for x in args[:k]:
            self.scan(*x)
        values = [(self.forms(x, y, True), x, y) for x, y in rest]
        if f is None:
            for v, x, y in values:
                for ch, parts in v or []:
                    self.note(parts, self.t[x].line, True)
            return None
        printf = "fmt" not in name and name != "format"
        out = []
        for ch, parts in f:
            lists = [[(ch, [])]]
            n = 0
            for p in parts:
                if p[0] == "s":
                    lists.append([({}, [p])])
                    continue
                at = 0
                for m in (PRINTF if printf else FMT).finditer(p[1]):
                    if m.start() > at:
                        lists.append([({}, [("t", p[1][at:m.start()])])])
                    at = m.end()
                    if m.group(0) in ("%%", "{{", "}}"):
                        lists.append([({}, [("t", m.group(0)[0])])])
                        continue
                    if printf:
                        i, n = n, n + 1
                        number = m.group(1) in "diouxXeEfFgG"
                    else:
                        i = int(m.group(1)) if m.group(1) else n
                        n += 1
                        number = bool(re.search(r"[dfxeg]$|\.\d|^\+", m.group(2) or ""))
                    if i < len(values):
                        v, x, y = values[i]
                        lists.append(v or [({}, [("s", "#" if number else self.kind(x, y))])])
                    else:
                        lists.append([({}, [("s", "#" if number else "")])])
                if at < len(p[1]):
                    lists.append([({}, [("t", p[1][at:])])])
            out += self.join(lists)
        return out[:200]

    def note(self, parts, line, loud):
        for k, (kind, x) in enumerate(parts):
            if kind == "t" and "\0" in x:  # (a list for ImGui::Combo)
                for one in x.split("\0"):
                    self.found.append(([("t", one)], line or self.line, loud))
                return
        self.found.append((parts, line or self.line, loud))

    line = 0

    def scan(self, a, b):
        """the texts anywhere in [a, b)"""
        t = self.t
        for x, y, _ in self.split(a, b, (";", ",", "=", "+=", "<<", "&&", "||")):
            self.piece(x, y)

    def piece(self, a, b):
        t = self.t
        while a < b and t[a].text in ("return", "else", "case", "const", "static", "auto", "co_return"):
            a += 1
        if a >= b:
            return
        self.line = t[a].line
        # compared: never shown for being here
        if a > 0 and t[a - 1].text in ("==", "!=") or b < len(t) and t[b].text in ("==", "!="):
            if all(x.kind == "str" for x in t[a:b]):
                return
        whole = all(x.kind == "str" for x in t[a:b]) or self.looks(a, b)
        if whole:
            f = self.forms(a, b)
            if f is not None:
                for ch, parts in f:
                    self.note(parts, t[a].line, False)
            return
        self.inside(a, b)

    def inside(self, a, b):
        """the texts in an expression's brackets, and any that stand alone"""
        t = self.t
        i = a
        while i < b:
            x = t[i]
            if x.kind == "op" and x.text in "([{" and x.match and x.match < b:
                name = t[i - 1].text if i > a and t[i - 1].kind == "id" else ""
                if x.text == "(" and (name in SKIP_CALLS or name.split("::")[-1] in SKIP_METHODS or (i >= 2 and t[i - 2].text == "throw") or name.endswith("Exception")):
                    pass
                elif x.text == "[":
                    pass
                elif x.text == "(" and name in FORMATS and FORMATS[name] < len(self.split(i + 1, x.match, (",",))):
                    f = self.format(name, [(p, q) for p, q, _ in self.split(i + 1, x.match, (",",)) if p < q])
                    for ch, parts in f or []:
                        self.note(parts, x.line, True)
                elif x.text == "(" and name in FIRST_IS_ID:
                    for p, q, _ in self.split(i + 1, x.match, (",",))[1:]:
                        self.piece(p, q)
                else:
                    self.scan(i + 1, x.match)
                i = x.match
            elif x.kind == "str" and not (i > 0 and t[i - 1].text in ("==", "!=")) and not (i + 1 < len(t) and t[i + 1].text in ("==", "!=")):
                self.note([("t", unquote(x.text))], x.line, False)
            i += 1

    def looks(self, a, b):
        """an expression that forms() takes whole"""
        if any(x.text in (";",) for x in self.t[a:b]):
            return False
        i, t = a, self.t
        if t[a].kind == "id" and a + 1 < b and t[a + 1].text == "(" and t[a + 1].match == b - 1 and t[a].text in ("fmt::format", "std::string"):
            return True
        while i < b:
            if t[i].kind == "op" and t[i].text in "([{" and t[i].match and t[i].match < b:
                if t[i].text == "{":
                    return False
                i = t[i].match
            elif t[i].text in ("?", "+"):
                return True
            i += 1
        return False


# ---- what is worth keeping ----------------------------------------------------

def shape(parts):
    """the entry's English, or None if there is nothing in it to translate"""
    # (after "##" is an id)
    out, n, last = "", 0, None
    for kind, x in parts:
        if kind == "t":
            cut = x.find("##")
            if cut >= 0:
                x = x[:cut]
            if x:
                out += x.replace("{", "{{").replace("}", "}}")
                last = "t"
            if cut >= 0:
                break
        else:
            if last == "s":
                # (two places side by side are one)
                if out.endswith(("=}", "#}")):
                    out = out[:-2] + "}"
                continue
            n += 1
            out += "{%d%s}" % (n, x)
            last = "s"
    out = out.strip(" \n\t\r")
    # (the joints of a list; UiLanguageCatalogue.cpp takes them off as well)
    out = re.sub(r"^[;,] ", "", out)
    out = re.sub(r"[;,]$", "", out)
    if out.count("(") > out.count(")") and out[0] == "(":
        out = out[1:]
    return out or None


def words_of(s):
    return re.sub(r"\{\d+[=#]?\}", " ", s)


def wanted(s, loud, rel=""):
    w = words_of(s)
    if "/openc2eimgui/" not in rel and rel.startswith("src/"):
        # (what is saved, timed, and printed for developers)
        if re.match(r"^[a-z][\w:-]*(?:\s+(?:\{\d+[=#]?\}|[\d.,:#x-]+|[a-z]))+$", s) and not s.startswith(("about ", "or ", "and ")):
            return False
        if re.match(r"^(?:creatures?|world|agents|scripts|draw|agent|moniker|sprite|gait|director): |^[<|]|^h,|^\w[,]\w+$", s) or "\nsetv" in s or " setv " in s:
            return False
    if not re.search(r"[A-Za-z]{2}", w):
        return False
    if s.startswith("*") or "OPENC2E_" in s or re.match(r"^\[\w*\]", s):  # logs, developer switches, ini lines
        return False
    if re.search(r"\w=\{\d|^\w+ \{\d#?\}$|\|\{\d|\{\d[=#]?\}\|", s) and not re.search(r"[A-Z]", w):
        return False
    if re.match(r"^[\w./\\*:|{}#=%-]*\.\w{2,4}$", s) and " " not in s:  # files
        return False
    if re.search(r"https?://|^\w+://", w) and " " not in w.strip():
        return False
    if re.fullmatch(r"[A-Z0-9_]{2,}", s) and s not in ("OK",):  # constants
        return False
    if re.match(r"^(inst|enum|targ|setv|doif|new:|sys:|scrx|rscr|stm#|mesg|dde:)\b", s, re.I):  # CAOS
        return False
    if " " not in s.strip():
        if re.search(r"[_\\<>=;]|::|^[a-z]+[A-Z]|^\W|\.\w", w):
            return False
        if re.fullmatch(r"[a-z0-9{}#=:./|%-]+", s) and (not loud or re.search(r"[-:/|.]", w)):  # keys
            return False
    return True


def data_texts():
    """text the program reads from its own files, as it shows it"""
    out = []

    def lines(path, comment):
        for i, l in enumerate(pathlib.Path(path).read_text().splitlines(), 1):
            if l and not l.startswith(comment):
                yield i, l
    for i, l in lines("data/help/tips.txt", ("*", "#")):
        f = [x.strip() for x in l.split("|")]
        if len(f) > 1:
            out.append(("data/help/tips.txt", i, f[1]))
    for i, l in lines("additions/announcements.txt", ("*", "#")):
        m = re.match(r"\d+ (.*)", l)
        if m:
            t = re.sub(r"\{names\}", "{1=}", m.group(1))
            t = re.sub(r"\{date\}", "{2}" if "{1=}" in t else "{1}", t)
            out.append(("additions/announcements.txt", i, t.replace("|", "\n")))
    for i, l in lines("additions/recipes.txt", "#"):
        w = l.split(None, 1)
        if len(w) == 2 and w[0] in ("name", "summary", "about", "group"):
            out.append(("additions/recipes.txt", i, w[1]))
        elif w[0] in ("option", "choice"):
            f = l.split(None, 2 if w[0] == "option" else 3)
            if len(f) == (3 if w[0] == "option" else 4):
                out.append(("additions/recipes.txt", i, f[-1]))
    return out


def collect():
    places = {}
    where = {}
    files = sorted(p for p in pathlib.Path("src").rglob("*") if p.suffix in (".cpp", ".h", ".inc"))
    for p in files:
        rel = p.as_posix()
        if rel.startswith(SKIP_DIRS) or p.name in SKIP_FILES:
            continue
        toks = tokens(p.read_text(errors="replace"))
        r = Reader(rel, toks)
        # each statement and list, at every depth
        def walk(a, b):
            i, start = a, a
            while i < b:
                x = toks[i]
                if x.kind == "op" and x.text == "{" and x.match and x.match < b:
                    # a body of statements, or a list of values?
                    body = i > a and (toks[i - 1].text in (")", "else", "do", "try", "const", "override", "mutable", "noexcept") or toks[i - 1].kind == "id") and any(y.text == ";" for y in toks[i:x.match])
                    if body or not any(y.text in ("=", "return", "(", ",") for y in toks[start:i]) and any(y.text == ";" for y in toks[i:x.match]):
                        if start < i:
                            r.scan(start, i)
                        walk(i + 1, x.match)
                        start = i = x.match + 1
                        continue
                    i = x.match
                elif x.kind == "op" and x.text in "([" and x.match and x.match < b:
                    # (a function given as an argument has statements of its own)
                    i = x.match
                elif x.text == ";":
                    if start < i:
                        r.scan(start, i)
                    start = i + 1
                i += 1
            if start < b:
                r.scan(start, b)
        walk(0, len(toks))
        for parts, line, loud in r.found:
            s = shape(parts)
            if s and wanted(s, loud, rel):
                where.setdefault(s, (rel, line))
    for rel, line, s in data_texts():
        where.setdefault(s, (rel, line))
    return where


def esc(s):
    s = s.replace("\\", "\\\\").replace("\n", "\\n")
    return "\\" + s if s[:1] in "#@\t" else s


def unesc(s):
    return re.sub(r"\\(.)", lambda m: "\n" if m.group(1) == "n" else m.group(1), s)


def read_list(path):
    if not path.exists():
        return []
    return [unesc(l) for l in path.read_text().splitlines() if l and not l.startswith("#")]


def read_language(code):
    """[(window, english, translation or "")], head lines"""
    path = LANGS / (code + ".txt")
    out, head, window, eng = [], [], "", None
    if path.exists():
        for l in path.read_text().splitlines():
            if l.startswith("\t"):
                if eng is not None:
                    out.append((window, eng, unesc(l[1:]) if l[1:] != "=" else "="))
                eng = None
            elif not l or l.startswith("#"):
                continue
            elif l.startswith("@"):
                window = l[1:].strip()
            elif re.match(r"(name|plurals|direction): ", l) and not out:
                head.append(l)
            else:
                eng = unesc(l)
    return out, head


# ---- the Help (data/help/help-topics.md; help-CODE.txt beside it) ----

HELP_MARK = re.compile(r"(#{1,3} |- |\d{1,2}\. )")


def help_lines():
    """each text of the English Help once, without the mark its line begins with -> its topic"""
    out, topic = {}, "(groups)"
    for l in (HELP / "help-topics.md").read_text().splitlines():
        if not l or l.startswith("@"):
            continue
        m = HELP_MARK.match(l)
        text = l[m.end():] if m else l
        if l.startswith("## "):
            topic = text
        out.setdefault(text, "(groups)" if l.startswith("# ") else topic)
    return out


def read_help(code):
    """english -> translation"""
    path, out, eng = HELP / f"help-{code}.txt", {}, None
    for l in path.read_text().splitlines() if path.exists() else []:
        if l.startswith("\t"):
            if eng is not None and l[1:]:
                out[eng] = unesc(l[1:])
            eng = None
        elif l and not l.startswith("#"):
            eng = unesc(l)
    return out


def write_help(code, table):
    out = ["# The Help in another language (data/help/help-topics.md is the English; each", "# text of it stands here with its translation under it after a tab. A link keeps",
           "# the English name of its topic: [[Health Kit]] shows the topic's translated", "# name, and [[Health Kit|words]] these words. scripts/languages.py checks it).".replace("it)", "it")]
    now = None
    for text, topic in help_lines().items():
        if text in table:
            if topic != now:
                now = topic
                out += ["", "# " + topic]
            out += [esc(text), "\t" + esc(table[text])]
    (HELP / f"help-{code}.txt").write_text("\n".join(out) + "\n")


def topic_titles():
    return {l[3:] for l in (HELP / "help-topics.md").read_text().splitlines() if l.startswith("## ")}


def links(s):
    return sorted(x.split("|")[0] for x in re.findall(r"\[\[(.*?)\]\]", s))


def help_faults(eng, t, ui):
    """what is wrong with a translation; ui: the program's texts and their translations"""
    if links(eng) != links(t):
        yield "links to other topics than the English"
    if t.count("**") % 2 or eng.startswith("**") != t.startswith("**"):
        yield "the bold words do not match"
    if "\u2013" in t:
        yield "an en-dash"
    if re.search(r"\]\][A-Za-z]", t) and not re.search(r"\]\][A-Za-z]", eng):
        yield "letters joined to a link"
    if len(t.replace("\u200b", "")) > 33 and len(eng) <= 33 and eng in topic_titles():
        yield "too long for the list of topics"
    # what the English names as the window does (in bold, or "File > Save")
    # is to be named as the translated window does
    for name in help_names(eng):
        for theirs in [ui[name]] if name in ui else []:
            if theirs != "=" and theirs.rstrip(".:").lower() not in t.lower():
                yield f'"{name}" is "{theirs}" in the windows'


def help_names(eng):
    out = [x.strip(" .:,") for x in re.findall(r"\*\*(.*?)\*\*", eng)] + re.findall(r'"([A-Z][^"]*?)[.,]?"', eng)
    for way in re.findall(r"((?:[A-Z][\w'.-]*(?: (?:and |a |the |of |to )?[A-Za-z][\w'.-]*){0,3} > )+[A-Z][\w']*(?: [A-Z][\w']*)*)", eng):
        out += way.split(" > ")
    return list(dict.fromkeys(x for x in out if x))


def check_help(code, show):
    eng, table = help_lines(), read_help(code)
    ui = {e: t for w, e, t in read_language(code)[0] if t and not w}
    missing = [e for e in eng if e not in table]
    stale = [e for e in table if e not in eng]
    wrong, named = [], []
    for e in eng:
        for why in help_faults(e, table[e], ui) if e in table else ():
            (named if why.endswith("in the windows") else wrong).append((e, why))
    print(f"{code}, the Help: {len(eng) - len(missing)} translated, {len(missing)} missing, {len(stale)} no longer used, {len(wrong)} to look at, {len(named)} names unlike the windows'")
    for e in missing[:show]:
        print("  missing: " + e[:120])
    for e, why in wrong[:show * 3] + named[:show * 3]:
        print(f"  {why}: {e[:90]}")
    return len(missing) + len(wrong)


def cmd_helptodo(args):
    eng, table = help_lines(), read_help(args.code)
    ui = {e: t for w, e, t in read_language(args.code)[0] if t and not w}
    d = pathlib.Path(args.dir)
    d.mkdir(parents=True, exist_ok=True)
    files, words, now, n = [[]], 0, None, 0
    for text, topic in eng.items():
        if text in table:
            continue
        n += 1
        if topic != now:
            if words > args.words:
                files.append([])
                words = 0
            now = topic
            files[-1].append(f"# {topic}")
        files[-1].append(f"{n}\t{esc(text)}")
        names = [f"{x} = {ui[x]}" for x in help_names(text) if ui.get(x, "=") != "="]
        if names:
            files[-1].append("#   in the windows: " + "; ".join(names))
        words += len(text.split())
    for i, lines in enumerate(files):
        (d / f"{i + 1:02}.txt").write_text("\n".join(lines) + "\n")
    print(f"{n} texts of the Help in {len(files)} files in {d}")


def cmd_helpadd(args):
    table = read_help(args.code)
    added = 0
    for f in map(pathlib.Path, args.file):
        numbers = {}
        for p in f.parent.glob("[0-9]*.txt"):
            numbers |= {int(m.group(1)): unesc(m.group(2)) for l in p.read_text().splitlines() if (m := re.match(r"(\d+)\t(.*)", l))}
        for l in f.read_text().splitlines():
            if (m := re.match(r"(\d+)\t(.+)", l)) and int(m.group(1)) in numbers:
                e = numbers[int(m.group(1))]
                table[e] = e if m.group(2) == "=" else unesc(m.group(2))
                added += 1
            elif l.strip() and not l.startswith("#"):
                print(f"{f}: not understood: {l[:80]}")
    write_help(args.code, table)
    print(f"{added} added")


def cmd_same(args):
    """names of things (two words or more, or a name in quotes) that a longer
    text mentions, in other words than the thing itself has"""
    entries, _ = read_language(args.code)
    have = {e: (e if t == "=" else t) for w, e, t in entries if t and not w}
    small = lambda s: re.sub(r"[\s\u200b]+", " ", s).lower()
    short = {e for e in have if e[:1].isupper() and len(e) > 5 and 2 <= len(e.split()) <= 5 and e[-1] not in ".:?!," and "{" not in e}
    first = {}
    for e in short:
        first.setdefault(e.split()[0], []).append(e)
    n = 0
    texts = [("", e, t) for e, t in have.items()] + ([("the Help: ", e, t) for e, t in read_help(args.code).items()] if args.help_texts else [])
    for where, e, t in texts:
        found = [x for word in set(re.findall(r"[A-Z][\w'.-]*", e)) for x in first.get(word, ()) if x != e and re.search(r"(?<![\w-])" + re.escape(x) + r"(?![\w-])", e)]
        found += [x for x in re.findall(r'"([A-Z][^"]+)"', e) if x in have and x not in found]
        found = [x for x in found if not any(x != y and x in y for y in found)]
        for x in dict.fromkeys(found):
            if small(have[x]).rstrip(".:") not in small(t):
                n += 1
                print(f"{where}{esc(e)}\n\t{esc(t)}\n\t({x} = {have[x]})")
    print(f"{args.code}: {n} to look at")


def slots(s):
    return re.findall(r"\{(\d+)[=#?}]", s.replace("{{", "").replace("}}", ""))


def cmd_collect(_):
    HERE.mkdir(exist_ok=True)
    skip = set(read_list(NOT_SHOWN))
    skip |= set(read_list(BY_HAND))
    where = {s: w for s, w in collect().items() if s not in skip}
    by_file = {}
    for s, (rel, line) in where.items():
        by_file.setdefault(rel, []).append((line, s))
    with open(ENGLISH, "w") as f:
        f.write("# The program's own text, collected by scripts/languages.py from the source\n# (run \"scripts/languages.py collect\"; do not edit).\n")
        for rel in sorted(by_file):
            f.write("\n# " + rel + "\n")
            for line, s in sorted(by_file[rel], key=lambda x: x[0]):
                f.write(esc(s) + "\n")
    print(f"{len(where)} texts, {sum(len(re.findall(r'[A-Za-z]+', words_of(s))) for s in where)} words, in {len(by_file)} files: {ENGLISH}")


def english():
    out, rel = {}, ""
    for l in ENGLISH.read_text().splitlines() + ["# " + BY_HAND.as_posix()] + [x for x in BY_HAND.read_text().splitlines() if not x.startswith("#")]:
        if l.startswith("# scripts/") or l.startswith("# src/") or l.startswith("# data/") or l.startswith("# additions/"):
            rel = l[2:]
        elif l and not l.startswith("#"):
            out[unesc(l)] = rel
    return out


def cmd_check(args):
    eng = english()
    now = {s for s in collect() if s not in set(read_list(NOT_SHOWN))}
    bad = 0
    hand = set(read_list(BY_HAND))
    if now - set(eng) or set(eng) - now - hand:
        new, gone = now - set(eng), set(eng) - now - hand
        print(f"english.txt is out of date ({len(new)} new, {len(gone)} gone): run \"scripts/languages.py collect\"")
        bad += 1
    for code in args.code or sorted(p.stem for p in LANGS.glob("*.txt")):
        entries, head = read_language(code)
        rule = next((h.split(": ")[1] for h in head if h.startswith("plurals: ")), "one-other")
        have = {e: t for w, e, t in entries if t and not w}  # (what one window alone says is not enough)
        missing = [e for e in eng if e not in have]
        stale = [e for w, e, t in entries if e not in eng and not w]
        wrong = []
        for w, e, t in entries:
            if t in ("", "="):
                continue
            wrong += [(e, t, why) for why in text_faults(e, t, rule)]
        print(f"{code}: {len(have)} translated, {len(missing)} missing, {len(stale)} no longer used, {len(wrong)} to look at")
        for e in missing[:args.show]:
            print("  missing: " + esc(e))
        for e in stale[:args.show]:
            print("  no longer used: " + esc(e))
        for e, t, why in wrong[:args.show * 3]:
            print(f"  {why}: {esc(e)}  ->  {esc(t)}")
        bad += len(missing) + len(wrong)
        bad += check_help(code, args.show)
    return 1 if bad else 0


def names_first():
    """texts that other texts name (a button in quotes, "File > Save"), the
    Help's titles apart: to be settled before the rest is translated"""
    eng, out = english(), {}
    for text in list(eng) + list(help_lines()):
        for name in help_names(text):
            if name in eng:
                out[name] = eng[name]
    # (and what the tips and achievements name without quotes: "the Census page",
    # "press Put in the incubator")
    label = lambda s: s[:1].isupper() and len(s) > 3 and len(s.split()) <= 6 and s[-1] not in ".:?!," and "{" not in s
    first = {}
    for e in filter(label, eng):
        first.setdefault(e.split()[0], []).append(e)
    for text, rel in eng.items():
        if rel.endswith(("tips.txt", "Achievements.cpp")) and len(text.split()) > 6:
            for m in re.finditer(r"(?<=[a-z,>'] )[A-Z][\w'.-]*", text):
                fits = [e for e in first.get(m[0].rstrip("."), ()) if re.match(re.escape(e) + r"(?![\w-])", text[m.start():])]
                if fits:
                    out[max(fits, key=len)] = eng[max(fits, key=len)]
    return out


def cmd_todo(args):
    entries, _ = read_language(args.code)
    have = {e: t for w, e, t in entries if t and not w}  # (what one window alone says is not enough)
    todo = [(e, rel) for e, rel in (names_first() if args.names else english()).items() if e not in have]
    d = pathlib.Path(args.dir or f"todo-{args.code}")
    d.mkdir(parents=True, exist_ok=True)
    n = 0
    for k in range(0, len(todo), args.size):
        rel_now = None
        with open(d / f"{k // args.size + 1:02}.txt", "w") as f:
            for e, rel in todo[k:k + args.size]:
                if rel != rel_now:
                    f.write(f"# {rel}\n")
                    rel_now = rel
                n += 1
                f.write(f"{n}\t{esc(e)}\n")
                names = [f"{x} = {have[x]}" for x in help_names(e) if have.get(x, "=") != "="]
                if names:
                    f.write("#   in the windows: " + "; ".join(names) + "\n")
    print(f"{n} texts in {d}")


FORMS = {"none": 1, "one-other": 2, "zero-one-other": 2, "east-slavic": 3, "polish": 3, "czech": 3, "hebrew": 3, "arabic": 6}


@functools.cache
def letters():
    """what the windows' letters can show: those of UiFont.cpp, and plain ones"""
    out = set(range(0x20, 0x7F)) | set(range(0xA0, 0x100)) | {10, 0x200B}  # (200B: a word's end where none is seen)
    for name in ("fusion-12", "unifont-part"):
        d = zlib.decompress(pathlib.Path(f"data/fonts/{name}.zpf").read_bytes()[8:])
        n = struct.unpack_from("<BBHI", d)[3]
        out |= {struct.unpack_from("<IbbbBBBI", d, 8 + 14 * i)[0] for i in range(n)}
    return out


def text_faults(eng, t, rule):
    """what is wrong with a translation of one of the program's texts"""
    a, b = set(slots(eng)), set(slots(t))
    if b - a:
        yield "a place the English has not"
    elif a - b:
        yield "leaves out {%s}" % "}, {".join(sorted(a - b))
    if not re.search(r"[^\W\d_]", re.sub(r"\{[^}]*\}", "", eng)):
        yield "nothing but places in the English"
    if "\u2013" in t:
        yield "an en-dash"
    if re.search(r"%[ds]", t) and not re.search(r"%[ds]", eng):
        yield "a stray %d or %s"
    for forms in re.findall(r"\{\d+\?([^}]*)\}", t):
        if forms.count("|") + 1 != FORMS.get(rule, 2):
            yield f"{forms.count('|') + 1} plural forms, not {FORMS.get(rule, 2)}: {forms}"
    # (Arabic is joined from other letters than it is written with: checked by the pictures)
    if odd := {c for c in t if ord(c) not in letters() and not 0x600 <= ord(c) < 0x700}:
        yield "no such letter in the fonts: " + " ".join(f"{c} (U+{ord(c):04X})" for c in sorted(odd))


def cmd_answers(args):
    """a translator's answers, before "add" or "helpadd" takes them"""
    entries, head = read_language(args.code)
    ui = {e: t for w, e, t in entries if t and not w}
    rule = next((h.split(": ")[1] for h in head if h.startswith("plurals: ")), "one-other")
    bad = 0
    for f in map(pathlib.Path, args.file):
        rows = lambda p: [(int(m[1]), m[2]) for l in p.read_text().splitlines() if (m := re.match(r"(\d+)\t(.+)", l))]
        eng, ans = dict(rows(f.with_name(f.name.replace("answers-", "")))), rows(f)
        got = dict(ans)
        faults = [f"not answered: {k}" for k in sorted(set(eng) - set(got))][:30]
        faults += [f"no such number: {k}" for k in sorted(set(got) - set(eng))] + ["a number answered twice"] * (len(ans) != len(got))
        faults += [f"not understood: {l[:60]}" for l in f.read_text().splitlines() if l.strip() and l[0] not in "#@" and not re.match(r"\d+\t.", l)]
        hints = []
        for k, t in got.items():
            if t == "-":  # (for the first language only: it hides the text from every other)
                faults.append(f"{k}: to be translated all the same")
            if k not in eng or t in ("=", "-"):
                continue
            e, t = unesc(eng[k]), unesc(t)
            some = list(help_faults(e, t, ui)) if args.help_texts else list(text_faults(e, t, rule))
            if args.help_texts:
                some += [x for x in text_faults(e, t, rule) if x.startswith("no such letter")]
            else:
                some += [x for x in help_faults(e, t, ui) if x.endswith("in the windows")]
            if re.search(r'(?<![=\w])"\w', t) and '"' in e:
                some.append("straight quotation marks")
            if gone := {x for x in re.findall(r"\d+", re.sub(r"\{[^}]*\}", "", e))} - set(re.findall(r"\d+", re.sub(r"\{[^}]*\}", "", t))):
                some.append(f"numbers of the English missing: {' '.join(sorted(gone))}")
            for why in some:
                (hints if why.endswith("in the windows") or why.startswith("numbers") else faults).append(f"{k}: {why}")
        print(f"{f.name}: {len(set(got) & set(eng))} of {len(eng)} answered, {len(faults)} faults, {len(hints)} hints")
        for x in faults[:80] + ["(hints, right unless the word has another meaning there)"] * bool(hints) + hints[:80]:
            print("  " + x)
        bad += len(faults)
    return 1 if bad else 0


def write_language(code, entries, head):
    """in the English's order, by file"""
    order = {e: (i, rel) for i, (e, rel) in enumerate(english().items())}
    plain = {e: t for w, e, t in entries if not w}
    windows = {}
    for w, e, t in entries:
        if w:
            windows.setdefault(w, []).append((e, t))
    out = ["# The program's own text in another language (src/openc2e/UiLanguage.h says",
           "# how these files are written; scripts/languages.py checks and adds to them).", ""]
    out += head
    rel_now = None
    old = [e for e in plain if e not in order]
    for e in sorted((e for e in plain if e in order), key=lambda e: order[e][0]):
        if order[e][1] != rel_now:
            rel_now = order[e][1]
            out += ["", "# " + rel_now]
        out += [esc(e), "\t" + ("=" if plain[e] == "=" else esc(plain[e]))]
    if old:
        out += ["", "# no longer in the program (\"tidy\" takes these out)"]
        for e in old:
            out += [esc(e), "\t" + ("=" if plain[e] == "=" else esc(plain[e]))]
    for w in sorted(windows):
        out += ["", "@ " + w]
        for e, t in windows[w]:
            out += [esc(e), "\t" + ("=" if t == "=" else esc(t))]
    LANGS.mkdir(exist_ok=True)
    (LANGS / (code + ".txt")).write_text("\n".join(out) + "\n")


def cmd_add(args):
    entries, head = read_language(args.code)
    table = {(w, e): t for w, e, t in entries}
    added = 0
    hidden = read_list(NOT_SHOWN)
    for f in args.file:
        d = pathlib.Path(f)
        numbers = {}
        for p in d.parent.glob("[0-9]*.txt"):
            for l in p.read_text().splitlines():
                m = re.match(r"(\d+)\t(.*)", l)
                if m:
                    numbers[int(m.group(1))] = unesc(m.group(2))
        for l in d.read_text().splitlines():
            m = re.match(r"(\d+)\t(.+)", l)
            if w := re.match(r"@ (.+?)\t(.+?)\t(.+)", l):  # (for one window only)
                table[(w[1], unesc(w[2]))] = unesc(w[3])
                added += 1
                continue
            if not m:
                if l.strip() and not l.startswith("#"):
                    print(f"{f}: not understood: {l[:80]}")
                continue
            e = numbers.get(int(m.group(1)))
            if e is None:
                print(f"{f}: no text {m.group(1)}")
                continue
            if m.group(2) == "-":  # never shown to a player
                table.pop(("", e), None)
                hidden.append(e)
                continue
            table[("", e)] = "=" if m.group(2) == "=" else unesc(m.group(2))
            added += 1
    write_language(args.code, [(w, e, t) for (w, e), t in table.items()], head)
    if hidden:
        NOT_SHOWN.write_text("# Text in the source that no player sees (logs, tests, the developer's own aids).\n" + "".join(esc(s) + "\n" for s in sorted(set(hidden))))
    print(f"{added} added, {len(set(hidden))} never shown")


def cmd_breaks(args):
    """mark the ends of words where the writing shows none (Thai), so that
    lines can break there: U+200B, which shows nothing. To be run last, after
    any other change (it takes the old marks out first). Needs libthai."""
    thai = ctypes.CDLL("libthai.so.0")

    def words(m):
        run = m[0]
        at = (ctypes.c_int * (len(run) + 1))()
        n = thai.th_wbrk(ctypes.c_wchar_p(run), at, len(run))
        cuts = [0] + [i for i in at[:max(n, 0)] if 0 < i < len(run)] + [len(run)]
        return "\u200b".join(run[a:b] for a, b in zip(cuts, cuts[1:]))

    def marked(t):
        return re.sub(r"[\u0e01-\u0e5b]+", words, t.replace("\u200b", ""))

    entries, head = read_language(args.code)
    write_language(args.code, [(w, e, marked(t)) for w, e, t in entries], head)
    table = read_help(args.code)
    if table:
        write_help(args.code, {e: marked(t) for e, t in table.items()})


def cmd_tidy(args):
    entries, head = read_language(args.code)
    eng = english()
    write_language(args.code, [(w, e, t) for w, e, t in entries if w or e in eng], head)


def cmd_report(args):
    seen = {}
    for f in args.log:
        for l in pathlib.Path(f).read_text(errors="replace").splitlines():
            seen.setdefault(l.split("\t")[0], set()).add(tuple(l.split("\t")[1:]))
    for x in sorted(seen.get("missing", ())):
        print("not translated  " + "  |  ".join(x))
    for x in sorted(seen.get("cut", ())):
        print("cut off  " + "  |  ".join(x))
    return 1 if seen.get("cut") else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("collect")
    c = sub.add_parser("check")
    c.add_argument("code", nargs="*")
    c.add_argument("--show", type=int, default=20)
    c = sub.add_parser("todo")
    c.add_argument("code")
    c.add_argument("dir", nargs="?")
    c.add_argument("--size", type=int, default=400)
    c.add_argument("--names", action="store_true")
    c = sub.add_parser("answers")
    c.add_argument("code")
    c.add_argument("file", nargs="+")
    c.add_argument("--help-texts", action="store_true")
    c = sub.add_parser("add")
    c.add_argument("code")
    c.add_argument("file", nargs="+")
    c = sub.add_parser("helptodo")
    c.add_argument("code")
    c.add_argument("dir")
    c.add_argument("--words", type=int, default=3000)
    c = sub.add_parser("helpadd")
    c.add_argument("code")
    c.add_argument("file", nargs="+")
    c = sub.add_parser("same")
    c.add_argument("code")
    c.add_argument("--help-texts", action="store_true")
    c = sub.add_parser("breaks")
    c.add_argument("code")
    c = sub.add_parser("tidy")
    c.add_argument("code")
    c = sub.add_parser("report")
    c.add_argument("log", nargs="+")
    args = ap.parse_args()
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    sys.exit({"collect": cmd_collect, "check": cmd_check, "todo": cmd_todo, "add": cmd_add, "answers": cmd_answers, "tidy": cmd_tidy, "breaks": cmd_breaks, "same": cmd_same, "helptodo": cmd_helptodo, "helpadd": cmd_helpadd, "report": cmd_report}[args.cmd](args) or 0)


if __name__ == "__main__":
    main()
