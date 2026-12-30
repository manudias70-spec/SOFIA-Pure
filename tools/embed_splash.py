#!/usr/bin/env python3
"""Convert the project splash PNG into a self-contained C++ byte array."""
from pathlib import Path

root = Path(__file__).resolve().parent.parent
source = root / "SOFIA-Splash.png"
target = root / "sofia_splash.h"

data = source.read_bytes()
if not data.startswith(b"\x89PNG\r\n\x1a\n"):
    raise SystemExit("SOFIA-Splash.png is not a valid PNG file")

with target.open("w", encoding="ascii", newline="\n") as out:
    out.write("// Generated from SOFIA-Splash.png by tools/embed_splash.py. Do not edit.\n")
    out.write("#ifndef SOFIA_SPLASH_H\n#define SOFIA_SPLASH_H\n")
    out.write("static const unsigned char sofia_splash_png[] = {\n")
    for offset in range(0, len(data), 16):
        chunk = data[offset:offset + 16]
        out.write("    " + ", ".join("0x%02X" % byte for byte in chunk) + ",\n")
    out.write("};\n#endif // SOFIA_SPLASH_H\n")

print(f"Embedded {len(data)} bytes from {source.name} into {target.name}")


win3x_source = root / "SOFI_Win3x_Splash_Panel.png"
win3x_target = root / "sofi_win3x_splash.h"
win3x_data = win3x_source.read_bytes()
if not win3x_data.startswith(b"\x89PNG\r\n\x1a\n"):
    raise SystemExit("SOFI_Win3x_Splash_Panel.png is not a valid PNG file")

with win3x_target.open("w", encoding="ascii", newline="\n") as out:
    out.write("// Generated from SOFI_Win3x_Splash_Panel.png by tools/embed_splash.py. Do not edit.\n")
    out.write("#ifndef SOFI_WIN3X_SPLASH_H\n#define SOFI_WIN3X_SPLASH_H\n")
    out.write("static const unsigned char sofi_win3x_splash_png[] = {\n")
    for offset in range(0, len(win3x_data), 16):
        chunk = win3x_data[offset:offset + 16]
        out.write("    " + ", ".join("0x%02X" % byte for byte in chunk) + ",\n")
    out.write("};\n#endif // SOFI_WIN3X_SPLASH_H\n")

print(f"Embedded {len(win3x_data)} bytes from {win3x_source.name} into {win3x_target.name}")


os2_source = root / "assets" / "os2" / "OS2_Warp4_Welcome.png"
os2_target = root / "sofi_os2_warp4_welcome.h"
os2_data = os2_source.read_bytes()
if not os2_data.startswith(b"\\x89PNG\\r\\n\\x1a\\n"):
    raise SystemExit("assets/os2/OS2_Warp4_Welcome.png is not a valid PNG file")

with os2_target.open("w", encoding="ascii", newline="\\n") as out:
    out.write("// Generated from assets/os2/OS2_Warp4_Welcome.png by tools/embed_splash.py. Do not edit.\\n")
    out.write("#ifndef SOFI_OS2_WARP4_WELCOME_H\\n#define SOFI_OS2_WARP4_WELCOME_H\\n")
    out.write("static const unsigned char sofi_os2_warp4_welcome_png[] = {\\n")
    for offset in range(0, len(os2_data), 16):
        chunk = os2_data[offset:offset + 16]
        out.write("    " + ", ".join("0x%02X" % byte for byte in chunk) + ",\\n")
    out.write("};\\n#endif // SOFI_OS2_WARP4_WELCOME_H\\n")

print(f"Embedded {len(os2_data)} bytes from {os2_source.name} into {os2_target.name}")

skin_source = root / "neon_blue.jpg"
skin_target = root / "neon_blue.h"
skin_data = skin_source.read_bytes()
if not skin_data.startswith(b"\xFF\xD8\xFF"):
    raise SystemExit("neon_blue.jpg is not a valid JPEG file")

with skin_target.open("w", encoding="ascii", newline="\n") as out:
    out.write("// Generated from neon_blue.jpg by tools/embed_splash.py. Do not edit.\n")
    out.write("#ifndef NEON_BLUE_H\n#define NEON_BLUE_H\n")
    out.write("static const unsigned char neon_blue_jpg[] = {\n")
    for offset in range(0, len(skin_data), 16):
        chunk = skin_data[offset:offset + 16]
        out.write("    " + ", ".join("0x%02X" % byte for byte in chunk) + ",\n")
    out.write("};\n#endif // NEON_BLUE_H\n")

print(f"Embedded {len(skin_data)} bytes from {skin_source.name} into {skin_target.name}")
