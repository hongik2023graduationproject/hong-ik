"""python3 check-declarations.py /path/to/HongIk [--legacy]"""
import sys, tempfile, subprocess
from pathlib import Path
from itertools import product

age = '나이는 20이다\n'
cases = [
    ('정수 덧셈', age, '정수', '내년나이는 나이 + 1이다', '내년나이', '21'),
    ('문자 연결', '이름은 "민수"이다\n', '문자', '인사는 이름 + "님"이다', '인사', '민수님'),
    ('조건 경계 아래', '나이는 18이다\n', '논리', '성인여부는 나이가 19 이상이다', '성인여부', '거짓'),
    ('조건 경계', '나이는 19이다\n', '논리', '성인여부는 나이가 19 이상이다', '성인여부', '참'),
    ('변수 참조', age, '정수', '복사본은 나이이다', '복사본', '20'),
    ('원소 고르기', '점수는 [10, 60, 85]이다\n', '배열', '합격점수는 점수에서 60 이상인 것만 고른 결과이다', '합격점수', '[60, 85]'),
    ('함수 호출 횟수', '함수 두배(정수 수) -> 정수:\n    출력("호출")\n    리턴 수 * 2\n', '정수', '답은 두배(4)이다', '답', '호출\n8'),
    ('조사 호출', '함수 (정수 단가)에 (정수 수량)을 곱하다 -> 정수:\n    단가 * 수량을 돌려준다\n', '정수', '총액은 500에 3을 곱한 결과이다', '총액', '1500'),
]
binary = Path(sys.argv[1]).resolve()
proposed = "--legacy" not in sys.argv
failed = 0
total = 0
with tempfile.TemporaryDirectory() as folder:
    path = Path(folder) / 'case.hik'
    for (name, setup, typ, declaration, var, output), engine, mode, short in product(
            cases, ['--vm','--eval'], ['off','warn','strict'], [False,True]):
        path.write_text(setup + ('' if short else typ+' ') + declaration + f'\n출력({var})\n',encoding='utf-8')
        r = subprocess.run([binary,engine,'--type-check='+mode,path],capture_output=True,text=True,timeout=5)
        if short and not proposed:
            ok = r.returncode == 1 and '처음 값이 계산식이면' in r.stdout+r.stderr
        else:
            ok = r.returncode == 0 and r.stdout.strip() == output and not r.stderr.strip()
        total += 1
        if not ok:
            failed += 1
            print(name,engine,mode,short,r.returncode,(r.stdout+r.stderr)[:100])
print(f'{total-failed}/{total}')
sys.exit(bool(failed))
