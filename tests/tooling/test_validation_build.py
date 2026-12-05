import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
GUARD = ROOT / "scripts/configure-validation-build.py"


class ValidationBuildTest(unittest.TestCase):
    def test_accepts_same_legacy_cache_and_rejects_a_different_toolchain(self):
        cmake = shutil.which("cmake")
        compiler = shutil.which("c++")
        self.assertIsNotNone(cmake, "CMake is required for the cache regression test")
        self.assertIsNotNone(compiler, "a C++ compiler is required for the cache regression test")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            build = root / "build"
            (root / "CMakeLists.txt").write_text("cmake_minimum_required(VERSION 3.13)\nproject(cache_guard LANGUAGES CXX)\n")
            command = [sys.executable, str(GUARD), cmake, str(build)]
            compiler_env = dict(os.environ, CXX=compiler)
            subprocess.check_output([cmake, "-S", ".", "-B", str(build)], cwd=directory, env=compiler_env)
            subprocess.check_output(command, cwd=directory, env=compiler_env)
            subprocess.check_output(command, cwd=directory, env=compiler_env)
            cache = build / "CMakeCache.txt"
            before = cache.read_bytes()

            another_driver = root / "different-cxx"
            another_driver.symlink_to(compiler)
            switched = subprocess.run(
                command, cwd=directory, env=dict(os.environ, CXX=str(another_driver)),
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True
            )
            self.assertNotEqual(switched.returncode, 0)
            self.assertIn("the cached C++ compiler differs from CXX", switched.stderr)
            self.assertEqual(cache.read_bytes(), before)

            stamp = build / "CMakeFiles/gint-validation-toolchain.json"
            identity = json.loads(stamp.read_text())
            identity["host"][1] = "different-architecture"
            stamp.write_text(json.dumps(identity))
            switched = subprocess.run(
                command, cwd=directory, env=compiler_env,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True
            )
            self.assertNotEqual(switched.returncode, 0)
            self.assertIn("the cached host or compiler no longer matches", switched.stderr)
            self.assertEqual(cache.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
