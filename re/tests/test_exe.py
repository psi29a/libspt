# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

import pytest

from libspt_re.emu import Emu
from libspt_re.exe import ENV_VAR, ExeNotFoundError, GameExe


def test_missing_configured_exe(monkeypatch, tmp_path):
    monkeypatch.setenv(ENV_VAR, str(tmp_path / "missing.exe"))
    with pytest.raises(ExeNotFoundError):
        GameExe.locate()


def test_real_exe_maps_without_running_it():
    """Runs only where the person's own executable is installed; CI has none."""
    try:
        exe = GameExe.locate()
    except ExeNotFoundError:
        pytest.skip("no game executable on this machine")
    emu = Emu.from_exe(exe)
    code = next(section for section in exe.sections if section.executable)
    assert emu.read(code.virtual_address, 16) == code.data[:16]
