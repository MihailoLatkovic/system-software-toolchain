#include "assembler.hpp"
#include "addons.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>

/* Jedan globalni kontekst asembliranja za ceo proces - dovoljno je jer se
   asembler pokrece jednom po ulaznoj datoteci (jedan main(), jedan poziv yyparse()). */
static AssemblerContext ctx;
static int nextSectionNumber = 0;

static Section& currentSectionRef() {
    return ctx.sections[ctx.currentSection];
}

static SymDef* findSymbol(const std::string &name) {
    for (auto &s : ctx.symtab.tabela)
        if (s.name == name) return &s;
    return nullptr;
}

/* Vraca postojeci zapis simbola, ili pravi novi "prazan" zapis (jos nedefinisan)
   ako se simbol prvi put pominje - npr. kroz .global pre same definicije labelom. */
static SymDef& findOrCreateSymbol(const std::string &name) {
    SymDef* existing = findSymbol(name);
    if (existing) return *existing;

    SymDef sym;
    sym.name = name;
    sym.loc = 0;
    sym.flag = SymbolFlag::LOCAL;
    sym.section = "";
    sym.numSec = -1;
    sym.defined = false;
    ctx.symtab.tabela.push_back(sym);
    return ctx.symtab.tabela.back();
}

void asmInit(const std::string &sourceFile, const std::string &outputFile) {
    ctx.sourceFile = sourceFile;
    ctx.symtab.file = sourceFile;
    ctx.outputFile = outputFile;
    ctx.currentSection = "";
    nextSectionNumber = 0;
}

void asmOpenSection(const std::string &name) {
    auto it = ctx.sections.find(name);
    if (it == ctx.sections.end()) {
        Section sec;
        sec.name = name;
        sec.numSec = nextSectionNumber++;
        ctx.sections[name] = sec;
        ctx.sectionOrder.push_back(name);
    }
    /* ako sekcija vec postoji, samo se "vracamo" u nju (GNU stil) -
       njen locationCounter/code/relocations ostaju ocuvani iz map-e */
    ctx.currentSection = name;
}

void asmDefineLabel(const std::string &name) {
    if (ctx.currentSection.empty()) {
        asmError("labela '" + name + "' definisana van sekcije");
        return;
    }
    Section &sec = currentSectionRef();
    SymDef &sym = findOrCreateSymbol(name);
    if (sym.defined) {
        asmError("visestruka definicija simbola '" + name + "'");
        return;
    }
    sym.loc = sec.locationCounter;
    sym.section = sec.name;
    sym.numSec = sec.numSec;
    sym.defined = true;
}

void asmGlobalList(const std::vector<std::string> &symbols) {
    for (auto &name : symbols) {
        SymDef &sym = findOrCreateSymbol(name);
        if (sym.flag == SymbolFlag::EXTERN) {
            asmError("simbol '" + name + "' je vec deklarisan kao extern, ne moze biti i global");
            continue;
        }
        sym.flag = SymbolFlag::GLOBAL;
    }
}

void asmExternList(const std::vector<std::string> &symbols) {
    for (auto &name : symbols) {
        SymDef &sym = findOrCreateSymbol(name);
        if (sym.defined) {
            asmError("simbol '" + name + "' je vec definisan lokalno, ne moze biti extern");
            continue;
        }
        if (sym.flag == SymbolFlag::GLOBAL) {
            asmError("simbol '" + name + "' je vec deklarisan kao global, ne moze biti i extern");
            continue;
        }
        sym.flag = SymbolFlag::EXTERN;
    }
}

void asmSkip(uint32_t size) {
    if (ctx.currentSection.empty()) {
        asmError(".skip van sekcije");
        return;
    }
    Section &sec = currentSectionRef();
    for (uint32_t i = 0; i < size; i++)
        sec.code.push_back(0);
    sec.locationCounter += size;
}

void asmWordLiteral(uint32_t value) {
    if (ctx.currentSection.empty()) {
        asmError(".word van sekcije");
        return;
    }
    Section &sec = currentSectionRef();
    /* little-endian upis 4 bajta, po specifikaciji arhitekture */
    sec.code.push_back(value & 0xFF);
    sec.code.push_back((value >> 8) & 0xFF);
    sec.code.push_back((value >> 16) & 0xFF);
    sec.code.push_back((value >> 24) & 0xFF);
    sec.locationCounter += 4;
}

