%code requires {
    #include "addons.hpp"
}
%{
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include "assembler.hpp"   // funkcije koje implementiramo u assembler.cpp

int yylex(void);
void yyerror(const char *s);
extern char *yytext;

/* privremena lista simbola dok parsiramo .global/.extern/.section listu */

struct InitItem {
    std::string value;
    bool isSymbol;
};
static std::vector<InitItem> currentInitList;
%}

%union {
    char *str;
    OperandInfo opd;
}

%token <str> REG DIRECTIVE INSTR LABEL LIT SYMBOL
%token DOLLAR PLUS LBRACKET RBRACKET COMMA EOL TOK_EOF INVALID_CHAR
%type <opd> operand

%%

program:
    /* prazno */
  | program line
  ;

line:
    EOL
  | label EOL
  | directive EOL
  | instrukcija EOL
  | label directive EOL
  | label instrukcija EOL
  | TOK_EOF { asmFinish(); return 0; }
  ;

label:
    LABEL {
        std::string name($1); free($1);
        asmDefineLabel(name);
    }
  ;

/* ---- direktive (samo nivo A: .global .extern .section .word .skip .end) ---- */

directive:
    DIRECTIVE {
        std::string dir($1); free($1);
        if (dir == ".end") {
            asmEnd();
            asmFinish();
            YYACCEPT;
        } else {
            asmError("direktiva " + dir + " zahteva parametar");
        }
    }
  | DIRECTIVE inicijalizator_lista {
        std::string dir($1); free($1);
        if (dir == ".global" || dir == ".extern") {
            std::vector<std::string> names;
            for (auto &item : currentInitList) {
                if (item.isSymbol) names.push_back(item.value);
                else asmError(dir + " prihvata samo imena simbola, ne literale");
            }
            if (dir == ".global") asmGlobalList(names);
            else asmExternList(names);
        } else if (dir == ".section") {
            if (currentInitList.size() != 1 || !currentInitList[0].isSymbol)
                asmError(".section prihvata tacno jedno ime sekcije");
            else
                asmOpenSection(currentInitList[0].value);
        } else if (dir == ".skip") {
            if (currentInitList.size() != 1 || currentInitList[0].isSymbol)
                asmError(".skip prihvata tacno jedan literal");
            else
                asmSkip(parseLiteral(currentInitList[0].value));
        } else if (dir == ".word") {
            for (auto &item : currentInitList) {
                if (item.isSymbol) asmWordSymbol(item.value);
                else asmWordLiteral(parseLiteral(item.value));
            }
        } else {
            asmError("nepoznata direktiva sa listom: " + dir);
        }
        currentInitList.clear();
    }
  ;
/* lista simbola razdvojenih zapetama, npr. .global a, b, c */

operand:
    DOLLAR LIT {
        std::string lit($2); free($2);
        $$.kind = OPD_IMM_LIT;
        $$.lit = (int32_t)parseLiteral(lit);
        $$.reg = 0;
    }
  | LIT {
        std::string lit($1); free($1);
        $$.kind = OPD_MEM_LIT;
        $$.lit = (int32_t)parseLiteral(lit);
        $$.reg = 0;
    }
  | LBRACKET REG RBRACKET {
        std::string reg($2); free($2);
        $$.kind = OPD_MEM_REG;
        $$.reg = getRegIndex(reg);
        $$.lit = 0;
    }
  | LBRACKET REG PLUS LIT RBRACKET {
        std::string reg($2); free($2);
        std::string lit($4); free($4);
        $$.kind = OPD_MEM_REG_LIT;
        $$.reg = getRegIndex(reg);
        $$.lit = (int32_t)parseLiteral(lit);
    }
  ;
/* ---- instrukcije: dodajemo u narednom koraku ---- */
inicijalizator_lista:
    LIT {
        currentInitList.clear();
        std::string lit($1); free($1);
        currentInitList.push_back({lit, false});
    }
  | SYMBOL {
        currentInitList.clear();
        std::string sym($1); free($1);
        currentInitList.push_back({sym, true});
    }
  | inicijalizator_lista COMMA LIT {
        std::string lit($3); free($3);
        currentInitList.push_back({lit, false});
    }
  | inicijalizator_lista COMMA SYMBOL {
        std::string sym($3); free($3);
        currentInitList.push_back({sym, true});
    }
  ;
