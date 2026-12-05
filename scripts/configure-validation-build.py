#!/usr/bin/env python3
"""Configure a Makefile validation build with a checked CMake cache."""

import argparse
import fcntl
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path


def read_cache(path):
    return dict(re.findall(r"^([^#/:=\n]+):\w+=(.*)$", path.read_text(), re.MULTILINE))


def compiler_command(command):
    executable = shutil.which(command[0])
    if not executable:
        raise ValueError("C++ compiler not found: " + command[0])
    # The driver name can affect flags and language defaults even for symlinks.
    return [os.path.abspath(executable)] + command[1:]


def cached_compiler(cache):
    if not cache.get("CMAKE_CXX_COMPILER"):
        raise ValueError("CMake cache has no C++ compiler")
    return compiler_command([cache["CMAKE_CXX_COMPILER"]] + shlex.split(cache.get("CMAKE_CXX_COMPILER_ARG1", "")))


def compiler_output(command, *args):
    return subprocess.check_output(
        command + list(args), universal_newlines=True, env=dict(os.environ, LC_ALL="C")
    ).strip()


def toolchain_identity(compiler):
    return {
        "host": [platform.system(), platform.machine()],
        "compiler": compiler,
        "version": compiler_output(compiler, "--version"),
        "target": compiler_output(compiler, "-dumpmachine"),
    }


def verify_legacy_cache(build_dir, cache, identity):
    cmake_version = ".".join(cache["CMAKE_CACHE_" + part + "_VERSION"] for part in ("MAJOR", "MINOR", "PATCH"))
    state = build_dir / "CMakeFiles" / cmake_version
    system = (state / "CMakeSystem.cmake").read_text()
    for key, current in zip(("NAME", "PROCESSOR"), identity["host"]):
        if 'set(CMAKE_HOST_SYSTEM_{0} "{1}")'.format(key, current) not in system.splitlines():
            raise ValueError("the cached CMake host differs from the current host")

    settings = (state / "CMakeCXXCompiler.cmake").read_text()
    definitions = compiler_output(identity["compiler"], "-dM", "-E", "-x", "c++", os.devnull)
    macros = dict(re.findall(r"^#define (\w+) ([0-9]+)$", definitions, re.MULTILINE))
    parts = (
        ("__clang_major__", "__clang_minor__", "__clang_patchlevel__")
        if "__clang_major__" in macros else ("__GNUC__", "__GNUC_MINOR__", "__GNUC_PATCHLEVEL__")
    )
    version = [macros[part] for part in parts]
    if "__apple_build_version__" in macros:
        version.append(macros["__apple_build_version__"])
    if 'set(CMAKE_CXX_COMPILER_VERSION "{0}")'.format(".".join(version)) not in settings.splitlines():
        raise ValueError("the cached C++ compiler version differs from the current version")


def configure(cmake, build_dir, options):
    cache_path = build_dir / "CMakeCache.txt"
    stamp = build_dir / "CMakeFiles" / "gint-validation-toolchain.json"
    requested = shlex.split(os.environ.get("CXX", ""))
    if cache_path.exists():
        cache = read_cache(cache_path)
        actual = cached_compiler(cache)
        if requested and compiler_command(requested) != actual:
            raise ValueError("the cached C++ compiler differs from CXX: " + " ".join(actual))
        identity = toolchain_identity(actual)
        if stamp.exists():
            if identity != json.loads(stamp.read_text()):
                raise ValueError("the cached host or compiler no longer matches")
        else:
            verify_legacy_cache(build_dir, cache, identity)

    subprocess.check_call([cmake, "-S", ".", "-B", str(build_dir)] + options)
    identity = toolchain_identity(cached_compiler(read_cache(cache_path)))
    pending = stamp.with_suffix(".tmp")
    pending.write_text(json.dumps(identity, indent=2) + "\n")
    pending.replace(stamp)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cmake")
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("options", nargs=argparse.REMAINDER)
    args = parser.parse_args()

    args.build_dir.mkdir(parents=True, exist_ok=True)
    with (args.build_dir / ".gint-configure.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            configure(args.cmake, args.build_dir, args.options)
        except (KeyError, OSError, ValueError) as error:
            print("{0}: {1}. Choose a fresh validation build directory.".format(args.build_dir, error), file=sys.stderr)
            return 1
        except subprocess.CalledProcessError as error:
            return error.returncode
    return 0


if __name__ == "__main__":
    sys.exit(main())
