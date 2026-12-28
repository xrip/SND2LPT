"""Build the DOS utility with NASM and Open Watcom 2.0."""
import os
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
os.chdir(root)
out = Path("build/dos")
out.mkdir(parents=True, exist_ok=True)
if os.name == "nt":
    watcom = Path(os.environ.setdefault("WATCOM", r"E:\WATCOM"))
    os.environ["PATH"] = str(watcom / "binnt64") + os.pathsep + os.environ["PATH"]
    os.environ["INCLUDE"] = str(watcom / "h")

subprocess.run(["nasm", "-f", "obj", "-Idos/", "-Wall", "-Wno-reloc-abs-word", "-Wno-reloc-rel-word", "-Werror",
                "-o", out / "snd2lpt.obj", "dos/snd2lpt.asm"], check=True)
subprocess.run(["wcc", "-bt=dos", "-3", "-ms", "-s", "-os", "-zu", "-zc", "-zl", "-zls", "-zq", "-wx",
                "-nt=_TEXT", "-nc=CODE", "-fo=build/dos/mpu401.obj", "common/mpu401.c"], check=True)
for name in ("dos/probe", "dos/flash", "common/voxf"):
    subprocess.run(["wcc", "-bt=dos", "-0", "-ms", "-s", "-ois", "-zl", "-zls", "-zq", "-wx",
                    "-nt=_TAIL", "-nc=CODE", f"-fo=build/dos/{Path(name).name}.obj", name + ".c"], check=True)
subprocess.run(["wlink", "format", "dos", "com", "option", "quiet,nodefaultlibs,map=build/dos/snd2lpt.map",
                "file", "build/dos/snd2lpt.obj,build/dos/mpu401.obj,build/dos/probe.obj,build/dos/flash.obj,build/dos/voxf.obj",
                "name", "dos/SND2LPT.COM"], check=True)
