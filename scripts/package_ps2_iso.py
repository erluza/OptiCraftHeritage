#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Crea una ISO9660 bootable de PS2 desde una build limpia de OptiCraft Heritage.

Equivalente al empaquetador .7z: usa el mismo staging limpio (ELF, assets.pak,
newfeatures.pak, proto.pak y data/irx/*.irx) y genera:
    /SYSTEM.CNF;1      -> BOOT2 = cdrom0:\\SLUS_420.69;1
    /SLUS_420.69;1     -> OptiCraft.elf
    /ASSETS.PAK;1      -> assets.pak
    /NEWFEATURES.PAK;1 -> newfeatures.pak
    /PROTO.PAK;1       -> proto.pak (si existe)
    /DATA/IRX/*.IRX;1  -> módulos IRX
    /DATA/VERSION.TXT;1 -> etiqueta de versión (data/.version)

Usa xorriso/mkisofs/genisoimage si están instalados; si no, pycdlib.
Uso:
    python3 scripts/package_ps2_iso.py
    python3 scripts/package_ps2_iso.py --output /ruta/OCH.iso --video-mode PAL

La versión se lee de data/.version (etiqueta interna de la build).
Por defecto genera <version>.iso en el escritorio;
Ej.: data/.version = "OCH PS2 112.2 ELF" -> "OCH PS2 112.2 ISO.iso".
"""

import argparse
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from ps2_release_common import (
    DEFAULT_APP_DIR,
    ROOT,
    archive_label,
    default_version,
    fail,
    find_desktop,
    iso_version,
    prepare_clean_stage,
)

BOOT_NAME = "SLUS_420.69"
VOLUME_ID = "OPTICRAFT_PS2"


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
        help="Ruta del .iso de salida (por defecto: escritorio/<version>.iso)",
    )
    parser.add_argument(
        "--version",
        default=None,
        help="Etiqueta de versión para el nombre del archivo",
    )
    parser.add_argument(
        "--video-mode",
        choices=("NTSC", "PAL"),
        default="NTSC",
        help="Valor VMODE de SYSTEM.CNF (no cambia el modo compilado en el ELF)",
    )
    parser.add_argument(
        "--include-mods",
        action="store_true",
        help="Incluir mods/*.ochpack de la build y /MODS/PACKLIST.TXT (no por defecto)",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Validar la build y listar el contenido ISO sin escribir el archivo",
    )
    return parser.parse_args()


def disc_name(name: str) -> str:
    upper = name.upper()
    if len(upper) > 29 or not re.fullmatch(r"[A-Z0-9_]+\.[A-Z0-9_]+", upper):
        raise ValueError(f"Nombre no representable de forma segura en la ISO: {name}")
    return upper


def system_cnf_bytes(video_mode: str) -> bytes:
    return (
        f"BOOT2 = cdrom0:\\{BOOT_NAME};1\r\n"
        "VER = 1.00\r\n"
        f"VMODE = {video_mode}\r\n"
    ).encode("ascii")


def collect_iso_entries(stage: Path, video_mode: str, include_mods: bool, version: str):
    """Devuelve [(iso_path, source_path_o_None, bytes_o_None), ...]."""
    entries = []
    cnf = system_cnf_bytes(video_mode)
    entries.append(("/SYSTEM.CNF;1", None, cnf))
    entries.append((f"/{BOOT_NAME};1", stage / "OptiCraft.elf", None))
    entries.append(("/ASSETS.PAK;1", stage / "assets.pak", None))
    entries.append(("/DATA/VERSION.TXT;1", None, (version + "\n").encode("utf-8")))
    if (stage / "newfeatures.pak").is_file():
        entries.append(("/NEWFEATURES.PAK;1", stage / "newfeatures.pak", None))
    if (stage / "proto.pak").is_file():
        entries.append(("/PROTO.PAK;1", stage / "proto.pak", None))

    irx_dir = stage / "data" / "irx"
    if irx_dir.is_dir():
        for src in sorted(irx_dir.iterdir()):
            if src.is_file() and src.suffix.lower() == ".irx":
                entries.append((f"/DATA/IRX/{disc_name(src.name)};1", src, None))

    mods_dir = stage / "mods"
    if include_mods and mods_dir.is_dir():
        mods = []
        for src in sorted(mods_dir.iterdir()):
            if src.is_file() and src.suffix.lower() == ".ochpack":
                name = disc_name(src.name)
                if name in mods:
                    raise ValueError(f"Colisión de nombre de mod: {src.name}")
                mods.append(name)
                entries.append((f"/MODS/{name};1", src, None))
        if mods:
            packlist = ("\r\n".join(mods) + "\r\n").encode("ascii")
            entries.append(("/MODS/PACKLIST.TXT;1", None, packlist))

    seen = set()
    for iso_path, _, _ in entries:
        key = iso_path.upper()
        if key in seen:
            raise ValueError(f"Ruta ISO duplicada: {iso_path}")
        seen.add(key)
    return entries


def write_iso_xorriso(entries, output: Path, tool_cmd, tmp_iso: Path) -> None:
    cmd = [
        *tool_cmd,
        "-iso-level",
        "2",
        "-full-iso9660-filenames",
        "-V",
        VOLUME_ID,
        "-sysid",
        "PLAYSTATION",
        "-o",
        str(tmp_iso),
    ]
    if tool_cmd[0] != "xorriso":
        # mkisofs/genisoimage use -graft-points the same way.
        pass
    cmd.append("-graft-points")
    workdir = Path(tempfile.mkdtemp(prefix="opticraft-iso-src-"))
    try:
        for iso_path, source, data in entries:
            if data is not None:
                name = iso_path.lstrip("/").replace(";", "_").replace("/", "_")
                tmp_src = workdir / name
                tmp_src.write_bytes(data)
                source = tmp_src
            graft = iso_path.lstrip("/").replace(";1", "")
            cmd.append(f"{graft}={source}")
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if result.returncode != 0:
            print(result.stdout, file=sys.stderr)
            raise RuntimeError(f"{tool_cmd[0]} falló con código {result.returncode}")
    finally:
        shutil.rmtree(workdir, ignore_errors=True)


def write_iso_pycdlib(entries, output: Path, tmp_iso: Path) -> None:
    try:
        import pycdlib
    except ImportError as error:
        raise RuntimeError(
            "No se encontró xorriso/mkisofs/genisoimage ni pycdlib. "
            "Instala xorriso o ejecuta: python -m pip install pycdlib"
        ) from error

    iso = pycdlib.PyCdlib()
    streams = []
    try:
        iso.new(interchange_level=2, vol_ident=VOLUME_ID, sys_ident="PLAYSTATION")
        created_dirs = {"/"}
        for iso_path, source, data in entries:
            parts = iso_path.strip("/").split("/")
            parent = ""
            for directory in parts[:-1]:
                parent += "/" + directory
                if parent not in created_dirs:
                    iso.add_directory(parent)
                    created_dirs.add(parent)
            if data is not None:
                stream = io.BytesIO(data)
                streams.append(stream)
                iso.add_fp(stream, len(data), iso_path=iso_path)
            else:
                iso.add_file(str(source), iso_path=iso_path)
        with tmp_iso.open("wb") as stream:
            iso.write_fp(stream)
    finally:
        iso.close()
        for stream in streams:
            stream.close()


def main() -> int:
    args = parse_args()
    try:
        version = iso_version(args.version if args.version else default_version(ROOT))
    except ValueError as error:
        fail(str(error))
    label = archive_label(version)
    output = (
        args.output.expanduser().absolute()
        if args.output
        else find_desktop() / f"{label}.iso"
    )
    if output.suffix.lower() != ".iso":
        output = output.with_suffix(".iso")

    print(f"Version: {version}")
    print(f"Build:   {args.app_dir.expanduser().absolute()}")
    print(f"Destino: {output}")

    work = Path(tempfile.mkdtemp(prefix="opticraft-ps2-iso-"))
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
            entries = collect_iso_entries(stage, args.video_mode, args.include_mods, version)
        except ValueError as error:
            fail(str(error))

        print(f"Contenido ISO ({len(entries)} archivos):")
        for iso_path, source, data in entries:
            if data is not None:
                print(f"  {iso_path} (generado, {len(data)} bytes)")
            else:
                print(f"  {iso_path} <- {source.relative_to(stage)}")
        if args.dry_run:
            print("Dry-run: entradas validadas; no se escribió ningún .iso.")
            return 0

        if shutil.which("xorriso"):
            tool_cmd = ["xorriso", "-as", "mkisofs"]
        elif shutil.which("mkisofs"):
            tool_cmd = ["mkisofs"]
        elif shutil.which("genisoimage"):
            tool_cmd = ["genisoimage"]
        else:
            tool_cmd = None

        tmp_iso = output.parent / f".{output.name}.{os.getpid()}.tmp.iso"
        if tmp_iso.exists():
            tmp_iso.unlink()
        output.parent.mkdir(parents=True, exist_ok=True)
        try:
            if tool_cmd is not None:
                write_iso_xorriso(entries, output, tool_cmd, tmp_iso)
            else:
                write_iso_pycdlib(entries, output, tmp_iso)
            if not tmp_iso.is_file() or tmp_iso.stat().st_size == 0:
                fail("La herramienta de ISO no generó el archivo")
            os.replace(tmp_iso, output)
        except Exception as error:
            if tmp_iso.exists():
                tmp_iso.unlink()
            fail(str(error))

        print(
            f"ISO creada: {output} "
            f"({output.stat().st_size / (1024 * 1024):.1f} MiB)"
        )
        return 0
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
