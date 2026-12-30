"""Fetch pinned native build inputs. Requires Python 3.11+ and curl.exe on Windows."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import zipfile

root = Path(__file__).resolve().parent.parent / ".tools"
root.mkdir(exist_ok=True)


def fetch(name, url, sha, dest=".", prefix=""):
    path = root / (name + ".zip")
    print(name, flush=True)
    if not path.exists():
        subprocess.run(["curl.exe", "-fsSL", "--retry", "3", url, "-o", str(path)], check=True)
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != sha.lower():
            raise ValueError(f"Incorrect SHA-256 for {path}")
    with zipfile.ZipFile(path) as archive:
        for member in archive.namelist():
            if member.lower().startswith(prefix.lower()):
                archive.extract(member, root / dest)


def vc(component, guid, sha, name=None):
    pkg = "Microsoft.VC.14.44.17.14.CRT." + component + ".base"
    url = f"https://download.visualstudio.microsoft.com/download/pr/{guid}/{sha}/{pkg}.vsix"
    fetch(name or pkg, url, sha, prefix="Contents/")


def nuget(name, version, sha, dest, prefix=""):
    fetch(name, f"https://api.nuget.org/v3-flatcontainer/{name}/{version}/{name}.{version}.nupkg",
          sha, dest, prefix)


fetch("llvm", "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/"
      "llvm-mingw-20261215-ucrt-x86_64.zip",
      "3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797")
tools = root / "llvm-mingw-20261215-ucrt-x86_64" / "bin"
# LLVM's multicall linker selects COFF mode by its executable name.
shutil.copy2(tools / "ld.lld.exe", tools / "lld-link.exe")
vc("Headers", "c610cd8c-801b-44b8-a80a-82cc382aeb43",
   "852382a9aa73502b7849c1bcadfb603ba7175c4e8b60e6aba03c7de711d4ece5")
vc("x64.Desktop", "67cf767c-5e71-47c2-a54a-cd5631e28942",
   "f01f701a7bcd9587a340898c851424f6a52bb913a70c185ff0d5bf0288c5831a")
vc("x64.Store", "67cf767c-5e71-47c2-a54a-cd5631e28942",
   "9135b03c0df53c7a0aa9bef7230a1c2ff4263a0ee7baa7e419d034f484f6bb56", "store")
nuget("microsoft.web.webview2", "1.0.4402.50",
      "ce932a5fc2e49a050839434eec3d31f8ff0b7cb8e2ffcc79cb541b256f4b1f2b", "microsoft.web.webview2")
nuget("microsoft.windows.sdk.cpp", "10.0.26100.8249",
      "f8787b2f6678164ae789bdca6247e696c2a0f529a39ceb969d6ef3d69a987131", "microsoft.windows.sdk.cpp", "c/include/")
nuget("microsoft.windows.sdk.cpp.x64", "10.0.26100.8249",
      "dba411916afdd47c99fecdf7d5558df7679d291dc338746590ae9adf5fd0511b", "sdkLib", "c/")
