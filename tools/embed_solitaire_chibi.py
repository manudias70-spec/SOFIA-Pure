from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = [
    ("SofiSolitaireChibiJackPng", ROOT / "assets/solitaire/chibi/SOFI_J_Aventurera_sin_palo.png"),
    ("SofiSolitaireChibiQueenPng", ROOT / "assets/solitaire/chibi/SOFI_Q_Cientifica_sin_palo.png"),
    ("SofiSolitaireChibiKingPng", ROOT / "assets/solitaire/chibi/Gatito_K_Rey_sin_palo.png"),
]
out = ROOT / "sofi_solitaire_chibi_assets.h"
parts = ["#pragma once\n// Generated from the three source PNG files in assets/solitaire/chibi/.\n"]
for name, path in ASSETS:
    if not path.is_file():
        raise SystemExit(f"Missing Solitaire Chibi asset: {path}")
    data = path.read_bytes()
    rows = [",".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    parts.append(f"static const unsigned char {name}[] = {{\n" + ",\n".join(rows) + "\n};\n")
    parts.append(f"static const unsigned int {name}Size = {len(data)};\n")
out.write_text("".join(parts), encoding="ascii")
print(f"Generated {out.name} from {len(ASSETS)} PNG assets.")
