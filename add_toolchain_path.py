"""
PlatformIO extra script to add the toolchain-gccmingw32 bin directory to PATH.
This ensures the native environment can find gcc/g++ during builds.
"""
import os
import platform

Import("env")

if platform.system() == "Windows":
    # Find the toolchain-gccmingw32 package
    platformio_dir = os.path.join(os.path.expanduser("~"), ".platformio")
    toolchain_bin = os.path.join(platformio_dir, "packages", "toolchain-gccmingw32", "bin")

    if os.path.isdir(toolchain_bin):
        current_path = os.environ.get("PATH", "")
        if toolchain_bin not in current_path:
            os.environ["PATH"] = toolchain_bin + os.pathsep + current_path
            env["ENV"]["PATH"] = toolchain_bin + os.pathsep + env["ENV"].get("PATH", "")
