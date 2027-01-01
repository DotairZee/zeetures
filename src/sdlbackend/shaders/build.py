#!/usr/bin/env python3
"""Compiles the shaders here for every system into compiled.h, which is committed:
building Zeetures needs none of these tools.

  build.py            needs glslangValidator, spirv-cross and dxc on the PATH
                      (or in the folder given by ZT_SHADER_TOOLS)

SPIR-V is for Vulkan (Linux, Windows), DXIL for Direct3D 12 (Windows), MSL for
Metal (macOS): what SDL_shadercross makes, by the same tools. Run it after any
change to a .frag or .glsl file.
"""
import os, pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
SHADERS = ["seasons", "shine", "spread", "finish", "enlarge", "sharpen"]
if os.environ.get("ZT_SHADER_TOOLS"):
    os.environ["PATH"] = os.environ["ZT_SHADER_TOOLS"] + os.pathsep + os.environ["PATH"]

def run(*a):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{' '.join(map(str, a))}\n{r.stdout}{r.stderr}")
    return r.stdout

def array(name, data):
    lines = [", ".join(str(b) for b in data[i:i + 32]) for i in range(0, len(data), 32)]
    return f"static const unsigned char {name}[] = {{\n" + ",\n".join(lines) + "};\n"

out = ["// Made by build.py from the .frag files beside it: do not edit.\n#pragma once\n\n"]
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    for s in SHADERS:
        spv, hlsl, msl, dxil = (t / f"{s}.{e}" for e in ("spv", "hlsl", "msl", "dxil"))
        run("glslangValidator", "-V", "--target-env", "vulkan1.0", "-g0", "-Os", "-o", spv, HERE / f"{s}.frag")
        run("spirv-cross", spv, "--hlsl", "--shader-model", "60", "--output", hlsl)
        run("dxc", "-T", "ps_6_0", "-E", "main", "-O3", "-Qstrip_debug", "-Fo", dxil, hlsl)
        # (Direct3D joins the vertex shader's outputs to these inputs by place:
        # a shader that left v_color unused would lose it, and draw nothing,
        # without a word. Found on 2027-01-01, when Windows had no glow.)
        inputs = run("dxc", "-dumpbin", dxil).split("; Input signature:")[1].split("; Output signature:")[0]
        rows = re.findall(r"^; TEXCOORD +(\d) +\S+ +(\d)", inputs, re.M)
        if rows != [("0", "0"), ("1", "1")]:
            sys.exit(f"{s}.frag must read both v_color and v_uv (Direct3D got {rows})")
        # (SDL gives Metal the uniforms at buffer 0, and textures and samplers
        # in the order of their bindings)
        run("spirv-cross", spv, "--msl", "--msl-version", "20000", "--msl-decoration-binding", "--output", msl)
        for kind, f in (("spirv", spv), ("dxil", dxil), ("msl", msl)):
            out.append(array(f"{s}_{kind}", f.read_bytes()))
(HERE / "compiled.h").write_text("".join(out))
print("compiled.h:", (HERE / "compiled.h").stat().st_size, "bytes")
