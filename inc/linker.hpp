#ifndef _linker_h_
#define _linker_h_

#include <string>
#include <vector>
#include <map>
#include <cstdint>
#include "addons.hpp"   // RelocationEntry, RelocationType - isti tipovi kao u asembleru

/* ============================================================
   STRUKTURE ZA JEDAN UCITAN MODUL (jedan .o fajl, "sirovo" stanje
   pre bilo kakvog spajanja sa drugim modulima)
   ============================================================ */

/* Jedan simbol onako kako je procitan iz #.symtab bloka jednog modula.
   Ovo je JOS UVEK lokalno stanje - value je offset unutar sekcije u OVOM
   modulu, ne konacna adresa. */
struct ModuleSymbol {
    std::string name;
    uint32_t value = 0;       // Value kolona (offset u sekciji, ili 0 ako UND)
    bool isGlobal = false;    // Bind == GLOB (LOC simboli linkera se ne ticu, ali ih ucitavamo radi kompletnosti)
    bool isSection = false;   // Type == SCTN (simbol sekcije - ne treba nam za povezivanje, preskacemo ga u obradi)
    bool defined = false;     // Ndx != UND
    std::string section;      // ime sekcije kojoj pripada (ako je defined), "" ako UND
};

/* Sadrzaj + relokacije jedne sekcije, onako kako su procitani iz
   #.<ime> i #.rela.<ime> blokova jednog modula. Offseti u relocations
   su JOS UVEK lokalni (u okviru ovog modula), ne globalni. */
struct ModuleSection {
    std::string name;
    std::vector<uint8_t> code;
    std::vector<RelocationEntry> relocations;
};

/* Ceo jedan .o fajl ucitan u memoriju. */
struct Module {
    std::string filename;
    std::vector<ModuleSymbol> symbols;          // svi simboli iz #.symtab (osim reda 0 - UND placeholder)
    std::vector<ModuleSection> sections;        // redosled = redosled pojavljivanja #.<ime> blokova u fajlu
};

/* ============================================================
   PARSER
   ============================================================ */

/* Ucitava jedan .o fajl (format identican onom koji generise nas asembler,
   videti asmFinish() u assembler.cpp) i vraca popunjenu Module strukturu.
   U slucaju greske pri citanju/parsiranju, prijavljuje gresku i prekida
   program (isti stil kao asmError). */
Module parseObjectFile(const std::string &filename);


/* ============================================================
   PROVERA RAZRESIVOSTI SIMBOLA (pre agregacije/adresiranja)
   ============================================================ */

/* Prolazi kroz sve module i proverava dva uslova:
   1) da li je neki GLOB simbol definisan u vise od jednog modula
      (visestruka definicija - greska, ispisuje ime simbola)
   2) da li je svaki simbol pomenut u nekoj relokaciji zaista negde
      dostupan - ili lokalno u istom modulu (LOC ili GLOB, defined),
      ili kao GLOB definicija u nekom DRUGOM modulu (nerazresen extern
      - greska, ispisuje ime simbola)
   Ako je sve u redu, ne ispisuje nista i vraca se normalno (void).
   U slucaju greske, ponasa se kao i parser: prijavljuje i prekida program. */
/* Provera 1: da li je neki GLOB simbol definisan u vise od jednog modula.
   Ovo se proverava UVEK, bez obzira na rezim (-hex ili -relocatable). */
void checkMultipleDefinitions(const std::vector<Module> &modules);

/* Provera 2: da li je svaki simbol pomenut u relokaciji negde razresiv
   (lokalno ili GLOB u drugom modulu). Ovo se proverava SAMO za -hex rezim -
   -relocatable dozvoljava da extern simboli ostanu nerazreseni. */
void checkUndefinedSymbols(const std::vector<Module> &modules);


/* ============================================================
   KORAK 1: AGREGACIJA SEKCIJA (merge istoimenih sekcija iz svih modula)
   ============================================================ */

/* Jedna spojena sekcija - sadrzaj i relokacije svih modula koji su
   doprineli sekciji sa ovim imenom, nadovezani jedni na druge onim
   redom kojim su ulazni fajlovi navedeni na komandnoj liniji.
   Offset u relocations je sada relativan u odnosu na POCETAK OVE
   spojene sekcije (jos uvek NIJE konacna apsolutna adresa - to je
   sledeci korak, dodela adresa). */
struct LinkedRelocation {
    uint32_t offset;
    std::string symbol;
    RelocationType type;
    int32_t addend;
    size_t originModule;   
};
struct LinkedSection {
    std::string name;
    std::vector<uint8_t> code;
    std::vector<LinkedRelocation> relocations;
    uint32_t address = 0; 
};


/* Rezultat agregacije: spisak spojenih sekcija, redosled = redosled
   PRVOG pojavljivanja svakog imena sekcije (posmatrano kroz module
   redom kako su navedeni na komandnoj liniji). */
struct LinkedProgram {
    std::vector<LinkedSection> sections;
};
struct MergedSymbol {
    std::string name;
    uint32_t value = 0;
    bool isGlobal = false;
    bool defined = false;
    std::string section;   // ime sekcije (samo ako je defined)
};
void assignAddresses(LinkedProgram &prog, const std::map<std::string, uint32_t> &placements);
/* Spaja sekcije istog imena iz svih 'modules' (tim redom kojim su
   navedeni na komandnoj liniji, sto je i redosled u vektoru 'modules').
   Sporedni efekat: menja 'modules' in-place tako sto svakom DEFINISANOM
   simbolu (mod.symbols[i].value) dodaje bazni ofset (pocetak dela koji
   je taj konkretni modul doprineo u spojenoj sekciji), cime sym.value
   postaje ofset unutar SPOJENE sekcije umesto ofseta unutar sopstvenog,
   pojedinacnog modula. sym.section ostaje isto ime (ime spojene sekcije). */
void checkSectionOverlaps(const LinkedProgram &prog);
void resolveRelocations(std::vector<Module> &modules, LinkedProgram &prog);
void writeHexOutput(const LinkedProgram &prog, const std::string &outputFile);
LinkedProgram mergeModules(std::vector<Module> &modules);
std::vector<MergedSymbol> buildMergedSymbolTable(const std::vector<Module> &modules);
void writeRelocatableOutput(const LinkedProgram &prog, const std::vector<MergedSymbol> &symbols, const std::string &outputFile);

/* ============================================================
   Pomocne funkcije parsera (deklarisane ovde radi testiranja,
   definisane kao 'static' u linker.cpp ako ne zatrebaju spolja)
   ============================================================ */

RelocationType relocTypeFromString(const std::string &s);
// "R_ABS32" -> RelocationType::ABS32, itd. Greska ako je nepoznat tip.

#endif