void asmWordSymbol(const std::string &symbol) {
    if (ctx.currentSection.empty()) {
        asmError(".word van sekcije");
        return;
    }
    Section &sec = currentSectionRef();
    uint32_t offset = sec.locationCounter;
    /* placeholder - .word sam po sebi rezervise prostor, ne treba pool, samo relokacija */
    sec.code.push_back(0); sec.code.push_back(0);
    sec.code.push_back(0); sec.code.push_back(0);
    sec.locationCounter += 4;
    sec.relocations.push_back({offset, symbol, RelocationType::ABS32, 0});
}
 
int getRegIndex(const std::string &reg) {
    if (reg == "%status")  return 0;
    if (reg == "%handler") return 1;
    if (reg == "%cause")   return 2;
    if (reg == "%sp")      return 14;
    if (reg == "%pc")      return 15;
    /* ostaje oblik "%rN" - preskoci prva dva karaktera ('%','r') i pretvori broj */
    return std::stoi(reg.substr(2));
}

void writeCode(uint32_t instruction) {
    if (ctx.currentSection.empty()) {
        asmError("instrukcija van sekcije");
        return;
    }
    Section &sec = currentSectionRef();
    sec.code.push_back(instruction & 0xFF);
    sec.code.push_back((instruction >> 8) & 0xFF);
    sec.code.push_back((instruction >> 16) & 0xFF);
    sec.code.push_back((instruction >> 24) & 0xFF);
    sec.locationCounter += 4;
}

/* Gradi 32-bitnu instrukcijsku rec iz polja formata (OC MOD RegA RegB RegC Disp),
   vodeci racuna da OC/MOD zavrse na najnizoj adresi (byte I) kad writeCode()
   upise vrednost little-endian redosledom. */
static uint32_t encodeInstruction(uint8_t oc, uint8_t mod, uint8_t regA, uint8_t regB, uint8_t regC, int32_t disp) {
    uint32_t d = (uint32_t)disp & 0xFFF; // 12-bitni disp (dvojni komplement ako je negativan)
    uint8_t byteI   = ((oc & 0xF) << 4) | (mod & 0xF);
    uint8_t byteII  = ((regA & 0xF) << 4) | (regB & 0xF);
    uint8_t byteIII = ((regC & 0xF) << 4) | ((d >> 8) & 0xF);
    uint8_t byteIV  = d & 0xFF;
    return ((uint32_t)byteIV << 24) | ((uint32_t)byteIII << 16) | ((uint32_t)byteII << 8) | byteI;
}

void asmHalt() {
    writeCode(0x00000000);
}

void asmInt() {
    writeCode(encodeInstruction(0x1, 0x0, 0, 0, 0, 0));
}

void asmRet() {
    /* pop pc: gpr[A]<=mem32[gpr[B]]; gpr[B]<=gpr[B]+D; A=pc(15), B=sp(14), D=4 */
    writeCode(encodeInstruction(0x9, 0x3, 15, 14, 0, 4));
}

void asmIret() {
    /* pop pc (isto kao ret) */
    writeCode(encodeInstruction(0x9, 0x3, 15, 14, 0, 4));
    /* pop status: csr[A]<=mem32[gpr[B]]; gpr[B]<=gpr[B]+D; A=status(0), B=sp(14), D=4 */
    writeCode(encodeInstruction(0x9, 0x7, 0, 14, 0, 4));
}

void asmPush(int reg) {
    /* sp<=sp-4; mem32[sp]<=gpr; store MOD=0001: gpr[A]<=gpr[A]+D; mem32[gpr[A]]<=gpr[C]; A=sp(14), D=-4, C=reg */
    writeCode(encodeInstruction(0x8, 0x1, 14, 0, reg, -4));
}

