import os
import subprocess
import sys
import time

BASE = os.path.dirname(os.path.abspath(__file__))
os.chdir(BASE)

t0 = time.time()
p = subprocess.run(["cmd", "/c", "build_aip.bat"],
                   capture_output=True, text=True, encoding="utf-8", errors="replace")
out = (p.stdout or "") + (p.stderr or "")
print(out[-2000:])

exe = os.path.join(BASE, "aip.exe")
ok = (p.returncode == 0) and os.path.exists(exe)
print("[aip-cpp] build %s in %.1fs exit=%s" % ("OK" if ok else "FAIL", time.time() - t0, p.returncode))
sys.exit(0 if ok else 1)