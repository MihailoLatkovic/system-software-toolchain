#ifndef _assembler_h_
#define _assembler_h_

#include <string>
#include <vector>
#include <cstdint>
#include "addons.hpp"

/* ---- inicijalizacija / kraj ---- */

void asmInit(const std::string &sourceFile, const std::string &outputFile);
// poziva se JEDNOM na pocetku, pre yyparse(). Postavlja pocetno stanje.

void asmFinish();
// poziva se na kraju (posle .end ili EOF). Radi backpatch relokacija
// i pise izlaznu datoteku na disk.

void asmError(const std::string &message);
// prijavljuje semanticku gresku (npr. duplirana labela) i prekida program.


/* ---- sekcije ---- */

void asmOpenSection(const std::string &name);
// obrada ".section ime". Ako sekcija vec postoji (ponovo otvorena, GNU stil),
// samo se nastavlja pisanje u nju od mesta gde je stala.


/* ---- simboli ---- */

void asmDefineLabel(const std::string &name);
// obrada "ime:". Simbolu upisuje trenutnu lokaciju (offset) u trenutnoj sekciji.
// Ako simbol vec ima defined=true -> greska (visestruka definicija).

void asmGlobalList(const std::vector<std::string> &symbols);
// obrada ".global a, b, c". Markira simbole kao GLOBAL (izvezeni iz ovog fajla).

void asmExternList(const std::vector<std::string> &symbols);
// obrada ".extern a, b, c". Markira simbole kao EXTERN (definisani u drugom fajlu).


/* ---- direktive sa podacima ---- */

void asmWordLiteral(uint32_t value);
// obrada ".word <literal>". Upisuje 4 bajta (little-endian) u sekciju.

void asmWordSymbol(const std::string &symbol);
// obrada ".word <simbol>". Ako je simbol vec definisan, upisuje njegovu adresu.
// Ako NIJE jos definisan (forward reference) ili je EXTERN, upisuje 0 kao
// placeholder i dodaje RelocationEntry (tip ABS32) da linker to popuni.

void asmSkip(uint32_t size);
// obrada ".skip <literal>". Upisuje 'size' nula bajtova u sekciju.

void asmEnd();
// obrada ".end". Markira kraj asembliranja (parser posle ovoga zove YYACCEPT).


/* ---- instrukcije (dodajemo jednu po jednu, trajno ostaju) ---- */

void asmHalt();
// obrada "halt". Kod je uvek 0x00000000 (sve nule po specifikaciji).

void asmInt();
// obrada "int" (softverski prekid). Jedna instrukcijska rec, OC=1.

void asmRet();
// obrada "ret" (pop pc). Jedna instrukcijska rec preko load-a sa post-inkrementom.

void asmIret();
// obrada "iret" (pop pc; pop status). DVE instrukcijske reci (hardver nema poseban opkod).

void asmPush(int reg);
// obrada "push %gpr". Store sa pred-dekrementom sp-a.

void asmPop(int reg);
// obrada "pop %gpr". Load sa post-inkrementom sp-a.

void asmNot(int reg);
// obrada "not %gpr". Logicka negacija, isti registar na A i B poziciji.

void asmXchg(int srcReg, int destReg);
// obrada "xchg %gprS, %gprD". Zamena vrednosti dva registra.

void asmAdd(int srcReg, int destReg);
void asmSub(int srcReg, int destReg);
void asmMul(int srcReg, int destReg);
void asmDiv(int srcReg, int destReg);
// aritmeticke: gprD <= gprD OP gprS

void asmAnd(int srcReg, int destReg);
void asmOr(int srcReg, int destReg);
void asmXor(int srcReg, int destReg);
// logicke: gprD <= gprD OP gprS

void asmShl(int srcReg, int destReg);
void asmShr(int srcReg, int destReg);
// pomeracke: gprD <= gprD OP gprS

void asmCsrrd(int csrIndex, int gprIndex);
// obrada "csrrd %csr, %gpr". gpr <= csr (citanje kontrolnog registra).

void asmCsrwr(int gprIndex, int csrIndex);
// obrada "csrwr %gpr, %csr". csr <= gpr (upis u kontrolni registar).

void asmLdReg(int srcReg, int destReg);
// obrada "ld %reg, %gpr" (registar-u-registar kopija). Deli granu sa add/sub/itd.

void asmLd(OperandInfo opd, int destReg);
// obrada "ld operand, %gpr" za sve preostale oblike operanda ($lit, lit, [%reg], [%reg+lit]).

void asmSt(int srcReg, OperandInfo opd);
// obrada "st %gpr, operand". operand mora biti memorijski oblik (ne $lit, ne goli registar).

void asmLdImmSym(const std::string &symbol, int destReg);
// obrada "ld $simbol, %gpr". Adresa simbola ide u literal pool, ucitava se PC-relativno.

void asmLdMemSym(const std::string &symbol, int destReg);
// obrada "ld simbol, %gpr". Dve instrukcijske reci: ucitaj adresu iz pool-a, pa dereferenciraj.

void asmLdMemRegSym(int reg, const std::string &symbol, int destReg);
// obrada "ld [%reg+simbol], %gpr". Vrednost simbola iz pool-a + registar kao baza adrese.

void asmStMemSym(int srcReg, const std::string &symbol);
// obrada "st %gpr, simbol". Koristi %r13 kao privremeni registar (cuva/vraca push/pop).

void asmStMemRegSym(int srcReg, int reg, const std::string &symbol);
// obrada "st %gpr, [%reg+simbol]". Isto, %r13 kao privremeni registar.

void asmCall(const std::string &target, bool isSymbol);
// obrada "call operand". Uvek preko literal pool-a (push pc; pc<=mem32[pc+D]).

void asmJmp(const std::string &target, bool isSymbol);
// obrada "jmp operand". pc<=mem32[pc+D].

void asmBeq(int reg1, int reg2, const std::string &target, bool isSymbol);
void asmBne(int reg1, int reg2, const std::string &target, bool isSymbol);
void asmBgt(int reg1, int reg2, const std::string &target, bool isSymbol);
// uslovni skokovi: if (gpr1 cmp gpr2) pc<=mem32[pc+D].


/* ---- pomocne funkcije za instrukcije (sledeci korak) ---- */

int getRegIndex(const std::string &reg);
// vraca broj (0-15) registra na osnovu njegovog imena (%r0..%r15, %sp, %pc,
// %status, %handler, %cause -> status=0, handler=1, cause=2).

void writeCode(uint32_t instruction);
// upisuje 4 bajta masinske instrukcije u tekucu sekciju (little-endian),
// pomera lokacioni brojac za 4.

uint32_t parseLiteral(const std::string &text);
// pretvara tekst literala ("0x1A", "-5", "10") u uint32_t vrednost.

#endif