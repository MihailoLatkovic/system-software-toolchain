CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Iinc
.PHONY: all clean
all: assembler linker emulator
assembler: src/assembler.cpp lex.yy.cpp parser.tab.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@
lex.yy.cpp: misc/lexer.l parser.tab.cpp
	flex -o lex.yy.cpp misc/lexer.l
parser.tab.cpp: misc/parser.y
	bison -d -o parser.tab.cpp misc/parser.y
linker: src/linker.cpp src/linkerArgs.cpp src/linkerMain.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@
emulator: src/emulator.cpp src/emulatorMain.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

clean:
	rm -f assembler linker emulator lex.yy.cpp parser.tab.cpp parser.tab.h