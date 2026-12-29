#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Shared helpers for clean OptiCraft Heritage PS2 release packaging.

Adapted from OCH-EX's tools/package_ps2_7z.py clean-staging approach:
only runtime build output is included; saves, options, configs, user music,
texture/skin packs, old archives, logs and source trees are never staged.
"""

import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_APP_DIR = ROOT / "bin" / "ps2" / "usb" / "MCBETA"
FALLBACK_LABEL = "OCH PS2"

REQUIRED_IRX = (
    "audsrv.irx",
    "netman.irx",
    "ps2dev9.irx",
    "ps2kbd.irx",
    "ps2mouse.irx",
    "smap.irx",
    "usbd.irx",
)


def fail(msg: str) -> None:
    print(f"ERROR: {msg}", file=sys.stderr)
    sys.exit(1)


def find_desktop() -> Path:
    env = os.environ.get("DESKTOP_DIR", "")
    if env:
        p = Path(env).expanduser()
        if p.is_dir():
            return p
        fail(f"DESKTOP_DIR no existe: {p}")

    try:
        out = subprocess.check_output(
            ["xdg-user-dir", "DESKTOP"], text=True, stderr=subprocess.DEVNULL
        ).strip()
        if out:
            p = Path(out)
            if p.is_dir():
                return p
    except Exception:
        pass

    for name in ("Escritorio", "Desktop"):
        p = Path.home() / name
        if p.is_dir():
            return p
    fail("no se encontró el escritorio (Escritorio/Desktop). Define DESKTOP_DIR=/ruta o usa --output")


def read_version(repo: Path = ROOT) -> str:
    """Return the internal build label stored in repo/data/.version."""
    version_path = repo / "data" / ".version"
    if not version_path.is_file():
        raise ValueError(f"No existe {version_path}")
    lines = version_path.read_text(encoding="utf-8", errors="replace").splitlines()
    version = lines[0].strip() if lines else ""
    if not version:
        raise ValueError(f"{version_path} está vacío")
    return version


def default_version(repo: Path = ROOT) -> str:
    return read_version(repo)


def base_version(version: str) -> str:
    """Strip a trailing build-format tag (ELF / ISO) from a version label."""
    return re.sub(r"\s+(?:ELF|ISO)\s*$", "", version.strip(), flags=re.IGNORECASE).strip()


def elf_version(version: str) -> str:
    return f"{base_version(version)} ELF"


def iso_version(version: str) -> str:
    return f"{base_version(version)} ISO"


def archive_label(version: str) -> str:
    label = re.sub(r'[\\/:*?"<>|\r\n\t]+', "_", version).strip()
    return label or FALLBACK_LABEL


def require_file(path: Path) -> None:
    if not path.is_file() or path.stat().st_size == 0:
        raise ValueError(
            f"Falta el archivo o está vacío: {path}\n"
            "Compila primero con: cmake --build build/ps2-release --parallel"
        )
    if path.stat().st_size >= 2**32:
        raise ValueError(f"El archivo supera el límite de 4 GiB del formato: {path}")


def validate_elf(path: Path) -> None:
    require_file(path)
    with path.open("rb") as stream:
        header = stream.read(52)
    if (
        len(header) != 52
        or header[:6] != b"\x7fELF\x01\x01"
        or struct.unpack_from("<HH", header, 16) != (2, 8)
    ):
        raise ValueError(f"No es un ejecutable MIPS little-endian de 32 bits: {path}")


def validate_pak(path: Path) -> None:
    require_file(path)
    size = path.stat().st_size
    with path.open("rb") as stream:
        header = stream.read(32)
        if len(header) != 32:
            raise ValueError(f"Pak truncado: {path}")
        magic, version, count, table, names, names_size, _, _ = struct.unpack(
            ">4s7I", header
        )
        if (
            magic != b"MCPK"
            or version != 1
            or not 0 < count <= 100000
            or table < 32
            or names < table + count * 16
            or not 0 < names_size <= 16 * 1024 * 1024
            or names + names_size > size
        ):
            raise ValueError(f"Pak MCPK v1 inválido: {path}")


def _copy_file(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def prepare_clean_stage(
    app_dir: Path,
    stage: Path,
    repo: Path = ROOT,
    include_mods: bool = False,
    version_label: str = None,
) -> dict:
    """Stage only runtime files in the layout used by the USB/ELF package.

    Returns a dict with the copied root items and metadata.
    """
    app_dir = app_dir.expanduser().resolve()
    if not app_dir.is_dir():
        raise ValueError(f"No existe el directorio de la build: {app_dir}")

    elf = app_dir / "OptiCraft.elf"
    pak = app_dir / "assets.pak"
    validate_elf(elf)
    validate_pak(pak)

    newfeatures = app_dir / "newfeatures.pak"
    if not newfeatures.is_file():
        newfeatures = repo / "newfeatures.pak"
    if not newfeatures.is_file():
        raise ValueError(
            "Falta newfeatures.pak en la build (y tampoco está en la raíz del repo)"
        )
    validate_pak(newfeatures)

    proto = app_dir / "proto.pak"
    if not proto.is_file():
        proto = repo / "resources" / "proto" / "proto.pak"
    if proto.is_file():
        validate_pak(proto)

    irx_dir = app_dir / "data" / "irx"
    if not irx_dir.is_dir():
        raise ValueError(
            f"Falta el directorio de módulos IRX: {irx_dir}\n"
            "Ejecuta una build PS2 completa para generarlo."
        )
    missing_irx = [name for name in REQUIRED_IRX if not (irx_dir / name).is_file()]
    if missing_irx:
        raise ValueError(
            f"Faltan módulos IRX en {irx_dir}: {', '.join(missing_irx)}"
        )

    stage.mkdir(parents=True, exist_ok=True)
    copied = []

    _copy_file(elf, stage / "OptiCraft.elf")
    copied.append("OptiCraft.elf")
    _copy_file(pak, stage / "assets.pak")
    copied.append("assets.pak")
    _copy_file(newfeatures, stage / "newfeatures.pak")
    copied.append("newfeatures.pak")
    if proto.is_file():
        _copy_file(proto, stage / "proto.pak")
        copied.append("proto.pak")

    version = version_label if version_label else elf_version(read_version(repo))
    stage_data = stage / "data"
    stage_irx = stage_data / "irx"
    stage_irx.mkdir(parents=True, exist_ok=True)
    (stage_data / ".version").write_text(version + "\n", encoding="utf-8")
    irx_files = sorted(p for p in irx_dir.iterdir() if p.is_file() and p.suffix.lower() == ".irx")
    for src in irx_files:
        _copy_file(src, stage_irx / src.name)
    copied.append("data")

    mods = []
    if include_mods:
        mods_dir = app_dir / "mods"
        if mods_dir.is_dir():
            stage_mods = stage / "mods"
            for src in sorted(mods_dir.iterdir()):
                if src.is_file() and src.suffix.lower() == ".ochpack":
                    _copy_file(src, stage_mods / src.name)
                    mods.append(src.name)
            if mods:
                copied.append("mods")

    return {
        "version": version,
        "app_dir": app_dir,
        "copied": copied,
        "irx": [p.name for p in irx_files],
        "mods": mods,
        "has_proto": proto.is_file(),
    }


def check_7z() -> str:
    for name in ("7z", "7zz", "7za"):
        found = shutil.which(name)
        if found:
            return found
    fail("no se encontró el comando 7z (p7zip/7-Zip). Instálalo antes de empaquetar.")
    return ""
