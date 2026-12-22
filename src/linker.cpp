#include "linker.hpp"
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <algorithm>

static void linkerError(const std::string &msg) {
    fprintf(stderr, "GRESKA (linker): %s\n", msg.c_str());
    exit(1);
}

static bool startsWith(const std::string &s, const std::string &prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

RelocationType relocTypeFromString(const std::string &s) {
    if (s == "R_ABS32")      return RelocationType::ABS32;
    if (s == "R_PC_REL_DISP") return RelocationType::PC_REL_DISP;
    linkerError("nepoznat tip relokacije '" + s + "'");
    return RelocationType::ABS32; // nedostizno, samo da se ugasi upozorenje kompajlera
}
static std::string relocTypeToString(RelocationType t) {
    switch (t) {
        case RelocationType::ABS32: return "R_ABS32";
        case RelocationType::PC_REL_DISP: return "R_PC_REL_DISP";
    }
    return "R_ABS32"; // nedostizno
}
Module parseObjectFile(const std::string &filename) {
    std::ifstream in(filename);
    if (!in.is_open()) {
        linkerError("ne mogu da otvorim ulaznu datoteku '" + filename + "'");
    }

    std::vector<std::string> lines;
    std::string rawLine;
    while (std::getline(in, rawLine)) lines.push_back(rawLine);

    Module mod;
    mod.filename = filename;

    size_t i = 0;
    while (i < lines.size()) {
        const std::string &l = lines[i];

        if (l == "#.symtab") {
            i++;                         // idi na header red
            if (i < lines.size()) i++;   // preskoci "Num Value Size Type Bind Ndx Name"

            while (i < lines.size() && !lines[i].empty() && !startsWith(lines[i], "#.")) {
                std::stringstream ss(lines[i]);
                std::vector<std::string> tok;
                std::string t;
                while (ss >> t) tok.push_back(t);

                // tok[0] = "N:" - redni broj simbola, ne koristi nam se
                // 7 tokena = ima ime (normalan slucaj)
                // 6 tokena = red 0, UND placeholder bez imena - preskacemo
                if (tok.size() == 7) {
                    ModuleSymbol sym;
                    sym.value = (uint32_t) strtoul(tok[1].c_str(), nullptr, 16);
                    // tok[2] = Size - trenutno se ne koristi
                    sym.isSection = (tok[3] == "SCTN");
                    sym.isGlobal  = (tok[4] == "GLOB");
                    if (tok[5] == "UND") {
                        sym.defined = false;
                        sym.section = "";
                    } else {
                        sym.defined = true;
                        // PRIVREMENO: ovde cuvamo broj sekcije (Ndx) kao string;
                        // rezolvise se u stvarno ime nakon sto ucitamo sve sekcije
                        // (petlja ispod kraja ove funkcije)
                        sym.section = tok[5];
                    }
                    sym.name = tok[6];
                    mod.symbols.push_back(sym);
                }
                i++;
            }
        }
        else if (startsWith(l, "#.rela.")) {
            std::string secName = l.substr(std::string("#.rela.").size());
            i++;                         // idi na header red
            if (i < lines.size()) i++;   // preskoci "Offset Type Symbol Addend"

            ModuleSection *target = nullptr;
            for (auto &s : mod.sections) {
                if (s.name == secName) { target = &s; break; }
            }
            if (!target) {
                linkerError("relokacije za nepoznatu sekciju '" + secName + "' u fajlu '" + filename + "'");
            }

            while (i < lines.size() && !lines[i].empty() && !startsWith(lines[i], "#.")) {
                std::stringstream ss(lines[i]);
                std::string offStr, typeStr, symName, addendStr;
                ss >> offStr >> typeStr >> symName >> addendStr;

                RelocationEntry rel;
                rel.offset = (uint32_t) strtoul(offStr.c_str(), nullptr, 16);
                rel.type   = relocTypeFromString(typeStr);
                rel.symbol = symName;
                rel.addend = (int32_t) strtol(addendStr.c_str(), nullptr, 10);
                target->relocations.push_back(rel);
                i++;
            }
        }
        else if (startsWith(l, "#.")) {
            // obican sadrzaj sekcije: "#.<ime>" pa hex bajtovi do praznog reda
            std::string secName = l.substr(2);
            ModuleSection sec;
            sec.name = secName;
            i++;

            while (i < lines.size() && !lines[i].empty() && !startsWith(lines[i], "#.")) {
                std::stringstream ss(lines[i]);
                std::string byteStr;
                while (ss >> byteStr) {
                    sec.code.push_back((uint8_t) strtoul(byteStr.c_str(), nullptr, 16));
                }
                i++;
            }
            mod.sections.push_back(sec);
        }
        else {
            // prazna linija, ili izvorni asemblerski kod koji asembler dopisuje
            // na kraju fajla (radi citljivosti) - linkeru to ne treba, preskacemo
            i++;
        }
    }

    // Rezolucija Ndx -> ime sekcije za sve definisane, ne-sekcijske simbole.
    // Ndx je 1-baziran i odgovara redosledu SCTN redova u #.symtab, koji je
    // isti kao redosled #.<ime> blokova (numSec se dodeljuje pri asmOpenSection).
    std::vector<std::string> sectionNameByNdx;
    for (auto &sym : mod.symbols) {
        if (sym.isSection) sectionNameByNdx.push_back(sym.name);
    }
    for (auto &sym : mod.symbols) {
        if (sym.defined && !sym.isSection) {
            int ndx = std::atoi(sym.section.c_str());
            if (ndx < 1 || (size_t)ndx > sectionNameByNdx.size()) {
                linkerError("nevalidan Ndx='" + sym.section + "' za simbol '" + sym.name + "' u fajlu '" + filename + "'");
            }
            sym.section = sectionNameByNdx[ndx - 1];
        }
    }

    return mod;
}

/* Pronalazi definiciju simbola 'name' unutar SAMOG modula 'mod' (bilo LOC
   bilo GLOB, bitno je samo da je defined==true). Vraca nullptr ako ne postoji. */
static const ModuleSymbol* findLocalDefinition(const Module &mod, const std::string &name) {
    for (auto &s : mod.symbols) {
        if (!s.isSection && s.defined && s.name == name) return &s;
    }
    return nullptr;
}

/* Pronalazi indeks modula (razlicitog od 'skipIdx') koji sadrzi GLOB
   definiciju simbola 'name'. Vraca -1 ako takav modul ne postoji. */
static int findGlobalDefinitionElsewhere(const std::vector<Module> &modules, size_t skipIdx, const std::string &name) {
    for (size_t i = 0; i < modules.size(); i++) {
        if (i == skipIdx) continue;
        for (auto &s : modules[i].symbols) {
            if (!s.isSection && s.defined && s.isGlobal && s.name == name) return (int)i;
        }
    }
    return -1;
}

void checkMultipleDefinitions(const std::vector<Module> &modules) {
    for (size_t i = 0; i < modules.size(); i++) {
        for (auto &sym : modules[i].symbols) {
            if (sym.isSection || !sym.defined || !sym.isGlobal) continue;
            int otherIdx = findGlobalDefinitionElsewhere(modules, i, sym.name);
            if (otherIdx > (int)i) {
                linkerError("visestruka definicija simbola '" + sym.name + "' (u '" +
                            modules[i].filename + "' i '" + modules[otherIdx].filename + "')");
            }
        }
    }
}

void checkUndefinedSymbols(const std::vector<Module> &modules) {
    for (size_t i = 0; i < modules.size(); i++) {
        for (auto &sec : modules[i].sections) {
            for (auto &rel : sec.relocations) {
                if (findLocalDefinition(modules[i], rel.symbol) != nullptr) continue;
                if (findGlobalDefinitionElsewhere(modules, i, rel.symbol) >= 0) continue;
                linkerError("nerazresen simbol '" + rel.symbol + "' (referenciran iz '" +
                            modules[i].filename + "', sekcija '" + sec.name + "')");
            }
        }
    }
}

LinkedProgram mergeModules(std::vector<Module> &modules) {
    LinkedProgram prog;
    std::map<std::string, size_t> sectionIndexByName;   // ime sekcije -> indeks u prog.sections

    for (size_t m = 0; m < modules.size(); m++) {
        Module &mod = modules[m];

        for (auto &sec : mod.sections) {
            /* pronadji (ili prvi put napravi) spojenu sekciju istog imena */
            size_t idx;
            auto it = sectionIndexByName.find(sec.name);
            if (it == sectionIndexByName.end()) {
                LinkedSection ls;
                ls.name = sec.name;
                prog.sections.push_back(ls);
                idx = prog.sections.size() - 1;
                sectionIndexByName[sec.name] = idx;
            } else {
                idx = it->second;
            }
            LinkedSection &ls = prog.sections[idx];

            /* bazni ofset = koliko je spojena sekcija bila duga PRE nego
               sto smo u nju dodali sadrzaj iz OVOG modula */
            uint32_t baseOffset = (uint32_t) ls.code.size();

            /* nadoveži sadrzaj */
            ls.code.insert(ls.code.end(), sec.code.begin(), sec.code.end());

            /* prebaci relokacije ove sekcije, pomerene za baseOffset */
            for (auto &rel : sec.relocations) {
                LinkedRelocation r;
                r.offset = rel.offset + baseOffset;
                r.symbol = rel.symbol;
                r.type = rel.type;
                r.addend = rel.addend;
                r.originModule = m;              // <-- OVO JE NOVO
                ls.relocations.push_back(r);
            }

            /* svi simboli OVOG modula definisani u OVOJ sekciji dobijaju
               dodatak baseOffset - njihov offset sada vazi u okviru
               SPOJENE sekcije, a ne vise samo u okviru sopstvenog modula */
            for (auto &sym : mod.symbols) {
                if (!sym.isSection && sym.defined && sym.section == sec.name) {
                    sym.value += baseOffset;
                }
            }
        }
    }

    return prog;
}
std::vector<MergedSymbol> buildMergedSymbolTable(const std::vector<Module> &modules) {
    std::vector<MergedSymbol> result;
    std::map<std::string, size_t> indexOfGlobal;   // ime -> pozicija u 'result', samo za GLOB imena

    for (auto &mod : modules) {
        for (auto &sym : mod.symbols) {
            if (sym.isSection) continue;   // simboli sekcija ovde ne idu, pravimo ih posebno kasnije

            if (sym.isGlobal) {
                auto it = indexOfGlobal.find(sym.name);
                if (it == indexOfGlobal.end()) {
                    /* prvi put vidimo ovo GLOB ime - dodaj ga */
                    MergedSymbol ms;
                    ms.name = sym.name;
                    ms.isGlobal = true;
                    ms.defined = sym.defined;
                    ms.value = sym.value;
                    ms.section = sym.section;
                    indexOfGlobal[sym.name] = result.size();
                    result.push_back(ms);
                } else if (sym.defined) {
                    /* vec postoji red za ovo ime (verovatno kao UND iz nekog
                       drugog modula) - ako je OVAJ definisan, "nadogradi" red */
                    result[it->second].defined = true;
                    result[it->second].value = sym.value;
                    result[it->second].section = sym.section;
                }
                /* ako vec postoji red I ovaj simbol NIJE definisan, ne radimo nista - ne zelimo da UND pregazi vec pronadjenu definiciju */
            } else if (sym.defined) {
                /* LOC simbol - ne radimo dedup (svaki fajl ima svoj privatni opseg imena) */
                MergedSymbol ms;
                ms.name = sym.name;
                ms.isGlobal = false;
                ms.defined = true;
                ms.value = sym.value;
                ms.section = sym.section;
                result.push_back(ms);
            }
        }
    }

    return result;
}
void writeRelocatableOutput(const LinkedProgram &prog, const std::vector<MergedSymbol> &symbols, const std::string &outputFile) {
    std::ofstream out(outputFile);
    if (!out.is_open()) {
        linkerError("ne mogu da otvorim izlaznu datoteku '" + outputFile + "'");
    }

    /* Ndx (redni broj, 1-bazirano) za svaku sekciju, po redosledu u prog.sections */
    std::map<std::string, int> ndxOfSection;
    for (size_t i = 0; i < prog.sections.size(); i++) {
        ndxOfSection[prog.sections[i].name] = (int)(i + 1);
    }

    out << "#.symtab\n";
    out << "Num Value    Size Type  Bind  Ndx  Name\n";
    out << "0:  00000000 0    NOTYP LOC   UND\n";

    for (size_t i = 0; i < prog.sections.size(); i++) {
        out << (i + 1) << ":  00000000 0    SCTN  LOC   " << (i + 1) << "    " << prog.sections[i].name << "\n";
    }

    int rowNum = (int)prog.sections.size() + 1;
    for (auto &sym : symbols) {
        out << rowNum << ":  "
            << std::hex << std::setfill('0') << std::setw(8) << sym.value << std::dec
            << " 0    NOTYP " << (sym.isGlobal ? "GLOB " : "LOC  ") << "  ";

        if (!sym.defined) {
            out << "UND";
        } else {
            out << ndxOfSection[sym.section];
        }

        out << "  " << sym.name << "\n";
        rowNum++;
    }
    for (auto &sec : prog.sections) {
        out << "#." << sec.name << "\n";

        size_t i = 0;
        while (i < sec.code.size()) {
            size_t rowLen = std::min((size_t)8, sec.code.size() - i);
            for (size_t j = 0; j < rowLen; j++) {
                if (j > 0) out << " ";
                out << std::hex << std::setfill('0') << std::setw(2) << (unsigned int) sec.code[i + j];
            }
            out << "\n";
            i += rowLen;
        }
        out << std::dec;   // vrati stream u decimalni mod, za svaki slucaj pre sledece sekcije
    }
    for (auto &sec : prog.sections) {
        if (sec.relocations.empty()) continue;   // ne pisi prazan #.rela. blok ako nema relokacija

        out << "#.rela." << sec.name << "\n";
        out << "Offset   Type           Symbol   Addend\n";

        for (auto &rel : sec.relocations) {
            out << std::hex << std::setfill('0') << std::setw(8) << rel.offset << std::dec
                << " " << relocTypeToString(rel.type)
                << " " << rel.symbol
                << " " << rel.addend << "\n";
        }
    }
    out.close();
}
void assignAddresses(LinkedProgram &prog, const std::map<std::string, uint32_t> &placements) {
    uint32_t nextFreeAddress = 0;

    /* 1) prvo sekcije koje su eksplicitno "place"-ovane preko -place opcija */
    for (auto &sec : prog.sections) {
        auto it = placements.find(sec.name);
        if (it != placements.end()) {
            sec.address = it->second;
            uint32_t end = sec.address + (uint32_t) sec.code.size();
            if (end > nextFreeAddress) nextFreeAddress = end;
        }
    }

    /* 2) zatim ostale sekcije, redom kako se pojavljuju, odmah jedna iza druge,
          pocevsi iza kraja sekcije smestene na najvisu adresu */
    for (auto &sec : prog.sections) {
        if (placements.count(sec.name)) continue;   // vec smestena u koraku 1
        sec.address = nextFreeAddress;
        nextFreeAddress += (uint32_t) sec.code.size();
    }
}
void checkSectionOverlaps(const LinkedProgram &prog) {
    for (size_t i = 0; i < prog.sections.size(); i++) {
        for (size_t j = i + 1; j < prog.sections.size(); j++) {
            const LinkedSection &a = prog.sections[i];
            const LinkedSection &b = prog.sections[j];

            uint32_t aStart = a.address;
            uint32_t aEnd   = a.address + (uint32_t) a.code.size();
            uint32_t bStart = b.address;
            uint32_t bEnd   = b.address + (uint32_t) b.code.size();

            if (aStart < bEnd && bStart < aEnd) {
                linkerError("preklapanje sekcija '" + a.name + "' i '" + b.name + "'");
            }
        }
    }
}
static uint32_t findSectionAddress(const LinkedProgram &prog, const std::string &name) {
    for (auto &sec : prog.sections) {
        if (sec.name == name) return sec.address;
    }
    linkerError("interna greska - sekcija '" + name + "' ne postoji u spojenom programu");
    return 0;
}
static uint32_t computeSymbolAddress(const ModuleSymbol &sym, const LinkedProgram &prog) {
    return findSectionAddress(prog, sym.section) + sym.value;
}
static uint32_t resolveSymbolAddress(const std::vector<Module> &modules, size_t originModule, const std::string &name, const LinkedProgram &prog) {
    for (auto &s : modules[originModule].symbols) {
        if (!s.isSection && s.defined && s.name == name) {
            return computeSymbolAddress(s, prog);
        }
    }
    for (size_t i = 0; i < modules.size(); i++) {
        if (i == originModule) continue;
        for (auto &s : modules[i].symbols) {
            if (!s.isSection && s.defined && s.isGlobal && s.name == name) {
                return computeSymbolAddress(s, prog);
            }
        }
    }
    linkerError("interna greska - simbol '" + name + "' nije razresiv (a checkSymbolResolution je trebalo da to uhvati ranije)");
    return 0;
}
void resolveRelocations(std::vector<Module> &modules, LinkedProgram &prog) {
    for (auto &sec : prog.sections) {
        for (auto &rel : sec.relocations) {
            if (rel.type != RelocationType::ABS32) {
                linkerError("relokacija tipa koji jos nije podrzan za simbol '" + rel.symbol + "'");
            }

            uint32_t symAddr = resolveSymbolAddress(modules, rel.originModule, rel.symbol, prog);
            uint32_t finalValue = symAddr + (uint32_t)(int32_t) rel.addend;

            sec.code[rel.offset + 0] = (uint8_t)(finalValue & 0xFF);
            sec.code[rel.offset + 1] = (uint8_t)((finalValue >> 8) & 0xFF);
            sec.code[rel.offset + 2] = (uint8_t)((finalValue >> 16) & 0xFF);
            sec.code[rel.offset + 3] = (uint8_t)((finalValue >> 24) & 0xFF);
        }
    }
}
void writeHexOutput(const LinkedProgram &prog, const std::string &outputFile) {
    std::ofstream out(outputFile);
    if (!out.is_open()) {
        linkerError("ne mogu da otvorim izlaznu datoteku '" + outputFile + "'");
    }

    /* sortiramo sekcije po adresi, samo radi preglednijeg (rastuceg) izlaza */
    std::vector<const LinkedSection*> sorted;
    for (auto &sec : prog.sections) sorted.push_back(&sec);
    std::sort(sorted.begin(), sorted.end(), [](const LinkedSection* a, const LinkedSection* b) {
        return a->address < b->address;
    });

    for (auto *sec : sorted) {
        size_t i = 0;
        while (i < sec->code.size()) {
            uint32_t rowAddress = sec->address + (uint32_t) i;
            size_t rowLen = std::min((size_t)8, sec->code.size() - i);

            out << std::hex << std::setfill('0') << std::setw(8) << rowAddress << ":";
            for (size_t j = 0; j < rowLen; j++) {
                out << " " << std::setw(2) << std::setfill('0') << std::hex << (unsigned int) sec->code[i + j];
            }
            out << "\n";

            i += rowLen;
        }
    }

    out.close();
}