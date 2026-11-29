#!/usr/bin/env python3
"""Extract and validate the actual GLSL strings embedded in gles2_renderer.cpp."""
from __future__ import annotations

import ast
import re
import subprocess
import sys
import tempfile
from pathlib import Path


def extract_shader(source: str, symbol: str) -> str:
    match = re.search(
        rf"constexpr\\s+char\\s+{re.escape(symbol)}\\[\\]\\s*=\\s*(.*?);",
        source,
        flags=re.DOTALL,
    )
    if match is None:
        raise RuntimeError(f"Could not find embedded shader {symbol}")
    literals = re.findall(r'"(?:\\\\.|[^"\\\\])*"', match.group(1))
    if not literals:
        raise RuntimeError(f"No C++ string literals found for {symbol}")
    return "".join(ast.literal_eval(literal) for literal in literals)


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: validate_embedded_gles2_shaders.py <renderer.cpp> <glslangValidator>", file=sys.stderr)
        return 2
    source = Path(sys.argv[1]).read_text(encoding="utf-8")
    validator = sys.argv[2]
    shaders = (
        ("kVertexShader", "vert"),
        ("kFragmentShader", "frag"),
    )
    with tempfile.TemporaryDirectory(prefix="yakumo-gles2-shaders-") as temporary:
        root = Path(temporary)
        for symbol, stage in shaders:
            shader = root / f"{symbol}.{stage}"
            shader.write_text(extract_shader(source, symbol), encoding="utf-8")
            print(f"Validating {symbol} ({stage})")
            subprocess.run([validator, "-S", stage, str(shader)], check=True)
    print("PASS: embedded GLES2 vertex and fragment shaders")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