void asmPop(int reg) {
    /* gpr<=mem32[sp]; sp<=sp+4; load MOD=0011: gpr[A]<=mem32[gpr[B]]; gpr[B]<=gpr[B]+D; A=reg, B=sp(14), D=4 */
    writeCode(encodeInstruction(0x9, 0x3, reg, 14, 0, 4));
}

void asmNot(int reg) {
    /* gpr<=~gpr; logicka MOD=0000: gpr[A]<=~gpr[B]; A=B=reg */
    writeCode(encodeInstruction(0x6, 0x0, reg, reg, 0, 0));
}

void asmXchg(int srcReg, int destReg) {
    /* temp<=gprB; gprB<=gprC; gprC<=temp; RegA se ne koristi (0) */
    writeCode(encodeInstruction(0x4, 0x0, 0, srcReg, destReg, 0));
}

void asmAdd(int srcReg, int destReg) {
    /* gprD<=gprD+gprS; A=B=destReg, C=srcReg */
    writeCode(encodeInstruction(0x5, 0x0, destReg, destReg, srcReg, 0));
}

void asmSub(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x5, 0x1, destReg, destReg, srcReg, 0));
}

void asmMul(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x5, 0x2, destReg, destReg, srcReg, 0));
}

void asmDiv(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x5, 0x3, destReg, destReg, srcReg, 0));
}

void asmAnd(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x6, 0x1, destReg, destReg, srcReg, 0));
}

void asmOr(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x6, 0x2, destReg, destReg, srcReg, 0));
}

void asmXor(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x6, 0x3, destReg, destReg, srcReg, 0));
}

void asmShl(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x7, 0x0, destReg, destReg, srcReg, 0));
}

void asmShr(int srcReg, int destReg) {
    writeCode(encodeInstruction(0x7, 0x1, destReg, destReg, srcReg, 0));
}

void asmCsrrd(int csrIndex, int gprIndex) {
    /* gpr[A] <= csr[B]; A=gprIndex(odrediste), B=csrIndex(izvor) */
    writeCode(encodeInstruction(0x9, 0x0, gprIndex, csrIndex, 0, 0));
}

void asmCsrwr(int gprIndex, int csrIndex) {
    /* csr[A] <= gpr[B]; A=csrIndex(odrediste), B=gprIndex(izvor) */
    writeCode(encodeInstruction(0x9, 0x4, csrIndex, gprIndex, 0, 0));
}

/* Registruje kljuc (literal ili simbol) u pool sekcije, ako vec nije tu (dedup). */
static void addPoolReference(Section &sec, const std::string &key, bool isSymbol) {
    if (sec.poolIndex.find(key) == sec.poolIndex.end()) {
        sec.poolIndex[key] = sec.pendingPool.size();
        sec.pendingPool.push_back({key, isSymbol});
    }
}

void asmLdImmSym(const std::string &symbol, int destReg) {
    if (ctx.currentSection.empty()) { asmError("ld van sekcije"); return; }
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, symbol, true);
    sec.poolBackpatches.push_back({instrOffset, symbol});
    /* gpr[destReg] <= mem32[pc + D]; pool sadrzi ADRESU simbola (imitira $simbol) */
    writeCode(encodeInstruction(0x9, 0x2, destReg, 15, 0, 0));
}

void asmLdMemSym(const std::string &symbol, int destReg) {
    if (ctx.currentSection.empty()) { asmError("ld van sekcije"); return; }
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, symbol, true);
    sec.poolBackpatches.push_back({instrOffset, symbol});
    /* 1) ucitaj ADRESU simbola u destReg (privremeno) */
    writeCode(encodeInstruction(0x9, 0x2, destReg, 15, 0, 0));
    /* 2) dereferenciraj - ucitaj VREDNOST sa te adrese u isti registar */
    writeCode(encodeInstruction(0x9, 0x2, destReg, destReg, 0, 0));
}

void asmLdMemRegSym(int reg, const std::string &symbol, int destReg) {
    if (ctx.currentSection.empty()) { asmError("ld van sekcije"); return; }
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, symbol, true);
    sec.poolBackpatches.push_back({instrOffset, symbol});
    /* 1) ucitaj vrednost simbola (offset) u destReg preko pool-a */
    writeCode(encodeInstruction(0x9, 0x2, destReg, 15, 0, 0));
    /* 2) gpr[destReg] <= mem32[gpr[reg] + gpr[destReg] + 0] */
    writeCode(encodeInstruction(0x9, 0x2, destReg, reg, destReg, 0));
}

