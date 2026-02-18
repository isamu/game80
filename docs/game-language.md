# GAME III Language Reference

GAME III is a compact programming language designed by Satoshi Nakajima (1979) for writing compilers targeting microprocessors.

## Variables

- `A`-`Z` — 26 variables, 16-bit signed integers
- Multi-letter names (e.g., `AB`) still refer to the first letter (`A`)

## Arrays

- `V:idx)` — byte array: read/write byte at address `V + idx`
- `V(idx)` — word array: read/write 16-bit word at address `V + idx*2`
- Negative indices are supported

## Constants

- `123` — decimal
- `$FF` — hexadecimal (prefix `$`)
- `"A"` — character code (ASCII value of `A`)

## Operators (flat precedence, left-to-right)

### Binary
| Op | Meaning |
|----|---------|
| `+` | Addition |
| `-` | Subtraction |
| `*` | Multiplication |
| `/` | Division (remainder stored, accessed via `%`) |
| `=` | Equal (returns 1 or 0) |
| `<>` | Not equal |
| `<` | Less than |
| `>` | Greater than |
| `<=` | Less than or equal |
| `>=` | Greater than or equal |

### Unary (prefix)
| Op | Meaning |
|----|---------|
| `-` | Negate |
| `+` | Absolute value |
| `#` | Logical NOT |
| `'` | Random (0 to n-1) |
| `%` | Last division remainder |

## Control Flow

| Syntax | Meaning |
|--------|---------|
| `#=expr` | GOTO line number |
| `!=expr` | GOSUB (call subroutine at line) |
| `]` | RETURN from subroutine |
| `;=expr` | IF — if expr is 0, skip rest of line |
| `@` | DO (mark loop start) |
| `@=(expr)` | UNTIL — loop back if expr is 0 |
| `V=start,end` | FOR — iterate V from start to end |
| `@=V+step` | NEXT — increment and loop back |

## Output

| Syntax | Meaning |
|--------|---------|
| `"text"` | Print string literal |
| `/` | Print newline |
| `?=expr` | Print decimal number |
| `??=expr` | Print 4-digit hex |
| `?$=expr` | Print 2-digit hex (byte) |
| `?(w)=expr` | Print decimal with width `w` |
| `$=expr` | Print character (by ASCII code) |
| `.=expr` | Print `expr` spaces |
| `>=expr` | Print `expr` spaces (cursor) |

## Input

| Syntax | Meaning |
|--------|---------|
| `?` | Read decimal number from user |
| `$` | Read single character |

## Special Commands

| Syntax | Meaning |
|--------|---------|
| `**` | Comment (rest of line ignored) |
| `*TN` | Trace on |
| `*TF` | Trace off |
| `*LD` | Load source file |
| `*QU` | Quit program |
| `'=expr` | Set random seed |

## Program Structure

- Each line starts with a line number (e.g., `10`, `20`, `100`)
- Multiple statements can appear on one line, separated by spaces
- Lines are executed in order unless redirected by GOTO/GOSUB
- Line numbers do not need to be sequential

## Example

```
10** Hello World **
20 "Hello, GAME!" /
30 I=1,5 ?=I " " @=I+1
40 /
```
