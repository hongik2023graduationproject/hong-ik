"""Run with python3 check-conditions.py /path/to/HongIk."""
from itertools import product
from pathlib import Path
from subprocess import run
from sys import argv
from tempfile import TemporaryDirectory

count = 0
with TemporaryDirectory() as temp:
    source = Path(temp) / "conditions.hik"
    for invite, member, passed in product([False, True], repeat=3):
        prelude = (f"초대장은 {['거짓','참'][invite]}이다\n"
                   f"회원은 {['거짓','참'][member]}이다\n"
                   f"점수는 [40, 60, {60 if passed else 59}]이다\n")
        call = "(점수에서 60 이상인 것만 골라 합산한 결과)"
        expected = invite or member and passed
        for expr, answer in [
            (f"초대장이거나 회원이고 {call}가 120 이상이라면", expected),
            (f"초대장 또는 회원 그리고 {call} >= 120 라면", expected),
            (f"초대장 또는 (회원 그리고 {call} >= 120) 라면", expected),
            (f"(초대장 또는 회원) 그리고 {call} >= 120 라면", (invite or member) and passed),
        ]:
            source.write_text(prelude + f"만약 {expr}:\n    출력(1)\n아니면:\n    출력(0)\n", encoding="utf-8")
            for mode in ["--vm", "--eval"]:
                result = run([argv[1], mode, "--type-check=strict", source], text=True, capture_output=True)
                if result.returncode or result.stdout.strip() != str(int(answer)):
                    raise SystemExit((mode, source.read_text(), result.stdout, result.stderr, answer))
                count += 1
print(f"{count}/64")
