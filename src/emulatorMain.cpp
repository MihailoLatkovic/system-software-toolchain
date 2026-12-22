#include "emulator.hpp"
#include <iostream>
#include <string>

using namespace std;

int main(int argc, char **argv) {
    if (argc != 2) {
        cerr << "Upotreba: emulator <naziv_ulazne_datoteke>\n";
        return 1;
    }

    string filename = argv[1];

    if (filename.size() < 4 || filename.substr(filename.size() - 4) != ".hex") {
        cerr << "Greska: ulazna datoteka mora imati .hex ekstenziju\n";
        return 1;
    }

    Emulator e(filename);
    e.emulate();

    return 0;
}