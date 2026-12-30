"""Extract the C++ examples of the documentation into files that the tests compile.

usage: python3 extract_examples.py <output directory> <markdown file>...
"""

import pathlib
import re
import sys

output = pathlib.Path(sys.argv[1])
output.mkdir(parents=True, exist_ok=True)
for path in map(pathlib.Path, sys.argv[2:]):
    blocks = re.findall(r"^```cpp\n(.*?)^```", path.read_text(encoding="utf-8"), re.S | re.M)
    # blocks without an include are only parts of a program
    programs = [block for block in blocks if "#include" in block]
    for number, program in enumerate(programs, 1):
        if "int main(" not in program:
            program += "\nint main() {}\n"
        file = output / f"{path.stem.lower()}_{number}.cpp"
        if not file.exists() or file.read_text(encoding="utf-8") != program:
            file.write_text(program, encoding="utf-8")
        print(file.as_posix())