void asmStMemSym(int srcReg, const std::string &symbol) {
    if (ctx.currentSection.empty()) { asmError("st van sekcije"); return; }
    const int SCRATCH = 13; /* konvencija: %r13 privremeno, cuva se/vraca push/pop */
    asmPush(SCRATCH);
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, symbol, true);
    sec.poolBackpatches.push_back({instrOffset, symbol});
    /* ucitaj adresu simbola u scratch */
    writeCode(encodeInstruction(0x9, 0x2, SCRATCH, 15, 0, 0));
    /* mem32[scratch] <= srcReg */
    writeCode(encodeInstruction(0x8, 0x0, SCRATCH, 0, srcReg, 0));
    asmPop(SCRATCH);
}

void asmStMemRegSym(int srcReg, int reg, const std::string &symbol) {
    if (ctx.currentSection.empty()) { asmError("st van sekcije"); return; }
    const int SCRATCH = 13;
    asmPush(SCRATCH);
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, symbol, true);
    sec.poolBackpatches.push_back({instrOffset, symbol});
    /* ucitaj vrednost simbola u scratch */
    writeCode(encodeInstruction(0x9, 0x2, SCRATCH, 15, 0, 0));
    /* mem32[reg + scratch] <= srcReg */
    writeCode(encodeInstruction(0x8, 0x0, reg, SCRATCH, srcReg, 0));
    asmPop(SCRATCH);
}

void asmCall(const std::string &target, bool isSymbol) {
    if (ctx.currentSection.empty()) { asmError("call van sekcije"); return; }
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, target, isSymbol);
    sec.poolBackpatches.push_back({instrOffset, target});
    /* push pc; pc <= mem32[pc + D] */
    writeCode(encodeInstruction(0x2, 0x1, 15, 0, 0, 0));
}

void asmJmp(const std::string &target, bool isSymbol) {
    if (ctx.currentSection.empty()) { asmError("jmp van sekcije"); return; }
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, target, isSymbol);
    sec.poolBackpatches.push_back({instrOffset, target});
    /* pc <= mem32[pc + D] */
    writeCode(encodeInstruction(0x3, 0x8, 15, 0, 0, 0));
}

static void asmBranch(uint8_t mod, int reg1, int reg2, const std::string &target, bool isSymbol) {
    if (ctx.currentSection.empty()) { asmError("uslovni skok van sekcije"); return; }
    Section &sec = currentSectionRef();
    uint32_t instrOffset = sec.locationCounter;
    addPoolReference(sec, target, isSymbol);
    sec.poolBackpatches.push_back({instrOffset, target});
    /* if (gpr[reg1] cmp gpr[reg2]) pc <= mem32[pc + D] */
    writeCode(encodeInstruction(0x3, mod, 15, reg1, reg2, 0));
}

void asmBeq(int reg1, int reg2, const std::string &target, bool isSymbol) {
    asmBranch(0x9, reg1, reg2, target, isSymbol);
}

void asmBne(int reg1, int reg2, const std::string &target, bool isSymbol) {
    asmBranch(0xA, reg1, reg2, target, isSymbol);
}

void asmBgt(int reg1, int reg2, const std::string &target, bool isSymbol) {
    asmBranch(0xB, reg1, reg2, target, isSymbol);
}

void asmLdReg(int srcReg, int destReg) {
    /* gpr[A] <= gpr[B] + 0; MOD=0001, B=srcReg, D=0 -> cista kopija registra */
    writeCode(encodeInstruction(0x9, 0x1, destReg, srcReg, 0, 0));
}

