#ifndef _linker_args_h_
#define _linker_args_h_

#include <string>
#include <vector>
#include <cstdint>

/* ============================================================
   Parsiranje argumenata komandne linije za nas linker:

   linker [opcije] <naziv_ulazne_datoteke>...

   -o <naziv_izlazne_datoteke>          (obavezno)
   -place=<ime_sekcije>@<adresa>        (opciono, moze vise puta)
   -hex                                 (tacno jedna od -hex/-relocatable
   -relocatable                          mora biti navedena)

   Sve funkcije rade nad "sirovim" argv/argc i vracaju indeks ili -1
   ako opcija nije nadjena / nije validna. Stil namerno prati organizaciju
   iz linkerArgs.hpp/cpp koju je moj drug napravio za svoj (binarni) format -
   ista podela odgovornosti, drugaciji detalji provere jer je nas format
   tekstualni i imamo -relocatable koje on nema.
   ============================================================ */

/* Trazi argument 'argument' medju prvih 'num' elemenata niza args.
   Vraca njegov indeks, ili -1 ako se uopste ne pojavljuje ili se
   pojavljuje vise od jednom (opcija ponovljena vise puta - greska). */
int isIn(char **args, const std::string &argument, int num);

/* Proverava "-o <fajl>" opciju. Vraca indeks parametra (imena izlazne
   datoteke) u argv, ili -1 ako opcija nije prisutna ili nema parametar. */
int checkOut(int argc, char **argv);

/* Proverava da li je navedena TACNO JEDNA od "-hex" / "-relocatable".
   Vraca 0 = "-hex", 1 = "-relocatable", -1 = greska (nijedna ili obe). */
int checkHexOrRelocatable(int argc, char **argv);

/* Skuplja sve argumente koji NE pocinju sa '-' (dakle nazive ulaznih .o
   datoteka). Vraca broj pronadjenih datoteka i, preko 'files', njihova imena
   ovim redom kako su navedena na komandnoj liniji (redosled je bitan zbog
   redosleda agregacije sekcija!). Vraca -1 ako nije nadjena nijedna. */
int collectInputFiles(int argc, char **argv, std::vector<std::string> &files);

/* Skuplja sve "-place=..." argumente (moze ih biti vise). Vraca broj
   pronadjenih i, preko 'placeArgsOut', tacne stringove "-place=ime@adresa"
   ovim redom kako su navedeni (redosled ovde nije bitan za semantiku, ali
   ga cuvamo radi doslednosti). */
int collectPlaceArgs(int argc, char **argv, std::vector<std::string> &placeArgsOut);

/* Rastavlja jedan "-place=<ime>@<adresa>" string na ime sekcije i adresu
   (hex broj, sa ili bez "0x" prefiksa). Vraca 0 = uspeh, -1 = neispravan
   format (nedostaje '@', adresa nije validan hex broj i slicno). */
int extractPlace(const std::string &placeArg, std::string &name, uint32_t &addr);

#endif