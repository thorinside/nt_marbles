#!/usr/bin/env python3
"""Verify ARM relocatable object has no GOT + ABS32 symbol collisions.

The disting NT on-device ELF loader corrupts R_ARM_ABS32 pointer table slots
(writing the symbol's GOT offset instead of its relocated address) whenever the
same symbol also carries an R_ARM_GOT_BREL relocation in code.
"""
from collections import defaultdict
import re
import subprocess
import sys


def main() -> int:
    if len(sys.argv) != 3:
        print(f"usage: {sys.argv[0]} <readelf> <object.o>", file=sys.stderr)
        return 2

    readelf, obj_path = sys.argv[1], sys.argv[2]
    output = subprocess.check_output([readelf, "-W", "-r", obj_path], text=True)

    relocs_by_symbol: dict[str, set[str]] = defaultdict(set)
    for line in output.splitlines():
        match = re.match(
            r"^[0-9a-f]+\s+[0-9a-f]+\s+(\S+)\s+(?:[0-9a-f]+\s+)?(\S+)$",
            line.strip(),
        )
        if not match:
            continue
        reloc_type, symbol = match.groups()
        if reloc_type.startswith("R_ARM_"):
            relocs_by_symbol[symbol].add(reloc_type)

    collisions = sorted(
        (sym, sorted(types))
        for sym, types in relocs_by_symbol.items()
        if "R_ARM_GOT_BREL" in types and len(types) > 1
    )
    if collisions:
        print(
            f"ERROR: {obj_path} has symbol(s) mixing R_ARM_GOT_BREL with other "
            "relocations (breaks disting NT ELF loader):",
            file=sys.stderr,
        )
        for sym, types in collisions:
            print(f"  {sym}: {', '.join(types)}", file=sys.stderr)
        return 1

    print(f"ELF relocation check passed: {obj_path} (no GOT/non-GOT collisions)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
