#include "linker.hpp"
#include "linkerArgs.hpp"
#include <iostream>
#include <cstdio>

using namespace std;

int main(int argc, char **argv) {

    /* ---- 1. Parsiranje i validacija argumenata komandne linije ---- */

    int outIdx = checkOut(argc, argv);
    int mode = checkHexOrRelocatable(argc, argv);   // 0 = -hex, 1 = -relocatable, -1 = greska

    vector<string> inputFiles;
    int numInputs = collectInputFiles(argc, argv, inputFiles);

    vector<string> placeArgs;
    collectPlaceArgs(argc, argv, placeArgs);   // opciono, ne moze biti negativno

    if (outIdx < 0 || mode < 0 || numInputs <= 0) {
        cerr << "Neispravni argumenti komandne linije.\n";
        cerr << "Upotreba: linker [-hex | -relocatable] -o <izlaz> "
                "[-place=<sekcija>@<adresa> ...] <ulaz1.o> [<ulaz2.o> ...]\n";
        return 1;
    }
    string outputFile = argv[outIdx];

    /* ---- 2. Parsiranje -place opcija u (ime_sekcije -> adresa) mapu ---- */

    map<string, uint32_t> placements;
    for (auto &p : placeArgs) {
        string name;
        uint32_t addr;
        if (extractPlace(p, name, addr) < 0) {
            cerr << "Neispravan -place argument: '" << p << "'\n";
            return 1;
        }
        if (placements.count(name)) {
            cerr << "Sekcija '" << name << "' navedena vise puta u -place opcijama.\n";
            return 1;
        }
        placements[name] = addr;
    }

    /* ---- 3. Ucitavanje svih ulaznih .o datoteka ---- */

    vector<Module> modules;
    for (auto &f : inputFiles) {
        modules.push_back(parseObjectFile(f));   // parseObjectFile sam prijavljuje gresku i izlazi ako fajl ne valja
    }

    /* ---- 4. Provera razresivosti simbola ----
       Visestruke definicije proveravamo UVEK (za oba rezima).
       Nerazresene simbole proveravamo SAMO za -hex - -relocatable
       dozvoljava da extern simboli ostanu nerazreseni za sledeci prolaz. */

    checkMultipleDefinitions(modules);
    if (mode == 0) checkUndefinedSymbols(modules);

    /* ---- 5. Agregacija sekcija (spajanje istoimenih sekcija iz svih modula) ---- */

    LinkedProgram prog = mergeModules(modules);

    /* ---- 6. Grananje po rezimu ---- */

    if (mode == 0) {
        /* -hex: potrebne su stvarne adrese i razresene relokacije */
        assignAddresses(prog, placements);
        checkSectionOverlaps(prog);
        resolveRelocations(modules, prog);

        writeHexOutput(prog, outputFile);
        cout << "Zapisan -hex izlaz u '" << outputFile << "'\n";
    } else {
        /* -relocatable: NE dodeljujemo adrese, NE razresavamo relokacije -
           sve ostaje "otvoreno" za sledeci prolaz kroz linker */
        std::vector<MergedSymbol> mergedSymbols = buildMergedSymbolTable(modules);
        writeRelocatableOutput(prog, mergedSymbols, outputFile);
        cout << "Zapisan -relocatable izlaz u '" << outputFile << "'\n";
    }

    return 0;
}