instrukcija:
    INSTR {
        std::string ins($1); free($1);
        if (ins == "halt")asmHalt(); 
        else if (ins == "int")asmInt(); 
        else if (ins == "ret")asmRet(); 
        else if (ins == "iret")asmIret(); 
        else asmError("instrukcija '" + ins + "' jos nije implementirana u gramatici");
        
    }
    | INSTR REG {
        std::string ins($1); free($1);
        std::string reg($2); free($2);
        int r = getRegIndex(reg);
        if (ins == "push")asmPush(r); 
        else if (ins == "pop")asmPop(r); 
        else if (ins == "not")asmNot(r); 
        else asmError("instrukcija '" + ins + "' sa jednim registrom jos nije implementirana u gramatici");
    }
    | INSTR REG COMMA REG {
        std::string ins($1); free($1);
        std::string reg1($2); free($2);
        std::string reg2($4); free($4);
        int srcReg  = getRegIndex(reg1);
        int destReg = getRegIndex(reg2);
        if (ins == "xchg")      asmXchg(srcReg, destReg);
        else if (ins == "add")  asmAdd(srcReg, destReg);
        else if (ins == "sub")  asmSub(srcReg, destReg);
        else if (ins == "mul")  asmMul(srcReg, destReg);
        else if (ins == "div")  asmDiv(srcReg, destReg);
        else if (ins == "and")  asmAnd(srcReg, destReg);
        else if (ins == "or")   asmOr(srcReg, destReg);
        else if (ins == "xor")  asmXor(srcReg, destReg);
        else if (ins == "shl")  asmShl(srcReg, destReg);
        else if (ins == "shr")  asmShr(srcReg, destReg);
        else if (ins == "shr")  asmShr(srcReg, destReg);
        else if (ins == "csrrd") asmCsrrd(srcReg, destReg);
        else if (ins == "csrwr") asmCsrwr(srcReg, destReg);
        else if (ins == "ld")    asmLdReg(srcReg, destReg);
        else asmError("instrukcija '" + ins + "' sa dva registra jos nije implementirana");
    }
    | INSTR operand COMMA REG {
        std::string ins($1); free($1);
        std::string destRegStr($4); free($4);
        int destReg = getRegIndex(destRegStr);
        if (ins == "ld") asmLd($2, destReg);
        else asmError("instrukcija '" + ins + "' (operand, registar) jos nije implementirana");
    }
    | INSTR REG COMMA operand {
        std::string ins($1); free($1);
        std::string srcRegStr($2); free($2);
        int srcReg = getRegIndex(srcRegStr);
        if (ins == "st") asmSt(srcReg, $4);
        else asmError("instrukcija '" + ins + "' (registar, operand) jos nije implementirana");
    }
    | INSTR DOLLAR SYMBOL COMMA REG {
        std::string ins($1); free($1);
        std::string sym($3); free($3);
        std::string destRegStr($5); free($5);
        int destReg = getRegIndex(destRegStr);
        if (ins == "ld") asmLdImmSym(sym, destReg);
        else asmError("instrukcija '" + ins + "' ($simbol, registar) jos nije implementirana");
    }
    | INSTR SYMBOL COMMA REG {
        std::string ins($1); free($1);
        std::string sym($2); free($2);
        std::string destRegStr($4); free($4);
        int destReg = getRegIndex(destRegStr);
        if (ins == "ld") asmLdMemSym(sym, destReg);
        else asmError("instrukcija '" + ins + "' (simbol, registar) jos nije implementirana");
    }
    | INSTR LBRACKET REG PLUS SYMBOL RBRACKET COMMA REG {
        std::string ins($1); free($1);
        std::string regStr($3); free($3);
        std::string sym($5); free($5);
        std::string destRegStr($8); free($8);
        int reg = getRegIndex(regStr);
        int destReg = getRegIndex(destRegStr);
        if (ins == "ld") asmLdMemRegSym(reg, sym, destReg);
        else asmError("instrukcija '" + ins + "' ([reg+simbol], registar) jos nije implementirana");
    }
    | INSTR REG COMMA SYMBOL {
        std::string ins($1); free($1);
        std::string srcRegStr($2); free($2);
        std::string sym($4); free($4);
        int srcReg = getRegIndex(srcRegStr);
        if (ins == "st") asmStMemSym(srcReg, sym);
        else asmError("instrukcija '" + ins + "' (registar, simbol) jos nije implementirana");
    }
    | INSTR REG COMMA LBRACKET REG PLUS SYMBOL RBRACKET {
        std::string ins($1); free($1);
        std::string srcRegStr($2); free($2);
        std::string regStr($5); free($5);
        std::string sym($7); free($7);
        int srcReg = getRegIndex(srcRegStr);
        int reg = getRegIndex(regStr);
        if (ins == "st") asmStMemRegSym(srcReg, reg, sym);
        else asmError("instrukcija '" + ins + "' (registar, [reg+simbol]) jos nije implementirana");
    }
    | INSTR LIT {
        std::string ins($1); free($1);
        std::string lit($2); free($2);
        if (ins == "call")      asmCall(lit, false);
        else if (ins == "jmp")  asmJmp(lit, false);
        else asmError("instrukcija '" + ins + "' (literal) jos nije implementirana");
    }
    | INSTR SYMBOL {
        std::string ins($1); free($1);
        std::string sym($2); free($2);
        if (ins == "call")      asmCall(sym, true);
        else if (ins == "jmp")  asmJmp(sym, true);
        else asmError("instrukcija '" + ins + "' (simbol) jos nije implementirana");
    }
    | INSTR REG COMMA REG COMMA LIT {
        std::string ins($1); free($1);
        std::string reg1Str($2); free($2);
        std::string reg2Str($4); free($4);
        std::string lit($6); free($6);
        int reg1 = getRegIndex(reg1Str);
        int reg2 = getRegIndex(reg2Str);
        if (ins == "beq")      asmBeq(reg1, reg2, lit, false);
        else if (ins == "bne") asmBne(reg1, reg2, lit, false);
        else if (ins == "bgt") asmBgt(reg1, reg2, lit, false);
        else asmError("instrukcija '" + ins + "' (reg,reg,literal) jos nije implementirana");
    }
    | INSTR REG COMMA REG COMMA SYMBOL {
        std::string ins($1); free($1);
        std::string reg1Str($2); free($2);
        std::string reg2Str($4); free($4);
        std::string sym($6); free($6);
        int reg1 = getRegIndex(reg1Str);
        int reg2 = getRegIndex(reg2Str);
        if (ins == "beq")      asmBeq(reg1, reg2, sym, true);
        else if (ins == "bne") asmBne(reg1, reg2, sym, true);
        else if (ins == "bgt") asmBgt(reg1, reg2, sym, true);
        else asmError("instrukcija '" + ins + "' (reg,reg,simbol) jos nije implementirana");
    }
  ;

%%

int main(int argc, char *argv[]) {
    if (argc != 4 || std::strcmp(argv[1], "-o") != 0) {
        fprintf(stderr, "Upotreba: %s -o <izlazna_datoteka> <ulazna_datoteka>\n", argv[0]);
        return 1;
    }
    std::string outputFile = argv[2];
    std::string inputFile  = argv[3];

    extern FILE *yyin;
    yyin = fopen(inputFile.c_str(), "r");
    if (!yyin) {
        fprintf(stderr, "Ne mogu da otvorim fajl: %s\n", inputFile.c_str());
        return 1;
    }

    asmInit(inputFile, outputFile);
    int result = yyparse();
    fclose(yyin);

    return result;
}

void yyerror(const char *s) {
    extern int yylineno;
    extern char *yytext;
    fprintf(stderr, "Parser greska (linija %d, blizu '%s'): %s\n", yylineno, yytext, s);
}
