import argparse
from importlib.metadata import version


def main() -> None:
    parser = argparse.ArgumentParser(description="OKO integration package")
    parser.add_argument("--version", action="version", version=version("oko-adapters"))
    parser.parse_args()
    parser.print_help()


if __name__ == "__main__":
    main()
