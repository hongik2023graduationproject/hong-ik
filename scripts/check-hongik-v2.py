"""Run with python3 check-hongik-v2.py /path/to/HongIk."""
from itertools import product
from pathlib import Path
from subprocess import run
from sys import argv
from tempfile import TemporaryDirectory
from operator import lt, gt, le, ge, eq, ne

ops = dict(zip(['<', '>', '<=', '>=', '==', '!='], [lt, gt, le, ge, eq, ne]))
contexts = ['출력(@)', '논리 답 = @', '만약 @ 라면:\n    출력(1)', '출력([@])',
            '출력(참 그리고 @)', '출력(@ 또는 참)', '출력("{@}")']
binary = Path(argv[1]).resolve()
count = 0
failures = []
with TemporaryDirectory() as directory:
    source = Path(directory) / 'test.hik'

    def check(program, expected=None):
        global count
        count += 1
        source.write_text(program + '\n', encoding='utf-8')
        p = run([binary, source], capture_output=True, text=True, timeout=3)
        out = (p.stdout + p.stderr).strip()
        if expected is None:
            ok = p.returncode > 0 and '비교를 연달아' in out
        else:
            ok = p.returncode == 0 and out == ('참' if expected else '거짓')
        if not ok:
            failures.append((program, expected, out))

    for a, b in product(ops, repeat=2):
        for template in contexts:
            check(template.replace('@', f'1 {a} 2 {b} 3'))
        for link in ['그리고', '또는', '&&', '||']:
            x, y = ops[a](1, 2), ops[b](2, 3)
            check(f'출력(1 {a} 2 {link} 2 {b} 3)', (x and y) if link in ('그리고', '&&') else (x or y))
        check(f'출력((1 {a} 2) == (2 {b} 3))', ops[a](1, 2) == ops[b](2, 3))

    types = {'정수': '3', '실수': '3.5', '문자': '"정수"', '논리': '참', '배열': '[1]', '사전': '{"x":1}'}
    for kind, pattern, guard in product(types, types, ('참', '거짓')):
        program = (f'비교 {types[kind]}:\n    경우 {pattern} 만약 {guard}:\n        출력(참)\n'
                   '    기본:\n        출력(거짓)')
        check(program, kind == pattern and guard == '참')

print(f'{count - len(failures)}/{count} passed')
for failure in failures[:10]:
    print(failure)
raise SystemExit(bool(failures))
