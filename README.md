# GAME80

A GAME III language interpreter and the GAME80 compiler — a compiler written in GAME III that generates Intel 8080 machine code.

GAME III was designed by Satoshi Nakajima in 1979 as a compact language for writing cross-compilers targeting microprocessors. The GAME80 compiler, also by Nakajima, is a self-contained 8080 code generator written entirely in GAME III.

## Build

```
make
```

## Usage

```
./game <source.gm>
```

### Run samples

```
./game samples/hello.gm        # Hello World
./game samples/fizzbuzz.gm     # FizzBuzz 1-30
./game samples/fibonacci.gm    # Fibonacci sequence
```

### Run the GAME80 compiler

```
./game compiler/compiler.game
```

The compiler will prompt for memory addresses (the original target was an 8080 system). It performs a two-pass compilation of GAME source code to 8080 machine code.

## Project Structure

```
src/game.c                  GAME III interpreter (written from scratch)
compiler/compiler.game      GAME80 compiler source (Satoshi Nakajima)
samples/                    Sample GAME III programs
docs/game-language.md       GAME III language quick reference
```

## Language Overview

GAME III uses single-letter variables (A-Z), 16-bit signed arithmetic, byte/word arrays mapped to a 64KB memory space, and a minimal set of control-flow constructs (GOTO, GOSUB, IF, DO/UNTIL, FOR). See [docs/game-language.md](docs/game-language.md) for the full reference.

## References

- [GAME80 Compiler article (Japanese)](https://mztn.org/rvtl/game80.html)
- [GAME compiler source (GitHub)](https://github.com/snakajima/game-compiler)

## License

MIT — see [LICENSE](LICENSE).

The GAME80 compiler source (`compiler/compiler.game`) is by Satoshi Nakajima and is freely available from the author's repository.
