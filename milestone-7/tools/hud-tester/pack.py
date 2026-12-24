#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Puts the WebAssembly build into page.html: one file that opens by itself, without a server or the network.

pack.py page.html hud_tester.wasm out.html [native selfcheck number]
With the number, and with node installed, the WebAssembly build has to give the same one.
"""
import base64
import shutil
import subprocess
import sys

CHECK = """
const m = new WebAssembly.Module(require('fs').readFileSync(process.argv[1]));
const wasi = Object.fromEntries(WebAssembly.Module.imports(m).map(i => [i.name, () => 8]));
let x;
wasi.environ_get = () => 0;
wasi.environ_sizes_get = (a, b) => { const v = new DataView(x.memory.buffer); v.setUint32(a, 0, true); v.setUint32(b, 0, true); return 0; };
x = new WebAssembly.Instance(m, {wasi_snapshot_preview1: wasi}).exports;
x._initialize();
console.log(x.tester_selfcheck() >>> 0);
"""


def main():
    page, wasm, out = sys.argv[1:4]
    if len(sys.argv) > 4:
        if shutil.which("node"):
            got = subprocess.run(["node", "-e", CHECK, wasm], check=True, stdout=subprocess.PIPE, text=True).stdout.strip()
            if got != sys.argv[4].strip():
                sys.exit("the WebAssembly build draws something else than the native one (%s, %s)" % (got, sys.argv[4]))
            print("WebAssembly and native pictures are the same")
        else:
            print("no node: WebAssembly not compared with the native build")
    with open(page, encoding="utf-8") as f:
        text = f.read()
    if text.count("@WASM@") != 1:
        sys.exit("page.html must have @WASM@ once")
    with open(wasm, "rb") as f:
        text = text.replace("@WASM@", base64.b64encode(f.read()).decode())
    with open(out, "w", encoding="utf-8") as f:
        f.write(text)
    print("wrote", out)


if __name__ == "__main__":
    main()
