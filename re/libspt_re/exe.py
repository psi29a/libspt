# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Find the game's executable on this machine and say what it is.

The executable is read from the person's own installation and never copied,
changed or committed (LEGAL.md).
"""

from __future__ import annotations

import hashlib
import os
import sys
from dataclasses import dataclass
from pathlib import Path

import pefile

ENV_VAR = "LIBSPT_GAME_EXE"
DEFAULT_PATHS = (Path.home() / ".local/share/Steam/steamapps/common/Oblivion/Oblivion.exe",)
STEAMSTUB_SECTION = ".bind"


class ExeNotFoundError(FileNotFoundError):
    pass


@dataclass(frozen=True)
class Section:
    name: str
    virtual_address: int
    virtual_size: int
    data: bytes
    executable: bool


@dataclass(frozen=True)
class GameExe:
    path: Path
    sha256: str
    image_base: int
    entry_point: int
    sections: tuple[Section, ...]
    imports: dict[int, str]

    @classmethod
    def locate(cls) -> GameExe:
        """$LIBSPT_GAME_EXE, else the first default install path that exists."""
        if configured := os.environ.get(ENV_VAR):
            path = Path(configured)
            if not path.is_file():
                raise ExeNotFoundError(f"{ENV_VAR}={configured} is not a file")
            return cls.load(path)
        for path in DEFAULT_PATHS:
            if path.is_file():
                return cls.load(path)
        raise ExeNotFoundError(f"no game executable: set {ENV_VAR} to your own copy")

    @classmethod
    def load(cls, path: Path) -> GameExe:
        raw = path.read_bytes()
        pe = pefile.PE(data=raw, fast_load=True)
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
        image_base = pe.OPTIONAL_HEADER.ImageBase
        sections = tuple(
            Section(
                name=section.Name.rstrip(b"\0").decode("ascii", "replace"),
                virtual_address=image_base + section.VirtualAddress,
                virtual_size=max(section.Misc_VirtualSize, section.SizeOfRawData),
                data=section.get_data(),
                executable=bool(section.Characteristics & pefile.SECTION_CHARACTERISTICS["IMAGE_SCN_MEM_EXECUTE"]),
            )
            for section in pe.sections
        )
        imports: dict[int, str] = {}
        for library in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
            dll = library.dll.decode("ascii", "replace")
            for symbol in library.imports:
                name = symbol.name.decode("ascii", "replace") if symbol.name else f"#{symbol.ordinal}"
                imports[symbol.address] = f"{dll}!{name}"
        return cls(
            path=path,
            sha256=hashlib.sha256(raw).hexdigest(),
            image_base=image_base,
            entry_point=image_base + pe.OPTIONAL_HEADER.AddressOfEntryPoint,
            sections=sections,
            imports=imports,
        )

    def section_at(self, address: int) -> Section | None:
        return next(
            (s for s in self.sections if s.virtual_address <= address < s.virtual_address + s.virtual_size), None
        )

    @property
    def has_steamstub(self) -> bool:
        return any(section.name == STEAMSTUB_SECTION for section in self.sections)


def main() -> None:
    try:
        exe = GameExe.locate() if len(sys.argv) < 2 else GameExe.load(Path(sys.argv[1]))
    except ExeNotFoundError as error:
        sys.exit(str(error))
    print(f"path       {exe.path}")
    print(f"sha256     {exe.sha256}")
    print(f"image base 0x{exe.image_base:08x}")
    entry = exe.section_at(exe.entry_point)
    print(f"entry      0x{exe.entry_point:08x} in {entry.name if entry else '?'}")
    for section in exe.sections:
        kind = "code" if section.executable else "data"
        print(f"  {section.name:8} 0x{section.virtual_address:08x} {section.virtual_size:#10x} {kind}")
    print(f"imports    {len(exe.imports)}")
    if exe.has_steamstub:
        print("SteamStub  present: the tools never run or remove it (CLEANROOM.md, 'Executables')")
