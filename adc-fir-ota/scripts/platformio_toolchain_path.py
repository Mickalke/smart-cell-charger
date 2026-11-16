Import("env")

import os


platform = env.PioPlatform()
toolchain_dir = platform.get_package_dir("toolchain-riscv32-esp")
if not toolchain_dir:
    raise RuntimeError("PlatformIO did not provide toolchain-riscv32-esp")

compiler = "riscv32-esp-elf-g++.exe" if os.name == "nt" else "riscv32-esp-elf-g++"
for relative_path in ("riscv32-esp-elf/bin", "bin"):
    bin_dir = os.path.join(toolchain_dir, relative_path)
    if os.path.isfile(os.path.join(bin_dir, compiler)):
        env.PrependENVPath("PATH", bin_dir)
        break
else:
    raise RuntimeError(
        "Could not find riscv32-esp-elf-g++ in the installed toolchain"
    )
