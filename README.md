# System Software Toolchain – Assembler, Linker and Emulator

A complete toolchain in C++ for a custom 32-bit architecture: an **assembler** (Flex/Bison), a **linker** that produces either an executable hex image or a relocatable object file, and an **emulator** that runs the result.

```
 .s source ──▶ assembler ──▶ .o (text object) ──▶ linker ──▶ program.hex ──▶ emulator
                                                   │
                                                   └──▶ .o (relocatable, for another link pass)
```

Course project – System Software, School of Electrical Engineering, University of Belgrade.

---

## Target architecture

- 32-bit, little-endian, byte-addressable memory
- 16 general-purpose registers `%r0`–`%r15` (`%r0` is hard-wired to 0, `%r14` = `%sp`, `%r15` = `%pc`)
- 3 control/status registers: `%status`, `%handler`, `%cause`
- Fixed 4-byte instruction format:

```
| OC (4) | MOD (4) | RegA (4) | RegB (4) | RegC (4) | Disp (12, signed) |
```

Instruction groups: `halt`, `int`, `call`, jumps (`jmp`, `beq`, `bne`, `bgt`), `xchg`, arithmetic (`add`, `sub`, `mul`, `div`), logic (`not`, `and`, `or`, `xor`), shifts (`shl`, `shr`), `ld`/`st`, `push`/`pop`, `ret`/`iret`, `csrrd`/`csrwr`.

---

## Assembler (`src/assembler.cpp`, `misc/lexer.l`, `misc/parser.y`)

```
./assembler -o <output.o> <input.s>
```

- **Front end.** A Flex lexer and a Bison grammar call semantic actions directly. The assembler is single-pass, and forward references are resolved later through backpatching and relocations.
- **Directives:** `.global`, `.extern`, `.section`, `.word`, `.skip`, `.end`. Sections can be re-opened (GNU style), and writing continues where the section left off.
- **Addressing modes:** `$literal`, `$symbol`, `literal`, `symbol`, `[%reg]`, `[%reg + literal]`, `[%reg + symbol]`.
- **Literal pools.** Values that don't fit the 12-bit displacement (symbol addresses, large literals, jump targets) go into a per-section literal pool. Pool entries are de-duplicated and placed at the end of the section. The displacements of the instructions that use them are backpatched as PC-relative offsets.
- **Pseudo-instructions** are expanded into machine instructions. Examples: `iret` → pop `pc` + pop `status`; `st %r, symbol` → uses `%r13` as a scratch register, saved and restored with `push`/`pop`; `ld symbol` → loads the address from the pool, then dereferences it.
- **Relocations.** `R_ABS32` entries are emitted for every symbol reference left for the linker (`.word symbol`, pool entries).
- **Error checking:** multiple definitions, undefined non-extern symbols, conflicting `.global`/`.extern`, code outside a section, and a pool displacement that doesn't fit in 12 bits.

**Object file format** (text, readable):
```
#.symtab
Num Value    Size Type  Bind  Ndx  Name
0:  00000000 0    NOTYP LOC   UND
1:  00000000 0    SCTN  LOC   1    my_code
2:  00000010 0    NOTYP GLOB  1    main
...

#.my_code
91 2f 00 04 ...

#.rela.my_code
Offset   Type           Symbol   Addend
00000028 R_ABS32 handler 0
```

---

## Linker (`src/linker.cpp`, `src/linkerArgs.cpp`, `src/linkerMain.cpp`)

```
./linker -hex | -relocatable  -o <output>  [-place=<section>@<address> ...]  <input1.o> [<input2.o> ...]
```

1. **Parse** every object file into modules (symbols, sections, relocations).
2. **Check** for multiple definitions of global symbols (always) and unresolved symbols (`-hex` only, since `-relocatable` may leave externs open).
3. **Merge** sections with the same name in command-line order. Each symbol's offset is shifted by the base offset that its module contributed to the merged section.
4. In **`-hex` mode:**
   - place sections: sections named in `-place` go at fixed addresses; the rest are packed one after another after the highest placed section;
   - check that no sections overlap;
   - resolve every relocation, preferring the module-local definition and then a global definition from another module;
   - write a hex memory image: `address: b0 b1 ... b7`.
5. In **`-relocatable` mode**, write a merged object file in the same format as the assembler output, so it can be linked again.

---

## Emulator (`src/emulator.cpp`, `src/emulatorMain.cpp`)

```
./emulator <program.hex>
```

- Loads the hex image into a sparse memory map. Execution starts at `0x40000000`.
- Fetches, decodes and executes instructions until `halt`, then prints the final state of all 16 registers.
- **Interrupt handling:**
  - `int` (software interrupt) pushes `status` and `pc`, sets `cause = 4`, masks interrupts, and jumps to `%handler`;
  - an invalid opcode, an invalid mode or division by zero raises an "invalid instruction" interrupt (`cause = 1`).
- `%r0` stays zero: writes to it are ignored.

---

## Build and run

Requirements: `g++` (C++17), `flex`, `bison`, `make`.

```bash
make            # builds assembler, linker and emulator
./run.sh        # assembles tests/*.s, links them and runs the result
```

`run.sh` shows a typical flow:
```bash
./assembler -o tests/main.o tests/main.s
./assembler -o tests/math.o tests/math.s
# ...
./linker -hex -place=my_code@0x40000000 -place=math@0xF0000000 \
         -o program.hex tests/math.o tests/isr_terminal.o tests/isr_timer.o \
         tests/isr_software.o tests/handler.o tests/main.o
./emulator program.hex
```

## Project layout

```
inc/      headers (shared data structures in addons.hpp)
misc/     lexer.l (Flex), parser.y (Bison)
src/      assembler, linker and emulator sources
tests/    example assembly programs
makefile
run.sh
```
