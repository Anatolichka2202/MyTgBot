import subprocess
import sys
import unittest
from importlib.metadata import version


class PackagingTest(unittest.TestCase):
    def test_installed_module_version(self) -> None:
        result = subprocess.run(
            [sys.executable, "-m", "oko_adapters", "--version"],
            capture_output=True, text=True, check=True, timeout=10,
        )
        self.assertEqual(result.stdout.strip(), version("oko-adapters"))
        self.assertEqual(result.stderr, "")


if __name__ == "__main__":
    unittest.main()
