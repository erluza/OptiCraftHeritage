#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Empaqueta la build PS2 de OptiCraft Heritage en un .7z limpio.

Adaptado del empaquetador de OCH-EX (tools/package_ps2_7z.py):
incluye solo la build en ejecución (ELF, paks y módulos IRX) y descarta
estado de usuario (saves, options.txt, mods.txt, musicplayer.cfg, music/,
texturepacks, skinpacks, mundos, logs y archivos .7z viejos).

Uso:
    python3 scripts/package_ps2_7z.py
    python3 scripts/package_ps2_7z.py --output /ruta/paquete.7z
    python3 scripts/package_ps2_7z.py --app-dir bin/ps2/usb/MCBETA --version "OCH PS2 112.2"

La versión se lee de data/.version (etiqueta interna de la build).
Nombre por defecto:
    <version> ELF.7z en el escritorio (DESKTOP_DIR o xdg-user-dir).
    Ej.: data/.version = "OCH PS2 112.2 ELF" -> "OCH PS2 112.2 ELF.7z"
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from ps2_release_common import (
    DEFAULT_APP_DIR,
    ROOT,
    archive_label,
    check_7z,
    default_version,
    elf_version,
    fail,
    find_desktop,
    prepare_clean_stage,
)


def parse_args():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument(
        "--app-dir",
        type=Path,
        default=DEFAULT_APP_DIR,
        help=f"Directorio de la build PS2 (por defecto: {DEFAULT_APP_DIR})",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=None,
        help="Ruta del .7z de salida (por defecto: escritorio/<version> ELF.7z)",
    )
    parser.add_argument(
        "--version",
        default=None,
        help="Etiqueta de versión para el nombre del archivo (por defecto se lee de data/.version)",
    )
    parser.add_argument(
        "--include-mods",
        action="store_true",
        help="Incluir también mods/*.ochpack de la build (no se incluyen por defecto)",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Validar la build y mostrar el staging sin comprimir",
    )
    return parser.parse_args()


def run_seven_zip(stage: Path, archive: Path, items, work: Path) -> None:
    sevenzip = check_7z()
    archive.parent.mkdir(parents=True, exist_ok=True)
    tmp_archive = archive.parent / f".{archive.name}.{os.getpid()}.tmp"
    if tmp_archive.exists():
        tmp_archive.unlink()

    cmd = [
        sevenzip,
        "a",
        "-t7z",
        "-mx=5",
        "-bsp1",
        "-bso1",
        "-bse1",
        "-y",
        str(tmp_archive),
        *items,
    ]
    print("Progreso: 5% - comprimiendo...", flush=True)
    proc = subprocess.Popen(
        cmd, cwd=str(stage), stdout=subprocess.PIPE, stderr=subprocess.STDOUT
    )
    assert proc.stdout is not None
    text_buf = ""
    pos = 0
    last_pct = -1
    try:
        while True:
            chunk = proc.stdout.read(256)
            if not chunk:
                break
            text_buf += chunk.decode("latin1", errors="replace")
            while True:
                pct_pos = text_buf.find("%", pos)
                if pct_pos < 0:
                    break
                start = pct_pos - 1
                while start >= 0 and text_buf[start].isdigit():
                    start -= 1
                digits = text_buf[start + 1 : pct_pos]
                pos = pct_pos + 1
                if not digits:
                    continue
                try:
                    pct = int(digits)
                except ValueError:
                    continue
                if 0 <= pct <= 100 and pct != last_pct:
                    last_pct = pct
                    shown = 5 + (pct * 94) // 100
                    if pct == 100:
                        shown = 99
                    print(f"Progreso: {shown}% - comprimiendo ({pct}%)", flush=True)
        rc = proc.wait()
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()

    if rc != 0:
        if tmp_archive.exists():
            tmp_archive.unlink()
        fail(f"7z falló con código {rc}")

    if not tmp_archive.is_file():
        fail(f"7z no generó el archivo temporal {tmp_archive}")

    os.replace(tmp_archive, archive)
    print(
        f"Progreso: 100% - listo: {archive} "
        f"({archive.stat().st_size / (1024 * 1024):.1f} MiB)",
        flush=True,
    )


def main() -> int:
    args = parse_args()
    try:
        version = elf_version(args.version if args.version else default_version(ROOT))
    except ValueError as error:
        fail(str(error))
    label = archive_label(version)
    archive = (
        args.output.expanduser().absolute()
        if args.output
        else find_desktop() / f"{label}.7z"
    )
    if archive.suffix.lower() != ".7z":
        archive = archive.with_suffix(".7z")

    print(f"Version: {version}")
    print(f"Build:   {args.app_dir.expanduser().absolute()}")
    print(f"Destino: {archive}")
    print("Progreso: 0% - preparando staging...", flush=True)

    work = Path(tempfile.mkdtemp(prefix="opticraft-ps2-pkg-"))
    try:
        stage = work / "stage"
        try:
            info = prepare_clean_stage(
                args.app_dir,
                stage,
                ROOT,
                include_mods=args.include_mods,
                version_label=version,
            )
        except ValueError as error:
            fail(str(error))

        files = [p for p in stage.rglob("*") if p.is_file()]
        total_bytes = sum(p.stat().st_size for p in files)
        print(
            f"Progreso: 5% - staging listo ({len(files)} archivos, "
            f"{total_bytes / (1024 * 1024):.1f} MiB)",
            flush=True,
        )
        print("Incluye: " + ", ".join(info["copied"]))
        if info["mods"]:
            print("Mods incluidos: " + ", ".join(info["mods"]))

        if args.dry_run:
            print("Dry-run: entradas validadas; no se escribió ningún .7z.")
            return 0

        run_seven_zip(stage, archive, info["copied"], work)
        return 0
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
