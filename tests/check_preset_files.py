#!/usr/bin/env python3
"""Every preset file in <plugin folder>/Presets, loaded into the x86 build as MPC would, gives the sound the PRESET menu
gives for that name, and leaves VOLUME and QUALITY alone.   tests/check_preset_files.py <acid303.so> <plugin folder>"""
import ctypes as C
import glob
import os
import sys
import tempfile

sys.path.insert(0, os.environ.get("MPC_VST_TOOLS", os.path.expanduser("~/mpc-vst-plugins-postlaunch/tools")))
import xpl  # noqa: E402

P = C.c_void_p


class AE(C.Structure):
    pass


DISP = C.CFUNCTYPE(C.c_ssize_t, C.POINTER(AE), C.c_int32, C.c_int32, C.c_ssize_t, P, C.c_float)
SETP = C.CFUNCTYPE(None, C.POINTER(AE), C.c_int32, C.c_float)
GETP = C.CFUNCTYPE(C.c_float, C.POINTER(AE), C.c_int32)
AE._fields_ = [("magic", C.c_int32), ("dispatcher", DISP), ("process", P), ("setParameter", SETP), ("getParameter", GETP),
               ("numPrograms", C.c_int32), ("numParams", C.c_int32)]
MASTER = C.CFUNCTYPE(C.c_ssize_t, P, C.c_int32, C.c_int32, C.c_ssize_t, P, C.c_float)
master = MASTER(lambda *a: 2400 if a[1] == 1 else 0)


def main(so, folder):
    os.environ["MPC_PLUGIN_FOLDER"] = tempfile.mkdtemp()   # no user presets
    lib = C.CDLL(os.path.abspath(so))
    lib.VSTPluginMain.restype = C.POINTER(AE)

    def new():
        e = lib.VSTPluginMain(master)
        return e, e.contents

    def text(e, a, op, index):
        b = C.create_string_buffer(64)
        a.dispatcher(e, op, index, 0, C.cast(b, P), 0)
        return b.value.decode()

    e, a = new()
    programs = {text(e, a, 29, i): i for i in range(a.numPrograms)}   # effGetProgramNameIndexed
    names = [text(e, a, 8, i) for i in range(a.numParams)]            # effGetParamName
    volume, quality = names.index("Volume"), names.index("Quality")
    files = sorted(glob.glob(os.path.join(glob.escape(folder), "Presets", "*.xpl")))
    bad = 0
    for path in files:
        name = os.path.basename(path)[5:-4]
        raw = open(path, encoding="utf-8").read()
        blob = xpl.b64dec(raw.split("<state>")[1].split("</state>")[0])
        chunk = blob[160:160 + int.from_bytes(blob[156:160], "big")]
        if name == "Default":
            assert chunk == b"\0"
            continue
        results = []
        for how in ("file", "menu"):
            e, a = new()
            a.setParameter(e, volume, 0.31)
            a.setParameter(e, quality, 1.0)
            for i in range(29):
                if i not in (volume, quality):
                    a.setParameter(e, i, 0.77)
            if how == "file":
                buf = C.create_string_buffer(chunk, len(chunk))
                assert a.dispatcher(e, 24, 0, len(chunk), C.cast(buf, P), 0) == 1, name   # effSetChunk
            else:
                if programs[name] == 0:                       # picking the picked program does nothing: leave it first
                    a.dispatcher(e, 2, 0, 1, None, 0)
                a.dispatcher(e, 2, 0, programs[name], None, 0)                            # effSetProgram
            results.append([a.getParameter(e, i) for i in range(29)])
            a.dispatcher(e, 1, 0, 0, None, 0)
        # the retired switches (21-23) are in neither: the file's load leaves or derives them, they sound the same
        diff = [names[i] for i in range(29) if i not in (21, 22, 23) and abs(results[0][i] - results[1][i]) > 1e-5]
        kept = all(abs(results[0][i] - v) < 1e-6 for i, v in ((volume, 0.31), (quality, 1.0)))
        if diff or not kept:
            bad += 1
            print("  %s: differs in %s, VOLUME / QUALITY kept: %s" % (name, diff, kept))
    print("preset files: %d checked, %d wrong" % (len(files) - 1, bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main(sys.argv[1], sys.argv[2]) else 0)
