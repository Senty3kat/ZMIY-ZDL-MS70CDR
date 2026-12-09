"""Where the external tools and Zoom files live on this machine.

Every path can be overridden by the environment variable named next to it.
Nothing here is shipped in the repository: the TI compiler, Zoom's updaters,
zoom-ms-midistomp, doomgeneric and the WAD stay where they are installed.
"""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parent


def _p(env, default):
    return Path(os.environ.get(env, default))


TI_ROOT = _p("TI_CGT_C6000", r"C:\ti\ccs2101\ccs\tools\compiler\ti-cgt-c6000_8.5.0.LTS")
CL6X = TI_ROOT / "bin" / "cl6x.exe"
ZIG = _p("ZIG", r"C:\zoom\tools\zig\zig.exe")
ZDL_OUT = _p("ZDL_OUT", r"C:\zoom\zdlnew")                       # built effects (.ZDL + .png)
UPDATER_70CDR = _p("ZOOM_UPDATER_70CDR", r"C:\zoom\ZOOM MS-70CDR v2.10 Updater.exe")
UPDATER_50G = _p("ZOOM_UPDATER_50G", r"C:\zoom\ZOOM MS-50G System v3.10 Updater.exe")   # DialUp 0.x
ZOOM_MS_MODDING = _p("ZOOM_MS_MODDING", r"C:\zoom\ext\zoom-ms-modding")
ZOOMMS = [_p("ZOOM_MS_MIDISTOMP", r"C:\zoom\ext\zoom-ms-midistomp"),
          _p("ZOOM_MS_MODDING", r"C:\zoom\ext\zoom-ms-modding")]
# Roman Rusinov's host simulator from ZoomMultistompZDL (Pi's build runs a smoke test with it)
ZDL_SIM = _p("ZDL_SIM", r"C:\zoom\themanro\ZoomMultistompZDL-main\tools\zdl_sim")
DOOMGENERIC = _p("DOOMGENERIC", r"C:\zoom\doom\doomgeneric\doomgeneric")
DOOM_WAD = _p("DOOM_WAD", r"C:\zoom\doom\wad\doom1.wad")
