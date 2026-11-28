from pathlib import Path

# GPLv3 requires modified files to carry a prominent notice describing the changes.
# Keep this list synchronized with the patch scripts and inline build edits in build.yml.
FILES = [
    Path("main/main.cpp"),
    Path("dosbox-pure/dosbox_pure_osd.h"),
    Path("dosbox-pure/dosbox_pure_libretro.cpp"),
    Path("dosbox-pure/dosbox_pure_sta.h"),
    Path("dosbox-pure/core_options.h"),
    Path("dosbox-pure/src/dosbox.cpp"),
    Path("dosbox-pure/src/hardware/sblaster.cpp"),
    Path("dosbox-pure/src/hardware/emu8k.cpp"),
    Path("dosbox-pure/include/emu8k.h"),
    Path("ZillaLib/Include/ZL_Surface.h"),
    Path("ZillaLib/Source/ZL_Surface.cpp"),
    Path("imgui/backends/imgui_impl_opengl3.h"),
    Path("imgui/backends/imgui_impl_opengl3.cpp"),
]

MARKER = (
    "/* SOFIA-Pure modification notice (2026-11-28): this file is modified "
    "by SOFIA-Pure patches/build integration. See the repository's "
    "THIRD-PARTY-NOTICES.md, patches/, and tools/ for details. */\n"
)

for path in FILES:
    if not path.is_file():
        raise SystemExit(f"Expected patched source file is missing: {path}")
    source = path.read_text(encoding="utf-8")
    if "SOFIA-Pure modification notice (2026-11-28)" not in source:
        path.write_text(MARKER + source, encoding="utf-8", newline="\n")
