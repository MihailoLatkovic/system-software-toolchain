#ifndef _addons_h_
#define _addons_h_

#include<vector>
#include<string>
#include<map>
#include<cstdint>
#include<utility>

using namespace std;

enum class SymbolFlag {
    LOCAL,
    GLOBAL,
    EXTERN
};

enum class RelocationType {
    ABS32,      // apsolutna 32-bitna vrednost (npr. za .word)
    PC_REL_DISP // vrednost upisana u disp polje instrukcije (12 bita), obično adresa u literal poolu
};

struct RelocationEntry {
    uint32_t offset;     // offset unutar sekcije gde treba upisati vrednost
    string symbol;       // ime simbola na koji se odnosi
    RelocationType type;
    int32_t addend = 0;  // ako ti zatreba pomeraj uz simbol
};

enum OperandKind {
    OPD_IMM_LIT,      // $literal
    OPD_MEM_LIT,      // literal (memorijska adresa)
    OPD_MEM_REG,      // [%reg]
    OPD_MEM_REG_LIT   // [%reg + literal]
};

struct OperandInfo {
    OperandKind kind;
    int reg;      // koristi se za OPD_MEM_REG i OPD_MEM_REG_LIT
    int32_t lit;  // koristi se za OPD_IMM_LIT, OPD_MEM_LIT, OPD_MEM_REG_LIT
};

struct SymDef {
    string name;      // ime simbola
    uint32_t loc;          // offset u sekciji
    SymbolFlag flag;       // LOCAL/GLOBAL/EXTERN
    string section;   // ime sekcije
    int numSec;
    bool defined = false;
};

struct SymTab {
    vector<SymDef> tabela;
    string file;
};

struct LiteralPoolEntry {
    string key;      // literal tekst (npr. "20") ili ime simbola
    bool isSymbol;   // true = treba relokacija (simbol), false = obicna literal vrednost
};

struct Section {
    string name;
    int numSec;
    vector<uint8_t> code;                 // akumulirani bajtovi (instrukcije + .word/.skip/.ascii)
    uint32_t locationCounter = 0;         // = code.size(), lakše ako ga eksplicitno vodiš
    vector<RelocationEntry> relocations;  // relokacije unutar ove sekcije

    vector<LiteralPoolEntry> pendingPool;         // pool zapisi, redosled dodavanja
    map<string, size_t> poolIndex;                // key -> indeks u pendingPool (za dedup)
    vector<pair<uint32_t,string>> poolBackpatches; // {offset instrukcije, kljuc u poolu} za popravku D polja
};

struct AssemblerContext {
    map<string, Section> sections;   // ime sekcije -> njeno stanje; map ti omogucava lako "resume" po imenu
    vector<string> sectionOrder;     // redosled PRVOG pojavljivanja sekcija (map ne cuva redosled!)
    string currentSection;           // ime trenutno aktivne sekcije (prazno ako nijedna nije otvorena)
    SymTab symtab;
    string sourceFile;
    string outputFile;
};

struct HeaderInfo{
  unsigned int hdrSize;
  unsigned int shtStart;
  unsigned short shtNumEntries;
  unsigned int zero;
};

struct SectionDef {
    uint32_t nameOffset;
    uint32_t start;
    uint32_t size;
    uint32_t zero;
};

struct SectionVec{
  string name;
  SectionDef data;
};

#endif