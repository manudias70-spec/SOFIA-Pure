from pathlib import Path

target = Path("dosbox-pure/dosbox_pure_osd.h")
if not target.is_file():
    raise SystemExit(f"Expected upstream OSD source not found: {target}")

def replace_once(old, new, label):
    data = target.read_text(encoding="utf-8")
    count = data.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one patch point, found {count}")
    target.write_text(data.replace(old, new, 1), encoding="utf-8")

replace_once(
    '''AddFSRow(IT_FILEBROWSE,    0, "[ Cargar contenido ]",     (!boot_rows++));''',
    '''AddFSRow(IT_CLOSEOSD,      0, "[ Return to Commander ]", (!boot_rows++));''',
    "main-menu return entry",
)

replace_once(
    '''\t\t\tif (!dbp_strict_mode) list.emplace_back(IT_COMMANDLINE, 0, "Ir a la línea de comandos");
\t\t\tif (!DBP_FullscreenOSD) list.emplace_back(IT_CLOSEOSD, 0, "Cerrar menú");
\t\t\tif (list.back().type == IT_NONE) list.pop_back();

\t\t\t#ifdef DBP_STANDALONE
\t\t\tlist.emplace_back(IT_NONE);
\t\t\tlist.emplace_back(IT_EXITDBPS, 0, "Salir de DOSBox Pure");
\t\t\t#endif''',
    '''\t\t\t#ifdef DBP_STANDALONE
\t\t\tlist.emplace_back(IT_CLOSEOSD, 0, "Return to Commander");
\t\t\t#else
\t\t\tif (!dbp_strict_mode) list.emplace_back(IT_COMMANDLINE, 0, "Ir a la línea de comandos");
\t\t\tif (!DBP_FullscreenOSD) list.emplace_back(IT_CLOSEOSD, 0, "Cerrar menú");
\t\t\tif (list.back().type == IT_NONE) list.pop_back();
\t\t\t#endif''',
    "standalone main-menu actions",
)
replace_once(
    '''if (dbp_strict_mode && (ok_type == IT_BOOTOS || ok_type == IT_INSTALLOS || ok_type == IT_RUNSHELL || ok_type == IT_COMMANDLINE || (ok_type == IT_CLOSEOSD && DBP_FullscreenOSD))) return;''',
    '''if (dbp_strict_mode && (ok_type == IT_BOOTOS || ok_type == IT_INSTALLOS || ok_type == IT_RUNSHELL || ok_type == IT_COMMANDLINE)) return;''',
    "fullscreen return under Strict Mode",
)
