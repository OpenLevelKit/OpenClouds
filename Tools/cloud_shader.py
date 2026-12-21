"""Expand the HLSL shared by the Unreal authoring commandlet and asset checks."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent / "Shading"
INCLUDE = re.compile(r"// @([A-Za-z][A-Za-z0-9_]*)")


def source(name):
    code = (ROOT / (name + ".hlsl")).read_text(encoding="utf-8")
    return INCLUDE.sub(lambda match: source(match[1]), code)
