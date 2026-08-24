# Mini Compiler — Compiler Construction Lab

A small, focused compiler for a simple **arithmetic expression language**,
built to demonstrate the required lab concepts end-to-end:

* tokenization,
* recursive-descent parsing,
* expression evaluation,
* operator precedence & parentheses,
* variables with a symbol table,
* an AST,
* double buffering of the input,
* a multi-threaded (producer–consumer) buffer implementation,
* a single-buffer alternative for performance comparison,
* parser error recovery using **exactly three** techniques:
  panic-mode recovery, phrase-level recovery, and error productions.

This project intentionally contains **no** LL(1)/SLR/LR parsers, no parsing
tables, no FIRST/FOLLOW computation, no Decaf-language features, no web
visualizer and no server — only what the lab requires.

---

## Contents

1. [Project layout](#1-project-layout)
2. [Supported language](#2-supported-language)
3. [Token types](#3-token-types)
4. [Grammar](#4-grammar)
5. [Compilation pipeline](#5-compilation-pipeline)
6. [Recursive-descent parser](#6-recursive-descent-parser)
7. [AST](#7-ast)
8. [Symbol table](#8-symbol-table)
9. [Double buffering](#9-double-buffering)
10. [Multi-threading architecture](#10-multi-threading-architecture)
11. [Single-buffer implementation](#11-single-buffer-implementation)
12. [Error recovery — exactly three techniques](#12-error-recovery--exactly-three-techniques)
13. [Complete command reference](#13-complete-command-reference)
14. [Tests](#14-tests)
15. [Performance testing](#15-performance-testing)
16. [Example session](#16-example-session)
17. [Limitations](#17-limitations)

## 1. Project layout

```
Mini_Compiler/
├── src/
│   ├── main.cpp            CLI driver: lex -> parse -> evaluate, --bench mode
│   ├── buffer.h/.cpp       CharSource interface + single-buffer and
│   │                       multi-threaded double-buffer implementations
│   ├── lexer.h/.cpp        tokenizer (NUMBER, IDENTIFIER, operators, ...)
│   ├── parser.h/.cpp       recursive-descent parser + the 3 recovery techniques
│   ├── ast.h               AST nodes: Number, Variable, BinaryOp, Assign
│   ├── symbol_table.h      variable table (name -> value)
│   └── error_handler.h     diagnostics + recovery-technique bookkeeping
├── tests/
│   ├── valid/              6 valid programs + .expected outputs
│   ├── invalid/            9 error cases (one per technique & category) + .expected
│   ├── buffering/          4 buffer-boundary cases + .expected
│   ├── run_tests.ps1       test runner (19 golden-file tests)
│   ├── generate_buffering_tests.ps1   regenerates boundary test inputs
│   ├── generate_perf_inputs.ps1       generates ~50KB / ~1MB / ~10MB inputs
│   └── run_benchmark.ps1   runs the full benchmark suite
├── docs/
│   ├── error_recovery.md   detailed description of the recovery techniques
│   └── performance_report.md  measured single vs double buffering results
├── README.md               this file
├── .gitignore              ignores binary and build/ outputs
├── Makefile                g++ build + test/bench/clean targets
└── build.bat               Windows build script
```

## 2. Supported language

One statement per line; `#` starts a comment running to end of line.

```text
3 + 4 * 2              # expressions: int or float literals, + - * /
(3 + 4) * 2            # parentheses group and override precedence
x = 10                 # assignment
y = 5                  # another assignment
x + y * 2              # variable lookup inside expressions
((3 + 5) * 2) - 4 / 2  # nesting to any depth
```

Semantics:

* Precedence (highest first): `( )`, then `* /`, then `+ -`.
* Binary operators of equal precedence associate left-to-right.
* Numbers are integers or decimals (`2`, `3.5`); internally stored as
  `double`; whole-number results print without a decimal point.
* Assignment evaluates the RHS and stores it in the variable.
* A bare expression statement prints its value.
* Division by zero and use of an unassigned variable are reported as
  evaluation errors; processing continues with later statements.
* Blank lines are skipped; comments are ignored by the lexer.

## 3. Token types

| Token                      | Lexeme examples | Meaning                           |
|----------------------------|-----------------|-----------------------------------|
| NUMBER                     | `42`, `3.14`    | integer or floating-point literal |
| IDENTIFIER                 | `x`, `rate_1`   | variable name                     |
| PLUS/MINUS/MULTIPLY/DIVIDE | `+ - * /`       | arithmetic operators              |
| LPAREN/RPAREN              | `( )`           | grouping                          |
| ASSIGN                     | `=`             | assignment                        |
| NEWLINE                    | `\n`            | statement separator (sync token)  |
| END_OF_FILE                | `<EOF>`         | end of input                      |

Lexical errors (illegal character such as `@`, malformed number such as
`3.4.5` or `12abc`) are reported with line numbers and recovered locally:
the offending tail is skipped once and lexing continues.

## 4. Grammar

Left recursion eliminated for recursive descent; the `'` rules are parsed by
functions whose names mirror the grammar exactly:

```text
program      -> statement* EOF
statement    -> assignment | expression          each followed by NEWLINE/EOF
assignment   -> IDENTIFIER '=' expression
expression   -> term expr'
expr'        -> '+' term expr' | '-' term expr' | ε
term         -> factor term'
term'        -> '*' factor term' | '/' factor term' | ε
factor       -> '(' expression ')' | NUMBER | IDENTIFIER
```

Precedence falls out of the level structure (`factor` binds tightest), and
left associativity comes from threading the left operand through `expr'` /
`term'`.

## 5. Compilation pipeline

`main.cpp` runs this pipeline on every invocation:

```
source file
    │  read through a CharSource (single-buffer OR double-buffer)
    ▼
LEXER        characters -> tokens           (lexical errors reported here)
    ▼
PARSER       tokens -> statements/ASTs      (syntax errors + recovery here)
    ▼
EVALUATOR    each AST evaluated against the symbol table
             (evaluation errors caught per-statement; later lines still run)
    ▼
per-line results + final COMPILATION SUMMARY (error counts per technique)
```

The process exit code is `0` when there were no errors of any kind, and `1`
when at least one lexical/syntax/evaluation error occurred — useful for
scripting/CI.

## 6. Recursive-descent parser

`Parser` in `src/parser.cpp` keeps the token vector produced by the lexer and
implements one function per grammar nonterminal (`parseExpression`,
`parseExprPrime`, `parseTerm`, `parseTermPrime`, `parseFactor`, ...).
Two tokens of lookahead distinguish `assignment` (`IDENTIFIER =`) from an
expression statement.
After each statement exactly one `NEWLINE` (or `EOF`) must remain;
anything else is an error handled as described in
[docs/error_recovery.md](docs/error_recovery.md).

## 7. AST

Each statement builds an AST that structurally encodes precedence:

```
input : 3 + 4 * 2

BinaryOp: +
  Number: 3
  BinaryOp: *
    Number: 4
    Number: 2
```

Node kinds (`src/ast.h`): `NumberNode`, `VariableNode`, `BinaryOpNode`,
`AssignNode`. Every node can `print` itself in this indented form
(`--ast` flag) and `evaluate` itself against the symbol table.
Unary minus from error production EP2 is represented without new node
types as `BinaryOp('-', Number(0), operand)`.

## 8. Symbol table

A flat map name → value plus the line where the variable was first assigned
(`src/symbol_table.h`). The lab language has one global scope, so no scope
stack is needed.

* assignment defines or overwrites;
* lookup of a never-assigned variable raises a clear evaluation error
  ("Undefined variable 'x' (used before assignment).");
* `--symtab` prints the final table sorted by name.

## 9. Double buffering

`src/buffer.h/.cpp` defines a forward-only `CharSource` interface
(`getc()`, `peek()`, `ungetc()`, `name()`); the lexer is written against the
interface, so either strategy plugs in unchanged.

`DoubleBufferSource` is the classic two-buffer scheme adapted to streaming:

* two fixed physical buffers (`slot_[0]`, `slot_[1]`, 4096 bytes each);
* while the lexer consumes the ACTIVE buffer, the producer thread fills the
  other one with the next chunk of the file;
* when the consumer reaches the end of the active buffer's data it releases
  that buffer back to the producer, waits until some buffer holds fresh
  data, switches to the OLDEST filled slot and continues — so tokens
  spanning a boundary are assembled transparently;
* EOF is a flag set by the producer after its short final read; `next()`
  then returns `-1` forever;
* verified edge cases (see `tests/buffering/`): file smaller than a buffer,
  exactly one buffer (4096 bytes), an identifier straddling byte 4096,
  and multi-megabyte inputs.

## 10. Multi-threading architecture

Textbook producer–consumer over a bounded queue of two slots:

```
producer thread                         consumer thread (= lexer)
---------------                         -------------------------
wait while both buffers unread   <----> wait while no buffer filled
read next chunk into my slot            take OLDEST filled buffer (FIFO)
publish slot index into filledQ_        read chars; on exhaustion release
                                        the slot and notify the producer
```

Shared state is guarded by one `std::mutex`; two `std::condition_variable`s
coordinate hand-off (`cv_space_` for the producer, `cv_data_` for the
consumer); all waits use predicates, so spurious wake-ups are harmless.
The FIFO order guarantees bytes are delivered strictly in file order and
that the producer never touches a buffer the consumer is still reading.
Destruction sets a stop flag, wakes both sides and joins the thread.
The driver reports how many buffers the producer filled
(`producer thread filled N buffer(s)`), demonstrating real threaded
execution.

## 11. Single-buffer implementation

`SingleBufferSource` loads the whole file into ONE contiguous buffer up
front and serves characters from memory. It performs exactly the same
lexical work as the double-buffered version (same lexer, same token stream —
verified by every test run and by the benchmark), differing only in the
buffering strategy. Select with `--buffer=single`; the default is
`--buffer=double` (the multi-threaded pipeline).

## 12. Error recovery — exactly three techniques

Detailed in [docs/error_recovery.md](docs/error_recovery.md):

1. **Panic-mode** — discard tokens until a synchronization token
   (`NEWLINE` or `EOF`) when a statement cannot begin; used so one bad line
   never stops the whole file.
2. **Phrase-level** — local fixes at the error site: insert missing `)`,
   insert default operand `0`, delete an unexpected token and retry,
   delete junk after a complete expression.
3. **Error productions** — dedicated grammar handling for known mistakes:
   EP1 empty parentheses `()` → value 0; EP2 unary `+`/`-` where an operand
   belongs (repeated operators like `3 + + 4`); EP3 misplaced/chained
   assignment (`2 = 3`, `v + 1 = 7`, `w = v = 9`).

Every diagnostic states line number, unexpected token, expectation,
recovery technique used, corrective action, and whether parsing continued;
the summary counts how often each technique fired.

Global correction (minimum-distance correction over the remaining input)
is the fourth theoretical technique discussed in lectures, but it requires
searching the space of possible corrections and does not fit a one-pass
recursive-descent lab parser.

**Global correction is not implemented in this project.**
It appears nowhere in the code; the three implemented techniques above are
the complete set.

---

## 13. Complete command reference

### 13.1 Building

| Command | What it does |
|---|---|
| `.\build.bat` (Windows) | Compiles all sources into `mini_compiler.exe` with `g++ -std=c++17 -Wall -Wextra -O2 -pthread -Isrc src/main.cpp src/buffer.cpp src/lexer.cpp src/parser.cpp -o mini_compiler.exe`. Run once after cloning, and again after editing sources. |
| `make` or `make all` (Linux/MSYS2) | Same build via the Makefile. |
| `make clean` | Deletes the executable and object files. |
| `make test` | Builds, then runs the PowerShell test runner (see §14). |
| `make bench` | Builds, then runs the benchmark suite (see §15). |

Requirements: g++ supporting C++17, pthreads. No other dependencies.

### 13.2 Running the compiler

```
mini_compiler <file> [--lex] [--ast] [--symtab] [--buffer=single|double] [--bench N] [--help]
```

`<file>` is required; flags may be combined in any order. Exit code is `0`
on success, `1` if any errors occurred.

#### (a) No flags — full pipeline (default)

Lexes, parses, evaluates every statement, prints one result line per
statement and the summary. Uses the multi-threaded double-buffer strategy.

```text
> mini_compiler tests\valid\v05_variables.txt
Lexical analysis complete (double-buffer strategy, producer thread filled 1 buffer(s)): 76 tokens.
Parsing complete: 16 statement(s).
Line 2: x = 10
Line 3: y = 5
Line 4: 20
Line 5: z = 50
...
Line 17: 3
================ COMPILATION SUMMARY ================
Lexical errors:     0
Syntax errors:      0  (panic-mode: 0, phrase-level: 0, error-productions: 0)
Evaluation errors:  0
Result: input processed successfully with no errors.
=====================================================
```

Result-line formats: `Line N: value` for bare expressions, `Line N: name = value`
for assignments.

#### (b) `--lex` — dump the token stream

Shows every token the lexer produced (line number, type, lexeme). Useful to
inspect comment/newline handling, malformed numbers and buffering effects.

```text
> mini_compiler tests\valid\v02_precedence.txt --lex
Lexical analysis complete (double-buffer strategy, producer thread filled 1 buffer(s)): 74 tokens.
================ TOKEN STREAM =================
LINE   TYPE         LEXEME
-----------------------------------------------
2      NUMBER       3
2      PLUS         +
2      NUMBER       4
2      MULTIPLY     *
2      NUMBER       2
3      NUMBER       20
...
===============================================
```

#### (c) `--ast` — print abstract syntax trees

Prints one indented tree per parsed statement; nesting shows precedence.

```text
> mini_compiler demo.txt --ast        # demo.txt contains:  x = (2 + 3) * 4
Parsing complete: 1 statement(s).

================ ABSTRACT SYNTAX TREE ================
--- Statement #1 (line 1) ---
  Assign: x
    BinaryOp: *
      BinaryOp: +
        Number: 2
        Number: 3
      Number: 4
======================================================
Line 1: x = 20
```

#### (d) `--symtab` — print the final symbol table

After evaluation, prints every variable with its final value and the line
where it was first defined.

```text
> mini_compiler tests\valid\v05_variables.txt --symtab
...
================ SYMBOL TABLE ================
NAME              VALUE             DEFINED AT LINE
------------------------------------------------
counter           3                  14
hours             8                  8
pay               20                 9
rate              2.5                7
total             66                 12
x                 11                 2
y                 5                  3
z                 50                 5
==============================================
```

#### (e) `--buffer=single|double` — choose the input strategy

* `--buffer=single`: whole file loaded into one contiguous buffer up front;
  status line reads `(single-buffer strategy)`.
* `--buffer=double` (default): multi-threaded two-buffer pipeline; status
  line reports how many times the producer thread filled a buffer, proving
  the threaded path really ran:

```text
> mini_compiler tests\valid\v01_basic_arithmetic.txt --buffer=single
Lexical analysis complete (single-buffer strategy): 18 tokens.
...

> mini_compiler tests\valid\v01_basic_arithmetic.txt --buffer=double
Lexical analysis complete (double-buffer strategy, producer thread filled 1 buffer(s)): 18 tokens.
...
```

Both strategies always produce identical output apart from that status line
(enforced by the test suite and the benchmark).

#### (f) `--bench [N]` — performance comparison

Times PURE LEXING of the given file under both strategies, N runs each
(default 5). Verifies both produce identical token streams, then reports
average/min time, token count and throughput. Parsing/evaluation are skipped
so the measurement isolates the buffering strategy.

```text
> mini_compiler build\perf\large.txt --bench 10
================ PERFORMANCE BENCHMARK ================
File: build\perf\large.txt (10000071 bytes)
Runs per strategy: 10
Double-buffer capacity: 4096 bytes x 2
(double-buffer lexing runs a dedicated producer thread)

STRATEGY              AVG (ms)    MIN (ms)      TOKENS        TOKENS/SEC
-------------------------------------------------------
single                 376.948     366.186     3299671           8753644
double                 381.780     372.691     3299671           8642856

Token streams identical across strategies: YES
=======================================================
```

Timings vary between machines/runs; token counts and the "identical" line
must not.

#### (g) `--help` — usage text

Prints the option summary shown above and exits.

### 13.3 Test & benchmark scripts (PowerShell)

| Command | What it does |
|---|---|
| `powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1` | Runs all 19 golden-file tests (see §14). Prints PASS/FAIL per case and a final count; exits non-zero on failure. |
| `powershell -ExecutionPolicy Bypass -File tests\generate_buffering_tests.ps1` | Regenerates the four deterministic buffer-boundary inputs and their `.expected` files into `tests\buffering\`, then sanity-checks that double-buffer output matches them byte-for-byte. |
| `powershell -ExecutionPolicy Bypass -File tests\generate_perf_inputs.ps1` | Generates valid expression programs of ~50 KB, ~1 MB and ~10 MB into `build\perf\` for benchmarking. |
| `powershell -ExecutionPolicy Bypass -File tests\run_benchmark.ps1 [runs]` | Regenerates perf inputs (if missing sizes) and runs `--bench <runs>` (default 7) on small, medium and large files. |

Equivalent shortcuts: `make test` and `make bench`.

## 14. Tests

```
powershell -ExecutionPolicy Bypass -File tests/run_tests.ps1
```

19 tests, each an input `.txt` plus a checked-in `.expected` output that the
runner diffs against (the strategy-naming status line is normalized away):

* **valid/** (6): basic arithmetic, operator precedence, parentheses,
  floating point, variables/reassignment, comments & blank lines.
* **invalid/** (9): one case per recovery technique (panic-mode, missing
  `)`, missing operand, EP1 empty parens, EP2 unary signs, EP3 misplaced
  assignment), a multi-error file exercising all techniques together,
  lexical-error recovery, and evaluation errors (division by zero,
  undefined variable).
* **buffering/** (4): file smaller than one buffer, EXACTLY one buffer
  (4096 bytes), a token straddling the byte-4096 boundary, and a
  multi-megabyte file. Each is run through BOTH strategies and must match
  its expected output.

Expected sample run:

```
=== valid ===
PASS  v01_basic_arithmetic.txt
... (all PASS)
=== buffering ===
PASS  b01_smaller_than_buffer.txt  [single + double]
...
RESULT: 19 passed, 0 failed
```

## 15. Performance testing

```
powershell -ExecutionPolicy Bypass -File tests/run_benchmark.ps1 [runs]
```

Generates three input sizes (~50 KB, ~1 MB, ~10 MB) and runs `--bench`,
which times pure lexing under both strategies, verifies that both produce
identical token streams, and reports average/min time, token count and
tokens/sec. Measured results and analysis are in
[docs/performance_report.md](docs/performance_report.md). Headline numbers
(g++ 16.2 `-O2`, warm file cache, 15-run averages):

| File Size        | Single Buffer | Double Buffer | Difference        |
|------------------|---------------|---------------|-------------------|
| small (50 KB)    | 2.879 ms      | 3.147 ms      | +0.268 ms (+9.3%) |
| medium (1 MB)    | 41.702 ms     | 45.517 ms     | +3.815 ms (+9.1%) |
| large (10 MB)    | 402.795 ms    | 415.955 ms    | +13.160 ms (+3.3%)|

Honest observation: with I/O served from the OS cache there is little
latency for the producer thread to hide, so double buffering pays a small
constant synchronization cost instead; the gap narrows as files grow,
matching the theory that double buffering wins when filling is slow
relative to consumption.

## 16. Example session

Input (`tests/invalid/e07_multiple_errors.txt`):

```
# Many errors in one file: the parser must recover and continue every time
ok1 = (2 + 3
* nonsense
ok2 = ok1 * ()
ok3 = ok1 + ok2
+ leading sign line
final = ok3 * 2
```

Output (abridged; every diagnostic names found/expected/recovery/action):

```
Syntax Error at line 2:
  Missing ')' for '(' opened at line 2; reached '\n' (NEWLINE).
  Expected ')'.
  Recovery: Phrase-level recovery.
  Action: Inserted missing ')' (end of group assumed).
  Parsing continued.

Syntax Error at line 3:
  Statement begins with unexpected token '*' (MULTIPLY).
  Expected IDENTIFIER, NUMBER or '('.
  Recovery: Panic-mode recovery.
  Action: Skipped tokens until newline/end of file.
  Parsing continued.

Syntax Error at line 4:
  Empty parentheses '()'.
  Expected an expression between '(' and ')'.
  Recovery: Error production.
  Action: Used placeholder value 0 for the empty group.
  Parsing continued.
...
Line 2: ok1 = 5
Line 4: ok2 = 0
Line 5: ok3 = 5
Evaluation Error at line 6:
  Undefined variable 'leading' (used before assignment).
  Parsing continued.
Line 7: final = 10
================ COMPILATION SUMMARY ================
Lexical errors:     0
Syntax errors:      5  (panic-mode: 1, phrase-level: 2, error-productions: 2)
Evaluation errors:  1
Result: finished with 6 error(s); parsing recovered and continued.
=====================================================
(exit code: 1)
```

Note how every intact statement was still parsed and evaluated despite five
syntax errors and one evaluation error — that is recovery working.

## 17. Limitations

* Language scope is deliberate: arithmetic expressions, assignment,
  comments — no control flow, functions, strings or arrays.
* One global scope; variables cannot be undeclared.
* Global error correction is not implemented (by design — see §12).
* On fast local disks with a warm OS cache the threaded double buffer adds
  a small measured overhead rather than a speedup (documented honestly in
  `docs/performance_report.md`); its benefit appears with genuinely slow
  input sources.
* Windows paths/executable name are used in examples (`mini_compiler.exe`);
  on Linux/MSYS2 the binary is `./mini_compiler` built via `make`.
