# Error Recovery in the Mini Compiler

The parser implements **exactly three** error-recovery techniques:

1. Panic-mode recovery
2. Phrase-level recovery
3. Error productions

**Global correction is not implemented in this project.**
(It is the fourth theoretical technique discussed in lectures: it considers
the minimum total edit distance between the remaining input and some correct
sentential form. It requires global search over the parse and is far beyond
what a one-pass recursive-descent lab parser should do, so it was left out
by design rather than approximated.)

Each diagnostic printed by the compiler names the technique that handled the
error, what was found, what was expected, what corrective action was taken,
and whether parsing continued.

---

## 1. Panic-mode recovery

* **When:** a statement cannot even begin - the current token is not one
  that may start a statement (`IDENTIFIER`, `NUMBER`, `'('`; unary `+`/`-`
  are intercepted by an error production instead).
* **What it does:** discards tokens until a *synchronization token*. The
  language has one statement per line, so `NEWLINE` is the natural sync
  point; `EOF` is the ultimate fallback. The newline itself is consumed so
  parsing resumes cleanly at the next line.
* **Effect:** one broken line never terminates compilation of the rest of
  the file.
* Example (see `tests/invalid/e01_panic_mode.txt`):

  ```
  Syntax Error at line 3:
    Statement begins with unexpected token '*' (MULTIPLY).
    Expected IDENTIFIER, NUMBER or '('.
    Recovery: Panic-mode recovery.
    Action: Skipped tokens until newline/end of file.
    Parsing continued.
  ```

## 2. Phrase-level recovery

Local correction at the error site, applied when the fix is small and safe:

| Situation                              | Local correction                          |
|----------------------------------------|-------------------------------------------|
| Missing closing parenthesis            | insert virtual `)`                        |
| Missing operand before newline/EOF/`)` | insert default operand `0`                |
| Unexpected token where a factor belongs| delete the token and retry the rule       |
| Junk after a complete expression       | delete tokens up to end of line           |

Examples (see `tests/invalid/e02_...` and `e03_...`):

```
Syntax Error at line 2:
  Missing ')' for '(' opened at line 2; reached '\n' (NEWLINE).
  Expected ')'.
  Recovery: Phrase-level recovery.
  Action: Inserted missing ')' (end of group assumed).

Syntax Error at line 3:
  Unexpected NEWLINE '\n' where an operand was required.
  Expected NUMBER, IDENTIFIER or '('.
  Recovery: Phrase-level recovery.
  Action: Inserted default operand 0.
```

## 3. Error productions

Known mistake patterns are recognized by dedicated grammar handling instead
of failing generically. The parser still emits a syntax-error diagnostic
(the input is not silently accepted), but evaluation continues sensibly.

| ID  | Pattern                                  | Grammar rule added                    | Recovery action                                   |
|-----|------------------------------------------|---------------------------------------|---------------------------------------------------|
| EP1 | Empty parentheses `()`                   | factor → `'(' ')'`                    | placeholder value `0` for the group               |
| EP2 | Unary `+`/`-` where an operand belongs   | factor → `'+' factor` \| `'-' factor` | sign folded into operand; `-x` ≡ `(0 - x)`        |
| EP3 | Misplaced assignment                     | statement tail → `'=' expr`           | RHS parsed then ignored; assignment has no effect |

EP3 covers three concrete mistakes: numeric left side (`2 = 3`),
assignment in mid-expression (`v + 1 = 7`) and chained assignment
(`w = v = 9`). See `tests/invalid/e04..e06` for runnable demonstrations.

## How the techniques cooperate

A single line may trigger several recoveries layered on top of each other;
`tests/invalid/e07_multiple_errors.txt` shows panic mode, phrase-level fixes
and error productions all firing in one file while every later statement is
still parsed and evaluated. The final summary counts how often each
technique was used:

```
Syntax errors:      5  (panic-mode: 1, phrase-level: 2, error-productions: 2)
```

## Lexical recovery (for completeness)

The lexer also recovers locally so lexical noise never reaches the parser as
garbage tokens: illegal characters are reported and skipped, malformed
numbers such as `12abc` or `3.4.5` are reported once with their offending
tail discarded, keeping the valid numeric prefix.