void asmLd(OperandInfo opd, int destReg) {
    switch (opd.kind) {
        case OPD_IMM_LIT: {
            int32_t lit = (int32_t) opd.lit;
            if (lit >= -2048 && lit <= 2047) {
                /* staje u D polje (12 bita, oznaceno) - direktan upis, kao do sad */
                writeCode(encodeInstruction(0x9, 0x1, destReg, 0, 0, opd.lit));
            } else {
                /* ne staje u D polje - ubaci u literal pool kao "sirovu" vrednost
                (ista tehnika kao kod call/jmp sa direktnom adresom, isSymbol=false) */
                if (ctx.currentSection.empty()) { asmError("ld van sekcije"); break; }
                Section &sec = currentSectionRef();
                uint32_t instrOffset = sec.locationCounter;
                std::string key = std::to_string(opd.lit);
                addPoolReference(sec, key, false);
                sec.poolBackpatches.push_back({instrOffset, key});
                /* gpr[A] <= mem32[pc + D]; pool ovde sadrzi VREDNOST direktno (nije
                adresa kao kod simbola, pa nije potrebna druga instrukcija za dereferenciranje) */
                writeCode(encodeInstruction(0x9, 0x2, destReg, 15, 0, 0));
            }
            break;
}
        case OPD_MEM_LIT:
            /* gpr[A] <= mem32[gpr[B]+gpr[C]+D]; B=0,C=0,D=literal -> direktna memorijska adresa */
            writeCode(encodeInstruction(0x9, 0x2, destReg, 0, 0, opd.lit));
            break;
        case OPD_MEM_REG:
            writeCode(encodeInstruction(0x9, 0x2, destReg, opd.reg, 0, 0));
            break;
        case OPD_MEM_REG_LIT:
            writeCode(encodeInstruction(0x9, 0x2, destReg, opd.reg, 0, opd.lit));
            break;
    }
}

void asmSt(int srcReg, OperandInfo opd) {
    switch (opd.kind) {
        case OPD_MEM_LIT:
            /* mem32[gpr[A]+gpr[B]+D] <= gpr[C]; A=0,B=0,D=literal, C=srcReg */
            writeCode(encodeInstruction(0x8, 0x0, 0, 0, srcReg, opd.lit));
            break;
        case OPD_MEM_REG:
            writeCode(encodeInstruction(0x8, 0x0, opd.reg, 0, srcReg, 0));
            break;
        case OPD_MEM_REG_LIT:
            writeCode(encodeInstruction(0x8, 0x0, opd.reg, 0, srcReg, opd.lit));
            break;
        case OPD_IMM_LIT:
            asmError("st ne podrzava $literal oblik operanda (nema smisla - imm nije adresa)");
            break;
    }
}

static std::string hex8(uint32_t val) {
    char buf[9];
    snprintf(buf, sizeof(buf), "%08x", val);
    return std::string(buf);
}

static std::string relocTypeToString(RelocationType t) {
    switch (t) {
        case RelocationType::ABS32:      return "R_ABS32";
        case RelocationType::PC_REL_DISP: return "R_PC_REL_DISP";
    }
    return "R_UNKNOWN";
}

void asmEnd() {
    /* samo markira - stvarno zaustavljanje parsiranja radi YYACCEPT u parser.y */
}

/* Dopisuje pool na kraj sekcije (jednom, ovde) i popravlja D polje u vec
   upisanim instrukcijama koje su na taj pool referencirale preko poolBackpatches. */
static void flushLiteralPool(Section &sec) {
    if (sec.pendingPool.empty()) return;

    uint32_t poolBase = (uint32_t)sec.code.size();

    for (auto &entry : sec.pendingPool) {
        uint32_t entryOffset = (uint32_t)sec.code.size();
        if (entry.isSymbol) {
            /* placeholder - pravu vrednost ce upisati linker preko relokacije */
            sec.code.push_back(0); sec.code.push_back(0);
            sec.code.push_back(0); sec.code.push_back(0);
            sec.relocations.push_back({entryOffset, entry.key, RelocationType::ABS32, 0});
        } else {
            uint32_t val = parseLiteral(entry.key);
            sec.code.push_back(val & 0xFF);
            sec.code.push_back((val >> 8) & 0xFF);
            sec.code.push_back((val >> 16) & 0xFF);
            sec.code.push_back((val >> 24) & 0xFF);
        }
    }
    sec.locationCounter = (uint32_t)sec.code.size();

    for (auto &bp : sec.poolBackpatches) {
        uint32_t instrOffset = bp.first;
        const std::string &key = bp.second;
        size_t idx = sec.poolIndex[key];
        uint32_t entryOffset = poolBase + (uint32_t)(idx * 4);

        int32_t disp = (int32_t)entryOffset - (int32_t)(instrOffset + 4);
        if (disp < -2048 || disp > 2047) {
            asmError("PC-relativni pomeraj do literal pool-a ne staje u 12 bita za simbol '" + key + "'");
            continue;
        }
        uint32_t d = (uint32_t)disp & 0xFFF;
        uint8_t regCNibble = sec.code[instrOffset + 2] & 0xF0; /* cuvamo RegC, menjamo samo D */
        sec.code[instrOffset + 2] = regCNibble | ((d >> 8) & 0xF);
        sec.code[instrOffset + 3] = d & 0xFF;
    }
}

