# hong-ik: A Korean Programming Language

> Write code in Hangul. Think in Korean. Program beautifully.

```
배열 명단 = ["세종", "장영실"]
명단에 "홍길동"을 추가

각각 문자 이름 명단에서:
    "{이름}님, 반갑습니다"를 출력

"모두 {명단의 길이}명입니다"를 출력
```

Output:

```
세종님, 반갑습니다
장영실님, 반갑습니다
홍길동님, 반갑습니다
모두 3명입니다
```

The program adds "홍길동" to a list, greets each name, and prints the length of the list. Try it in the [playground](https://hongik.tolelom.xyz/playground/) without installing anything, or read the [documentation](https://hongik.tolelom.xyz/docs/) (in Korean).

## Introduction

**hong-ik** is a programming language designed entirely around the Korean alphabet (Hangul). Every keyword, every built-in function, every type declaration -- all in Korean. Written in C++, it ships with both a bytecode VM (the default) and a tree-walking interpreter (`--eval`).

Functions can be called the way a Korean sentence reads: `명단에 "홍길동"을 추가` ("add Hong Gil-dong to the list") is the same call as `추가(명단, "홍길동")`. See [Calling Functions with Particles](#calling-functions-with-particles).

If you've ever wondered what it would look like to write `if` as `만약` (pronounced *man-yak*, meaning "if") or declare a function with `함수` (*ham-su*, meaning "function"), this is the project for you.

```
// "Hello, World!" in hong-ik
출력("안녕하세요, 세계!")
```

## Installation

### Requirements
- A recent compiler with C++26 support (the native build sets `CMAKE_CXX_STANDARD 26`)
- [CMake](https://cmake.org/) 3.28 or later
- (Optional) WASM build: [Emscripten](https://emscripten.org/) -- the WASM target is compiled as C++20 (`scripts/build-wasm.sh`)

### Build
```bash
cmake -B cmake-build-debug
cmake --build cmake-build-debug
```

### Test
```bash
ctest --test-dir cmake-build-debug
```

### Run
```bash
# Execute a file (default: bytecode VM)
./cmake-build-debug/HongIk filename.hik

# Start REPL mode
./cmake-build-debug/HongIk

# Run with the tree-walking interpreter
./cmake-build-debug/HongIk --eval filename.hik

# Static type checking mode (off|warn|strict, default warn)
./cmake-build-debug/HongIk --type-check=strict filename.hik

# Usage and options (in Korean)
./cmake-build-debug/HongIk --help
```

The exit code is 0 when a file runs to the end, and 1 when a runtime or syntax error stops it, the file cannot be opened, more than one file is given, an option is unknown, or `strict` finds a type error. Runtime and syntax error messages go to standard output.

With `--type-check=warn` (the default) type errors found before execution are printed as `type-warning[...]` and the program still runs; `strict` prints them as `type-error[...]` and does not run the program; `off` skips the check.

The checker also reports statements that do nothing:

- A built-in whose result is dropped: `점수를 정렬` does not change `점수`. Keep the result with `점수 = 점수를 정렬`.
- A function name on its own: write `인사()`, not `인사`.
- A name assigned to itself where a field was meant: in a constructor, write `자기.이름 = 이름`, not `이름 = 이름`.

The first two are not reported in the REPL or for the last statement of a file, because the value is shown there.

## Language Syntax

### Variable Declaration

Korean type keywords: `정수` (integer), `실수` (float), `문자` (string), `논리` (boolean), `배열` (array), `사전` (dictionary).

```
정수 x = 10           // int x = 10
실수 pi = 3.14        // float pi = 3.14
문자 이름 = "홍길동"    // string name = "Hong Gil-dong"
논리 회원 = 참         // bool member = true (true/false also work)
배열 목록 = [1, 2, 3]  // array list = [1, 2, 3]
사전 정보 = {"이름": "홍길동", "나이": "25"}  // dict info = {...}
```

A variable is declared together with its first value. The value must match the declared type -- there is no implicit promotion (`실수 r = 1` is an error; write `실수 r = 1.0`). Dividing two integers gives an integer, so to store the result in a `실수`, divide by a float: `합 / 2.0` or `합 / 실수변환(개수)`.

### Null Type and Optionals

`없음` means "nothing" -- hong-ik's equivalent of `null`. A plain typed variable cannot hold `없음`; append `?` to the type to make it Optional.

```
정수? x = 없음      // int? x = null
x == 없음           // true
x = 3               // an Optional can also hold a regular value

// 정수 y = 없음    // error: '없음' cannot be assigned to a non-optional variable
```

Check an Optional before using it. The type checker treats `x` as a plain value in the body of `만약 x != 없음 라면:`, on the right side of `x != 없음 && x > 3`, and after a check for `없음` that leaves with `리턴`, `계속`, `중단`, or `오류내기`. Filling it instead, as in `x = 3`, works too. Assigning a value that may be `없음` to `x` ends this. A checked field of a name, such as `자기.처음` or `지금.다음`, also counts as a plain value when you store it in an Optional variable. Assigning to that name or field, or calling a function you defined, ends this.

```
함수 다음수(정수? n) -> 정수:
    만약 n == 없음 라면:
        리턴 0
    리턴 n + 1
```

### String Interpolation

```
문자 이름 = "홍길동"
문자 인사 = "안녕 {이름}님"    // "안녕 홍길동님" ("Hello, Hong Gil-dong")
배열 점수 = [90, 85]
출력("첫 점수: {점수[0]}, 합: {점수[0] + 점수[1]}")   // 첫 점수: 90, 합: 175
```

Any expression works inside `{...}` — indexing, member access, arithmetic, calls. For a literal brace write `{{`/`}}` or `\{`/`\}` (`"{{\"a\": 1}}"` → `{"a": 1}`). An unmatched `{` or an empty `{}` is printed as is. The expression may span several lines. Quotes need no escaping inside brackets (`"{학생["이름"]}"`), so wrap a sentence that contains quotes in parentheses: `"{(명단에 "영희"가 포함)}"`.

### Conditionals

`만약` (if), `라면` (then), `아니면 만약` (else if), `아니면` (else).

```
정수 x = 7
만약 x > 5 라면:       // if x > 5:
    출력("크다")        //     print("big")
아니면 만약 x > 3 라면: // else if x > 3:
    출력("중간")        //     print("medium")
아니면:                 // else:
    출력("작다")        //     print("small")
```

### While Loop

`반복` (repeat), `동안` (while/during).

```
정수 i = 0
반복 i < 10 동안:      // while i < 10:
    i += 1
```

### Range For Loop

`부터` (from), `까지` (through, end included).

```
반복 정수 i = 1 부터 5 까지:     // for int i = 1 through 5 (1, 2, 3, 4, 5):
    출력(i)                       //     print(i)
```

Use `전까지` (until, end excluded) to stop before the end value. `까지 포함` means the same as `까지`.

```
반복 정수 i = 0 부터 3 전까지:        // 0, 1, 2
    출력(i)
반복 정수 i = 3 부터 0 전까지 -1씩:   // 3, 2, 1 (step -1)
    출력(i)
```

### ForEach Loop

`각각` (each), `에서` (from/in).

```
각각 정수 원소 [1, 2, 3] 에서:   // for each int elem in [1, 2, 3]:
    출력(원소)                     //     print(elem)
```

### Break / Continue

`중단` (break), `계속` (continue).

```
정수 i = 0
반복 i < 10 동안:
    i += 1
    만약 i == 2 라면:
        계속          // skip 2
    만약 i == 5 라면:
        중단          // stop at 5
    출력(i)           // 1, 3, 4
```

`중단` and `계속` are allowed only inside a loop.

### Functions

`함수` (function), `리턴` (return).

```
함수 더하기(정수 a, 정수 b) -> 정수:   // function add(int a, int b) -> int:
    리턴 a + b                          //     return a + b

더하기(3, 7)    // 10
```

Every parameter needs a type and a name. A function that returns nothing has no `->`.

### Calling Functions with Particles

Korean marks the role of each word with a particle (조사) attached to its end: `을/를` marks the object, `에` means "to", `에서` "from", `로/으로` "with" or "into", and `의` is the possessive "'s". hong-ik can call functions the same way. Attach a particle to each value and end the sentence with the function name. The particle decides which parameter a value goes to, so the order is free.

```
문자 이름 = "홍길동"
배열 명단 = ["철수", "영희"]

이름을 출력                     // print(name)
명단에 "민수"를 추가            // push(list, "민수")
"지수"를 명단에 추가            // same call shape, other order
(명단을 정렬)을 출력            // print(sort(list)): an inner sentence needs parentheses
정수 개수 = 명단의 길이         // length(list): "the list's length"
```

After an object, `의` reads a field or calls a method without arguments: `철수의 잔액` is `철수.잔액`.

Any one-parameter function takes `을/를` and `의`. With more parameters, write the particle after each parameter name:

```
함수 보내기(문자 내용 을, 문자 사람 에게):   // function send(string text [object], string person [to])
    출력("{사람}에게: {내용}")

"안녕"을 "철수"에게 보내기                   // send("안녕", "철수")
"철수"에게 "안녕"을 보내기                   // same
보내기("안녕", "철수")                       // parentheses always work
```

- Pairs such as `을/를`, `이/가`, `로/으로`, and `와/과` are one particle each. The form depends on whether the word before it ends in a consonant.
- Built-ins that take several particles: `추가` (에, 을), `설정` (에, 을, 로), `삭제` and `찾기` (에서, 을), `치환` (에서, 을, 로), `정렬`, `합치기`, `분리`, `매핑`, and `걸러내기` (을, 로), `파일쓰기` (에, 을), `포함` (에, 이), `시작확인` and `끝확인` (이, 로). Call the others with parentheses when you pass more than one value: `난수(1, 10)`.
- `삭제` (remove) takes particles only for a dictionary: `표에서 "키"를 삭제`. For an array, write `삭제(array, index)`, or `삭제(array, 찾기(array, value))` to remove a value.
- `의` binds before operators, so `-명단의 길이` is `-(명단의 길이)`. A `-` in front of a number is part of the number: `-3의 절대값` is 3.
- Sentences that end in `포함`, `시작확인`, or `끝확인` can be joined with `그리고`, `또는`, `&&`, and `||`: `만약 명단에 "영희"가 포함 그리고 이름이 "김"으로 시작확인 라면:`. After the operator, start with the `에` phrase for `포함` and with the `이/가` phrase for the other two. Put other sentences in parentheses: `x 그리고 y를 출력` prints `x 그리고 y`.
- To negate a whole sentence, wrap it in parentheses: `!(명단에 "영희"가 포함)`.

### Default Parameters

```
함수 인사(문자 이름, 문자 접미사 = "님") -> 문자:   // function greet(string name, string suffix = "님")
    리턴 이름 + 접미사

인사("홍길동")        // "홍길동님"
인사("홍길동", "씨")  // "홍길동씨"
```

A default can be any expression and can use the parameters before it: `함수 앞부분(배열 a, 정수 개수 = a의 길이):`.

A parameter that comes before one without a default must always be passed, even if it has a default.

### Generators

`생산` (yield) emits values one at a time; iterate them with `각각`. Calling the function runs its body to the end and collects every value into an array before the loop starts, so an endless generator does not work.

```
함수 세기(정수 끝) -> 정수:      // function count(int end) -> int:
    정수 i = 0
    반복 i < 끝 동안:
        생산 i                    //         yield i
        i += 1

각각 정수 n 세기(3) 에서:
    출력(n)    // 0, 1, 2
```


### Higher-Order Functions (Lambda/Map/Filter/Reduce)

`매핑` (map), `걸러내기` (filter), `줄이기` (reduce). They also work as array methods: `목록.걸러내기(양수).매핑(두배)`.

```
함수 두배(정수 x) -> 정수:       // function double(int x) -> int:
    리턴 x * 2                    //     return x * 2

함수 양수(정수 x) -> 논리:       // function positive(int x) -> bool:
    리턴 x > 0

함수 합(정수 누적, 정수 x) -> 정수:  // function sum(int acc, int x) -> int:
    리턴 누적 + x

매핑([1, 2, 3], 두배)            // map([1,2,3], double)     -> [2, 4, 6]
걸러내기([1, -2, 3], 양수)       // filter([1,-2,3], positive) -> [1, 3]
줄이기([1, 2, 3], 합, 0)         // reduce([1,2,3], sum, 0)  -> 6
```

### Match/Switch

`비교` (compare/match), `경우` (case), `기본` (default).

```
정수 x = 2
비교 x:                // match x:
    경우 1:             //     case 1:
        출력("일")      //         print("one")
    경우 2:             //     case 2:
        출력("이")      //         print("two")
    기본:               //     default:
        출력("기타")    //         print("other")
```

`경우 start~end:` matches an inclusive range.

```
정수 점수 = 85
비교 점수:
    경우 90~100:
        출력("A")
    경우 80~89:
        출력("B")    // printed
    기본:
        출력("F")
```

Both ends of a range must be numbers. Anything else, such as `경우 "a"~"c":`, is an error.

A class name in `경우` matches objects of that class and of its child classes.

```
비교 나비:               // switch (nabi):
    경우 고양이:          //     case Cat:
        출력("고양이")
    경우 동물:            //     case Animal:  (any other animal)
        출력("다른 동물")
```

### Tuples

```
(1, 2, 3)[0]    // 1
```

### Unpacking

```
a, b = b, a                          // swap
정수 몫, 정수 나머지 = (3, 2)         // declare several variables from a tuple or an array
```

### Classes / OOP

`클래스` (class), `생성` (constructor), `자기` (self/this).

```
클래스 동물:                              // class Animal:
    문자 이름                              //     string name
    정수 나이                              //     int age
    생성(문자 이름, 정수 나이):             //     constructor(string name, int age):
        자기.이름 = 이름                    //         this.name = name
        자기.나이 = 나이                    //         this.age = age
    함수 소개() -> 문자:                   //     function introduce() -> string:
        리턴 자기.이름                      //         return this.name

동물 강아지 = 동물("뽀삐", 3)             // Animal puppy = Animal("Poppy", 3)
강아지.이름      // "뽀삐" ("Poppy")
강아지.소개()    // "뽀삐"
```

Classes can be declared only at the top level. Use a bare `리턴` to leave a constructor early; a constructor cannot return a value.

A field can have a default. It is computed for every new object before the constructor runs, parent fields first, in the order written. Read another field with `자기.name`. A field without a default is `없음` until you set it.

```
클래스 통장:                    // class Account:
    문자 주인                   //     string owner
    정수 잔액 = 0               //     int balance = 0
    배열 기록 = []              //     array history = []  (a new array for each object)
    생성(문자 주인):
        자기.주인 = 주인
```

A child class that declares the same field again replaces the parent's type and default. The new default is computed where the parent declared the field, so the parent's other defaults that read the field use the new value.

### Inheritance

Continuing from the `동물` class above:

```
클래스 강아지 < 동물:                  // class Dog < Animal:
    함수 소리() -> 문자:               //     function sound() -> string:
        리턴 "멍멍"                     //         return "woof"

강아지 뽀삐 = 강아지("뽀삐", 3)       // Dog poppy = Dog("Poppy", 3)
뽀삐.소개()    // parent method works  -> "뽀삐"
뽀삐.소리()    // "멍멍" ("woof")
```

Inside a method, `부모` (parent/super) calls the parent class's method.

```
클래스 동물:
    문자 이름
    생성(문자 이름):
        자기.이름 = 이름
    함수 소개() -> 문자:
        리턴 "저는 " + 자기.이름

클래스 강아지 < 동물:
    함수 소개() -> 문자:
        리턴 부모.소개() + " (강아지)"   // super.introduce() + " (dog)"

강아지 뽀삐 = 강아지("뽀삐")
뽀삐.소개()    // "저는 뽀삐 (강아지)"
```

### Exception Handling

`시도` (try), `실패` (catch/fail).

```
시도:                   // try:
    정수 x = 10 / 0     //     int x = 10 / 0
실패 오류:              // catch error:
    출력(오류)           //     print(error)
```

`오류내기(message)` raises an error. `실패` receives the message exactly as written. An uncaught error stops the program and is shown with its line number.

```
함수 출금(정수 잔액, 정수 금액) -> 정수:       // withdraw(balance, amount)
    만약 금액 > 잔액 라면:
        "잔액이 부족합니다"를 오류내기          // raise "insufficient balance"
    리턴 잔액 - 금액

시도:
    출금(100, 500)
실패 오류:
    출력(오류)                                // 잔액이 부족합니다
```

### Module Import

`가져오기` (import).

```
가져오기 "파일명.hik"    // import "filename.hik"
```
`가져오기` is allowed only at the top level. Inside a function or a block such as `시도`, it is an error. Declaring a variable with a name that the imported file already declared is also an error.

### Indentation and Comments
Blocks are indented in steps of 4 spaces, and a tab counts as 4. A line whose indentation is not a multiple of 4 is an error. Blank lines, comment-only lines, and lines inside brackets are not checked.
```
만약 참 라면:
    출력("네 칸")    // comment to the end of the line
/* comment over
   several lines */
```
A comment opened with `/*` must be closed with `*/`.

### Negative Indexing

```
배열 목록 = [10, 20, 30]
목록[-1]    // 30
목록[-2]    // 20
```

### Joining Arrays

```
배열 앞 = [1, 2]
배열 전체 = 앞 + [3]    // [1, 2, 3]
앞                      // [1, 2]
```

`+` makes a new array and leaves the originals alone. `앞 += [3]` also stores a new array. Use `추가` to add an element to an existing array.

### Increment/Decrement Operators

```
정수 x = 5
x++    // 6
x--    // 5
```

### Exponentiation Operator

```
2 ** 10    // 1024
2 ** 100   // overflows int, so the result becomes a float (1267650600228229401496703205376.0)
```

Other integer arithmetic (`+`, `-`, `*`, ...) raises a runtime error ("정수 연산 결과가 범위를 넘었습니다.") when the result does not fit in a 64-bit integer.

### Logical / Bitwise Operators

```
참 && 거짓    // 거짓 (false)
참 || 거짓    // 참 (true)
!참          // 거짓 (false)
6 & 3            // 2 (bitwise AND)
6 | 3            // 7 (bitwise OR)
6 & 3 == 2       // 참 (true): (6 & 3) == 2
```

`&` and `|` bind tighter than comparisons and looser than `+` and `-`.

> `~` is not bitwise NOT -- it is only used for range patterns in `비교` (`경우 1~5:`). `...` is recognized by the lexer, but variadic parameters are not implemented yet.

## Built-in Functions (55 + 3 higher-order)

There are 55 regular built-ins (registered in `src/runtime/builtin_registry.cpp`) plus 3 higher-order functions (`매핑`, `걸러내기`, `줄이기`) executed directly by each backend.

### I/O (4)

| Function | Description | Example |
|----------|-------------|---------|
| `출력(value)` | Print to console | `출력("안녕")` |
| `입력(prompt)` | Read user input | `입력("이름: ")` |
| `파일존재(path)` | Test for a regular file or an in-memory file in the web playground | `파일존재("data.txt")` |
| `파일읽기(path)` | Read a file | `파일읽기("data.txt")` |
| `파일쓰기(path, content)` | Write to a file | `파일쓰기("out.txt", "내용")` |

### Errors (1)

| Function | Description | Example |
|----------|-------------|---------|
| `오류내기(message)` | Raise an error that `시도`/`실패` can catch | `오류내기("잔액이 부족합니다")` |

### Type & Conversion (4)

| Function | Description | Example |
|----------|-------------|---------|
| `타입(value)` | Get type as string | `타입(42)` -> `"정수"` |
| `정수변환(value)` | Convert to integer | `정수변환("42")` -> `42` |
| `실수변환(value)` | Convert to float | `실수변환("3.14")` -> `3.14` |
| `문자변환(value)` | Convert to string | `문자변환(42)` -> `"42"` |

### Collection (7)

| Function | Description | Example |
|----------|-------------|---------|
| `길이(value)` | Length of string/array/dict | `길이("abc")` -> `3` |
| `추가(array, value)` | Push to array | `추가(목록, 4)` |
| `키목록(dict)` | Get keys as array | `키목록(정보)` |
| `포함(collection, value)` | Check membership | `포함("hello", "ell")` -> `참` |
| `설정(dict, key, value)` | Set dict entry | `설정(정보, "키", "값")` |
| `삭제(collection, key)` | Remove element | `삭제(목록, 0)` |
| `찾기(array, value)` | Find index | `찾기([10,20], 20)` -> `1` |

### Array Operations (3)

| Function | Description | Example |
|----------|-------------|---------|
| `정렬(array)` | A new, sorted array | `정렬([3,1,2])` -> `[1,2,3]` |
| `뒤집기(array/string)` | Reverse | `뒤집기([1,2,3])` -> `[3,2,1]` |
| `조각(array, start, end)` | Slice subarray | `조각([1,2,3,4], 1, 3)` -> `[2,3]` |

### Higher-Order Functions (3)

| Function | Description | Example |
|----------|-------------|---------|
| `매핑(array, fn)` | Map | `매핑([1,2,3], 두배)` -> `[2,4,6]` |
| `걸러내기(array, fn)` | Filter | `걸러내기([1,-2,3], 양수)` -> `[1,3]` |
| `줄이기(array, fn, init)` | Reduce | `줄이기([1,2,3], 합, 0)` -> `6` |

### String Operations (9)

| Function | Description | Example |
|----------|-------------|---------|
| `분리(string, delimiter)` | Split string | `분리("a,b", ",")` -> `["a", "b"]` |
| `대문자(string)` | To uppercase | `대문자("hello")` -> `"HELLO"` |
| `소문자(string)` | To lowercase | `소문자("HELLO")` -> `"hello"` |
| `치환(original, target, replacement)` | Replace. An empty target is an error | `치환("hello", "l", "r")` -> `"herro"` |
| `자르기(string)` | Trim whitespace | `자르기("  hi  ")` -> `"hi"` |
| `시작확인(string, prefix)` | Starts with | `시작확인("hello", "he")` -> `참` |
| `끝확인(string, suffix)` | Ends with | `끝확인("hello", "lo")` -> `참` |
| `채우기(string, length, char)` | Pad on the right; text that is already long enough is unchanged | `채우기("hi", 5, ".")` -> `"hi..."` |
| `앞채우기(string, length, char)` | Pad on the left; text that is already long enough is unchanged | `앞채우기("7", 3, "0")` -> `"007"` |
| `부분문자(string, start, end)` | Substring | `부분문자("hello", 1, 3)` -> `"el"` (end exclusive) |

### Math (16)

| Function | Description | Example |
|----------|-------------|---------|
| `절대값(number)` | Absolute value | `절대값(-42)` -> `42` |
| `제곱근(number)` | Square root | `제곱근(16)` -> `4.0` |
| `합계(array)` | Sum of numbers | `합계([1, 2, 3])` -> `6` |
| `최대(a, b)` | Maximum | `최대(10, 20)` -> `20` |
| `최소(a, b)` | Minimum | `최소(10, 20)` -> `10` |
| `난수(min, max)` | Random number | `난수(1, 100)` |
| `현재시각()` | Local date and time as a dictionary (`년`, `월`, `일`, `요일`, `시`, `분`, `초`) | `현재시각()["시"]` -> `14` |
| `사인(number)` | Sine | `사인(0)` -> `0.0` |
| `코사인(number)` | Cosine | `코사인(0)` -> `1.0` |
| `탄젠트(number)` | Tangent | `탄젠트(0)` -> `0.0` |
| `로그(number)` | Log base 10 | `로그(100)` -> `2.0` |
| `자연로그(number)` | Natural log (ln) | `자연로그(1)` -> `0.0` |
| `거듭제곱(base, exp)` | Power | `거듭제곱(2, 10)` -> `1024.0` |
| `파이()` | Pi constant | `파이()` -> `3.14159...` |
| `자연상수()` | Euler's number e. The old name `자연수e()` also works | `자연상수()` -> `2.71828...` |
| `반올림(number)` | Round | `반올림(3.6)` -> `4` |
| `올림(number)` | Ceiling | `올림(3.1)` -> `4` |
| `내림(number)` | Floor | `내림(3.9)` -> `3` |

### JSON (2)

| Function | Description | Example |
|----------|-------------|---------|
| `JSON_파싱(string)` | Parse JSON string | `JSON_파싱("[1, 2]")` -> `[1, 2]` |
| `JSON_직렬화(value)` | Serialize to JSON | `JSON_직렬화({"a": 1})` -> `"{\"a\":1}"` |

## Bytecode VM

The bytecode VM is the **default backend**. Use `--eval` to run programs on the tree-walking interpreter instead. The `--vm` flag is still accepted for compatibility but is a no-op.

```bash
./cmake-build-debug/HongIk filename.hik          # VM (default)
./cmake-build-debug/HongIk --eval filename.hik   # tree-walking interpreter
```

The VM compiles source code into bytecode instructions, then executes them on a stack-based virtual machine. It supports most language features including variables, functions, classes, exception handling, closures, and constant folding optimizations.

## Editor Support (LSP)

`hongik-lsp` is a Language Server that speaks JSON-RPC over stdio. It provides diagnostics (syntax/type errors), hover, completion, go-to-definition, and document symbols (outline).

### Build
```bash
cmake --build cmake-build-debug --target hongik-lsp
```

### VSCode Extension
```bash
cd editors/vscode
npm install
npm run compile
```

Set `hongik.lsp.path` in VSCode to the absolute path of the built `hongik-lsp(.exe)` and the extension will launch it; if empty, it looks up `hongik-lsp` on PATH. See [`editors/vscode/DEVELOPMENT.md`](./editors/vscode/DEVELOPMENT.md) for the verification steps.

## Architecture

```
Source (.hik)  ->  Lexer  ->  Parser  ->  Compiler  ->  VM  ->  Result   (default)
                    |           |            |           |
                  Tokens       AST       Bytecode     Stack

               or (--eval)

Source (.hik)  ->  Lexer  ->  Parser  ->  Evaluator  ->  Result
                    |           |            |
                  Tokens       AST      Environment
```

`src/` is the language library (`HongIkCore`) and knows no I/O devices; `apps/` holds the programs built on it. The include-direction rules are in [ARCHITECTURE.md](ARCHITECTURE.md).

| Directory | Role |
|-----------|------|
| `src/common/` | Used by every layer: UTF-8 code points, JSON string escaping |
| `src/syntax/` | Tokens, lexer, AST (`ast/`), parser, parse errors, source to `Program` (`source.h`) |
| `src/analysis/` | Static type model and type checker |
| `src/runtime/` | Runtime objects, built-ins (`builtins/`), environments, `IOContext`, `ExecutionLimiter`, runtime exceptions, overflow-checked integers |
| `src/vm/` | Bytecode compiler, peephole optimizer, and VM -- the default backend |
| `src/evaluator/` | Tree-walking execution engine (`--eval`) |
| `apps/cli/` | `HongIk` executable: command line, REPL, file execution |
| `apps/lsp/` | Language Server (`hongik-lsp`) and symbol collection |
| `apps/wasm/` | WASM (Emscripten) bindings, in-memory filesystem, syntax highlight tokens |
| `editors/vscode/` | VSCode extension (syntax highlighting, snippets, LSP client) |
| `benchmarks/` | Google Benchmark suite (`HongIkBenchmarks`) |
| `scripts/` | Build scripts (`build-wasm.sh`) |
| `docs/` | Design specs and benchmark results |
| `tests/` | Google Test unit tests, mirroring `src/` and `apps/` |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for setup instructions, code style guidelines, commit message conventions, and PR rules. Contributions in both Korean and English are welcome!

## License

This project is part of the Hongik University project initiative.
