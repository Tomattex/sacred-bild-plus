"""Compares the settings window's texts with its translations (src/ui/spanish.cpp, ...).

Every text the window shows stands in the code in English: the arguments of the Ui::Form functions, of tr() and trf(). This
lists what a language lacks, what it has that the code no longer uses, and translations whose {} differ from the English.
With --missing it prints the missing ones as entries to fill in. Exit code 1 if anything is wrong.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ["src/settings_window.cpp", "src/install_check.cpp", "src/language_files.cpp", "src/ui/form.cpp"]
LANGUAGES = {"Spanish": "src/ui/spanish.cpp"}
LITERAL = r'L"((?:[^"\\\n]|\\.)*)"'
TEXT = re.compile(LITERAL + r'(?:\s*' + LITERAL + r')*')
# Literals that are no text: keys, values, file names, formats without words.
NO_TEXT = re.compile(r'^(?:[A-Z]|IPv\d|PNG|\{\} (?:px|MB|s)|d3d9\.dll:|DirectDraw|Discord|Espa\\u00F1ol|[\s{}:.,%x\\n!()\-/0-9]*|[A-Z0-9_]{3,}|.*\.(?:cfg|ini|dll|exe|pak|res|ttf|TTF|zip|part|dmp|tmp|TMP|PAK|bin|keyx|wldx)|'
                     r'https?:.*|\*\..*|Software.*|[a-z]+-[a-z]+|\\.*)$')


def join(match):
    return "".join(re.findall(LITERAL, match.group(0)))


def balanced(text, start):
    """The end of the call whose '(' is at `start`."""
    depth, i = 0, start
    while i < len(text):
        c = text[i]
        if c == '"':
            i += 1
            while text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return len(text)


def used():
    """The English texts of the code, in order."""
    out = {}
    calls = re.compile(r'(?:\bui\.(page|group|check|combo|edit|label|text|button|buttons)|\.(tip)|\b(trf?|position|key|slots))\(')
    for source in SOURCES:
        text = re.sub(r'//[^\n]*', '', (ROOT / source).read_text(encoding="utf-8"))
        if source == "src/ui/form.cpp":
            calls_here = re.compile(r'\b(trf?)\(')
        else:
            calls_here = calls
        for call in calls_here.finditer(text):
            kind = next(g for g in call.groups() if g)
            body = text[call.end() - 1:balanced(text, call.end() - 1) + 1]
            # Of a key's control only the label; the rest are names of actions.
            if kind in ("key", "slots"):
                label = re.match(r'\(\s*(?:' + TEXT.pattern + ')', body)
                body = label.group(0) if label else ""
            # The keys {L"Section", L"Name"} and the values of the choices {L"Text", L"Value"} are no texts.
            if kind == "combo":
                body = re.sub(r'\{(?:kGameCfg|L"[^"]*"), (?:L"[^"]*"|window\.key)(?:, \d)?\}(?=,\s*(?:\{|[a-zA-Z]))', '{}', body, count=1)
                body = re.sub(r'\{(L"(?:[^"\\]|\\.)*"), L"[^"]*"\}', r'{\1}', body)
                body = re.sub(r'\?\s*L"[A-Za-z0-9]*"|:\s*L"[A-Za-z0-9]*"\)', '', body) if "return n" not in body else body
                body = re.sub(r'std::array\{.*?\}', '', body, flags=re.S)
            elif kind in ("check", "edit"):
                body = re.sub(r'\{(?:kGameCfg|L"[^"]*"), L"[^"]*"\}', '{}', body)
                body = re.sub(r'(?:gameValue|Fmt::format|\.value|\.on)\([^)]*\)', '', body)
            elif kind == "button":
                body = re.sub(r'\[.*', '', body, flags=re.S)
            for match in TEXT.finditer(body):
                value = join(match)
                if not NO_TEXT.match(value) and value not in out:
                    out[value] = source
        if source == "src/settings_window.cpp":
            for block in re.findall(r'kHudWindows\[\] = \{(.*?)\n    \};', text, flags=re.S):
                for entry in re.findall(r'\{L"[^"]*", (.*?)\}', block, flags=re.S):
                    for match in TEXT.finditer(entry):
                        out.setdefault(join(match), source)
            for match in re.finditer(r'constexpr const wchar_t\* k\w+Tip =\s*(' + TEXT.pattern + ')', text):
                out.setdefault("".join(re.findall(LITERAL, match.group(1))), source)
    for name in re.findall(r'\{"[A-Z]{2}", L"(\w+)"\}', (ROOT / "src/language_files.h").read_text(encoding="utf-8")):
        out.setdefault(name, "src/language_files.h")
    return out


def table(path):
    text = (ROOT / path).read_text(encoding="utf-8")
    entry = re.compile(r'\{(' + TEXT.pattern + r'),\s*(' + TEXT.pattern + r')\}')
    pairs = {}
    for match in entry.finditer(text):
        halves = [m for m in re.finditer(TEXT.pattern, match.group(0))]
        # Adjacent literals join; the comma between the two texts parts them.
        pairs[join(halves[0])] = join(halves[1]) if len(halves) > 1 else ""
    return pairs


def main():
    texts = used()
    bad = False
    for language, path in LANGUAGES.items():
        have = table(path)
        missing = [t for t in texts if t not in have]
        stale = [t for t in have if t not in texts]
        broken = [t for t in have if t in texts and sorted(re.findall(r'\{[^}]*\}', t)) != sorted(re.findall(r'\{[^}]*\}', have[t]))]
        print(f"{language}: {len(texts)} texts, {len(missing)} missing, {len(stale)} no longer used, {len(broken)} with other arguments")
        bad |= bool(missing or stale or broken)
        if "--missing" in sys.argv:
            for t in missing:
                print(f'            {{L"{t}", L""}},')
        else:
            for title, group in (("missing", missing), ("not used", stale), ("other arguments", broken)):
                for t in group[:12]:
                    print(f"  {title}: {t[:110]}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