void asmFinish() {
    for (auto &sym : ctx.symtab.tabela) {
        if (sym.flag == SymbolFlag::EXTERN) continue;
        if (!sym.defined) {
            asmError("simbol '" + sym.name + "' nije nikad definisan (i nije extern)");
        }
    }

    for (auto &secName : ctx.sectionOrder) {
        flushLiteralPool(ctx.sections[secName]);
    }

    std::ofstream out(ctx.outputFile);
    if (!out.is_open()) {
        asmError("ne mogu da otvorim izlaznu datoteku '" + ctx.outputFile + "'");
        return;
    }

    /* ---- #.symtab ---- */
    out << "#.symtab\n";
    out << "Num Value    Size Type  Bind  Ndx  Name\n";
    out << "0:  00000000 0    NOTYP LOC   UND\n";

    int num = 1;
    /* prvo simboli sekcija (jedan po svakoj sekciji, u redosledu kreiranja) */
    for (auto &secName : ctx.sectionOrder) {
        Section &sec = ctx.sections[secName];
        out << num << ":  00000000 0    SCTN  LOC   " << (sec.numSec + 1)
            << "    " << secName << "\n";
        num++;
    }
    /* onda korisnicki definisani simboli (labele), redosledom kako su nastali */
    for (auto &sym : ctx.symtab.tabela) {
        std::string bind = (sym.flag == SymbolFlag::LOCAL) ? "LOC" : "GLOB";
        std::string ndx  = sym.defined ? std::to_string(sym.numSec + 1) : "UND";
        std::string value = sym.defined ? hex8(sym.loc) : hex8(0);
        out << num << ":  " << value << " 0    NOTYP " << bind << "   " << ndx
            << "  " << sym.name << "\n";
        num++;
    }
    out << "\n";

    /* ---- sadrzaj sekcija (hex dump), redosledom kreiranja ---- */
    for (auto &secName : ctx.sectionOrder) {
        Section &sec = ctx.sections[secName];
        out << "#." << secName << "\n";
        for (size_t i = 0; i < sec.code.size(); i++) {
            char buf[3];
            snprintf(buf, sizeof(buf), "%02x", sec.code[i]);
            out << buf;
            if (i + 1 < sec.code.size()) {
                out << ((i + 1) % 8 == 0 ? "\n" : " ");
            }
        }
        out << "\n\n";
    }

    /* ---- relokacije po sekcijama (samo ako sekcija ima bar jednu) ---- */
    for (auto &secName : ctx.sectionOrder) {
        Section &sec = ctx.sections[secName];
        if (sec.relocations.empty()) continue;
        out << "#.rela." << secName << "\n";
        out << "Offset   Type           Symbol   Addend\n";
        for (auto &rel : sec.relocations) {
            out << hex8(rel.offset) << " " << relocTypeToString(rel.type)
                << " " << rel.symbol << " " << rel.addend << "\n";
        }
        out << "\n";
    }

    out.close();
}

void asmError(const std::string &message) {
    fprintf(stderr, "GRESKA: %s\n", message.c_str());
    exit(1);
}

uint32_t parseLiteral(const std::string &text) {
    return (uint32_t) strtol(text.c_str(), nullptr, 0);
}