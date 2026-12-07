from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = [
    ("SofiSolitaireChibiJackJpg", ROOT / "assets/solitaire/chibi/SOFI_J_Aventurera_sin_palo.jpg"),
    ("SofiSolitaireChibiQueenJpg", ROOT / "assets/solitaire/chibi/SOFI_Q_Cientifica_sin_palo.jpg"),
    ("SofiSolitaireChibiKingJpg", ROOT / "assets/solitaire/chibi/Gatito_K_Rey_sin_palo.jpg"),
    ("SofiSolitaireChibiBackgroundJpg", ROOT / "assets/solitaire/chibi/sofi_solitaire_chibi_fondo_lavanda.jpg"),
]
out = ROOT / "sofi_solitaire_chibi_assets.h"
parts = ["#pragma once\n// Generated from JPEG artwork for SOFI Solitaire.\n"]
for name, path in ASSETS:
    if not path.is_file():
        raise SystemExit(f"Missing Solitaire Chibi JPEG asset: {path}")
    data = path.read_bytes()
    rows = [",".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    parts.append(f"static const unsigned char {name}[] = {{\n" + ",\n".join(rows) + "\n};\n")
    parts.append(f"static const unsigned int {name}Size = {len(data)};\n")
out.write_text("".join(parts), encoding="ascii")
print(f"Generated {out.name} from {len(ASSETS)} JPEG portraits.")
