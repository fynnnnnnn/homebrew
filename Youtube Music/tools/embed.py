"""embed.py <file> <symbol> <output.c>: a file as a C array (for the audio worker)."""
import pathlib
import sys

data = pathlib.Path(sys.argv[1]).read_bytes()
rows = [",".join(map(str, data[i:i + 32])) for i in range(0, len(data), 32)]
pathlib.Path(sys.argv[3]).write_text(
    f"const unsigned char {sys.argv[2]}[] __attribute__((aligned(16))) = {{\n" + ",\n".join(rows) + f"\n}};\nconst unsigned int {sys.argv[2]}_size = {len(data)};\n", newline="\n")
