from pathlib import Path

target = Path("dosbox-pure/dosbox_pure_osd.h")
if not target.is_file():
    raise SystemExit(f"Expected upstream OSD source not found: {target}")

data = target.read_text(encoding="utf-8")

def replace_once(old, new, label):
    global data
    count = data.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one patch point, found {count}")
    data = data.replace(old, new, 1)

# Keep the original IT_FILEBROWSE behavior. Change only the visible label.
replace_once(
    'AddFSRow(IT_FILEBROWSE,    0, "[ Cargar contenido ]",     (!boot_rows++));',
    'AddFSRow(IT_FILEBROWSE,    0, "[ Ir a Commander ]",   (!boot_rows++));',
    "Commander menu label",
)

# Remove the command-line entry only. Keep the original Close Menu entry untouched.
replace_once(
    '\t\t\tif (!dbp_strict_mode) list.emplace_back(IT_COMMANDLINE, 0, "Ir a la línea de comandos");\n',
    '',
    "Go to Command Line entry",
)

# Remove Exit DOSBox Pure only from the main menu. Keep Close Menu untouched.
replace_once(
    '\t\t\tif (!DBP_FullscreenOSD) list.emplace_back(IT_CLOSEOSD, 0, "Cerrar menú");\n'
    '\t\t\tif (list.back().type == IT_NONE) list.pop_back();\n'
    '\t\t\t#ifdef DBP_STANDALONE\n'
    '\t\t\tlist.emplace_back(IT_NONE);\n'
    '\t\t\tlist.emplace_back(IT_EXITDBPS, 0, "Salir de DOSBox Pure");\n'
    '\t\t\t#endif',
    '\t\t\tif (!DBP_FullscreenOSD) list.emplace_back(IT_CLOSEOSD, 0, "Cerrar menú");\n'
    '\t\t\tif (list.back().type == IT_NONE) list.pop_back();',
    "Exit DOSBox Pure entry in main menu",
)

target.write_text(data, encoding="utf-8")
print("Commander menu patch applied: Load Content renamed; command line and exit entries removed.")
