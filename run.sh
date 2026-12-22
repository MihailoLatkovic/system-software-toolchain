./assembler -o tests/main.o tests/main.s
./assembler -o tests/math.o tests/math.s
./assembler -o tests/handler.o tests/handler.s
./assembler -o tests/isr_timer.o tests/isr_timer.s
./assembler -o tests/isr_terminal.o tests/isr_terminal.s
./assembler -o tests/isr_software.o tests/isr_software.s
./linker -hex \
  -place=my_code@0x40000000 -place=math@0xF0000000 \
  -o program.hex \
  tests/math.o tests/isr_terminal.o tests/isr_timer.o tests/isr_software.o tests/handler.o tests/main.o
./emulator program.hex