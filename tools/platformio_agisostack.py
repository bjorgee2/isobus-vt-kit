# PlatformIO: builds AgIsoStack++ for projects that use isobus-vt-kit as a
# library (lib_deps), at the revision this library is tested with
# (cmake/agisostack.cmake), and exports its headers to the project.
#
# AgIsoStack++ comes from, in order:
#   1. the environment variable AGISOSTACK_DIR (your checkout)
#   2. <isobus-vt-kit>/third_party/AgIsoStack-plus-plus
#   3. otherwise it is cloned there with git at the tested revision
#
# On Arduino (ARDUINO is defined) AgIsoStack++ and the VT session run without
# threads: call isobus::CANHardwareInterface::update() and VtSession::poll()
# from loop(). Elsewhere (e.g. PlatformIO "native" tests) define
# CAN_STACK_DISABLE_THREADS in build_flags for the same behaviour.
import inspect
import os
import re
import subprocess

Import("env")  # noqa: F821  (SCons)

KIT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(inspect.getfile(inspect.currentframe()))))
URL = "https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git"


def pinned_revision():
    with open(os.path.join(KIT_DIR, "cmake", "agisostack.cmake")) as f:
        m = re.search(r'set\(VTKIT_AGISOSTACK_REVISION\s+"([0-9a-f]{40})"\)', f.read())
    if not m:
        raise RuntimeError("isobus-vt-kit: no AgIsoStack++ revision in cmake/agisostack.cmake")
    return m.group(1)


def find_agisostack():
    own = os.environ.get("AGISOSTACK_DIR", "")
    if own:
        return own
    dest = os.path.join(KIT_DIR, "third_party", "AgIsoStack-plus-plus")
    rev = pinned_revision()
    if not os.path.isdir(os.path.join(dest, ".git")):
        print("isobus-vt-kit: downloading AgIsoStack++ %s" % rev[:7])
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        subprocess.check_call(["git", "clone", "--quiet", "--filter=blob:none", "--no-checkout", URL, dest])
    head = subprocess.run(["git", "-C", dest, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    if head != rev:
        subprocess.call(["git", "-C", dest, "fetch", "--quiet", "origin", rev])
        subprocess.check_call(["git", "-C", dest, "-c", "advice.detachedHead=false", "checkout", "--quiet", rev])
    return dest


agis = find_agisostack()
if not os.path.isdir(os.path.join(agis, "isobus", "src")):
    raise RuntimeError("isobus-vt-kit: AgIsoStack++ not found at '%s'" % agis)

# Headers: for this library and, through CPPPATH, for the project.
env.Append(CPPPATH=[os.path.join(agis, d, "include") for d in ("isobus", "utility", "hardware_integration")])

# The stack itself (no hardware plugins: the project brings its CAN driver).
# Third-party code: its warnings are not ours.
agis_env = env.Clone()
agis_env.Append(CCFLAGS=["-w"])
lib = agis_env.BuildLibrary(
    os.path.join("$BUILD_DIR", "AgIsoStack"),
    agis,
    ["-<*>", "+<isobus/src/*.cpp>", "+<utility/src/*.cpp>", "+<hardware_integration/src/can_hardware_interface.cpp>"],
)
env.Append(LIBS=[lib])
