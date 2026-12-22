#include "linkerArgs.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static bool startsWith(const std::string &s, const std::string &prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

int isIn(char **args, const std::string &argument, int num) {
    int found = -1;
    for (int i = 0; i < num; i++) {
        if (argument == args[i]) {
            if (found != -1) return -1;   // vec je jednom nadjeno - ponovljena opcija je greska
            found = i;
        }
    }
    return found;
}

int checkOut(int argc, char **argv) {
    int idx = isIn(argv, "-o", argc);
    if (idx < 0 || idx == argc - 1) return -1;   // nema opciju, ili nema parametar posle nje
    return idx + 1;
}

int checkHexOrRelocatable(int argc, char **argv) {
    int hexIdx = isIn(argv, "-hex", argc);
    int relIdx = isIn(argv, "-relocatable", argc);
    if (hexIdx >= 0 && relIdx >= 0) return -1;   // obe navedene - greska
    if (hexIdx >= 0) return 0;
    if (relIdx >= 0) return 1;
    return -1;                                   // nijedna navedena - greska
}

int collectInputFiles(int argc, char **argv, std::vector<std::string> &files) {
    files.clear();
    /* Prepoznajemo ulazne datoteke po ".o" ekstenziji. Jedini problem: kod
       -relocatable, izlazna datoteka (posle "-o") moze i sama da se zove
       *.o - zato eksplicitno preskacemo bas tu poziciju (indeks odmah posle
       "-o" opcije), da je slucajno ne uhvatimo kao ulaznu datoteku. */
    int outIdx = checkOut(argc, argv);   // -1 ako "-o" uopste nije prisutno
    for (int i = 1; i < argc; i++) {
        if (i == outIdx) continue;
        std::string cur = argv[i];
        if (cur.size() >= 2 && cur.substr(cur.size() - 2) == ".o") files.push_back(cur);
    }
    if (files.empty()) return -1;
    return (int)files.size();
}

int collectPlaceArgs(int argc, char **argv, std::vector<std::string> &placeArgsOut) {
    placeArgsOut.clear();
    for (int i = 1; i < argc; i++) {
        std::string cur = argv[i];
        if (startsWith(cur, "-place=")) placeArgsOut.push_back(cur);
    }
    return (int)placeArgsOut.size();
}

int extractPlace(const std::string &placeArg, std::string &name, uint32_t &addr) {
    std::string sub = placeArg.substr(std::string("-place=").size());
    size_t at = sub.find('@');
    if (at == std::string::npos) return -1;

    name = sub.substr(0, at);
    std::string hexPart = sub.substr(at + 1);
    if (name.empty() || hexPart.empty()) return -1;

    /* dozvoljavamo i sa i bez "0x" prefiksa - strtoul sa bazom 16 i sam
       preskace "0x" ako postoji, tako da ovde ne moramo posebno da ga skidamo */
    char *end = nullptr;
    unsigned long val = strtoul(hexPart.c_str(), &end, 16);
    if (end == hexPart.c_str() || *end != '\0') return -1;   // nista ili nevalidan ostatak

    addr = (uint32_t) val;
    return 0;
}