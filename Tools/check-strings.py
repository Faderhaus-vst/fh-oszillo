# Prüft, dass jeder feste Text in T ("...") im Wörterbuch (Source/Strings.cpp) steht:  python Tools/check-strings.py
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent / "Source"
text = r'"((?:[^"\\]|\\.)*)"'
known = set(re.findall(r'\{ ' + text + r', ' + text.replace("(", "(?:", 1) , (root / "Strings.cpp").read_text(encoding="utf-8")))
missing = []
for f in sorted((root / "Ui").glob("*.cpp")):
    for s in re.findall(r'\bT \(' + text + r'\)', f.read_text(encoding="utf-8")):
        if s not in known:
            missing.append(f"{f.name}: {s}")
for s in re.findall(r'add \("[A-Z]+ \d+", "[^"]+", "[^"]+", \{[^}]*\}, \d, ' + text, (root / "Presets.cpp").read_text(encoding="utf-8")):
    if s not in known:
        missing.append("Presets.cpp: " + s)
print("\n".join(sorted(set(missing))) or f"alle Texte im Woerterbuch ({len(known)})")
sys.exit(1 if missing else 0)
