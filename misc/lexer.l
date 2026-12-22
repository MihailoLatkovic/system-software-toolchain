%{
#include "parser.tab.hpp"
#include <cstring>
%}

%option noyywrap
%option yylineno

%%

<<EOF>>                            { return TOK_EOF; }

"#"[^\n]*                          { /* komentar do kraja linije - ignorise se */ }

"%r0"|"%r1"|"%r2"|"%r3"|"%r4"|"%r5"|"%r6"|"%r7"|"%r8"|"%r9"|"%r10"|"%r11"|"%r12"|"%r13"|"%r14"|"%r15"|"%sp"|"%pc"|"%status"|"%handler"|"%cause" {
                                        yylval.str = strdup(yytext);
                                        return REG;
                                    }

".global"|".extern"|".section"|".word"|".skip"|".end" {
                                        yylval.str = strdup(yytext);
                                        return DIRECTIVE;
                                    }

"halt"|"int"|"iret"|"call"|"ret"|"jmp"|"beq"|"bne"|"bgt"|"push"|"pop"|"xchg"|"add"|"sub"|"mul"|"div"|"not"|"and"|"or"|"xor"|"shl"|"shr"|"ld"|"st"|"csrrd"|"csrwr" {
                                        yylval.str = strdup(yytext);
                                        return INSTR;
                                    }

[a-zA-Z_][a-zA-Z0-9_]*:             {
                                        yylval.str = strdup(yytext);
                                        yylval.str[strlen(yylval.str) - 1] = '\0';
                                        return LABEL;
                                    }

"-"?[0-9]+                          {
                                        yylval.str = strdup(yytext);
                                        return LIT;
                                    }

"-"?0[xX][a-fA-F0-9]+               {
                                        yylval.str = strdup(yytext);
                                        return LIT;
                                    }

[a-zA-Z_][a-zA-Z0-9_]*              {
                                        yylval.str = strdup(yytext);
                                        return SYMBOL;
                                    }

"$"                                 { return DOLLAR; }
"+"                                 { return PLUS; }
"["                                 { return LBRACKET; }
"]"                                 { return RBRACKET; }
","                                 { return COMMA; }

[ \t\r]+                            { /* whitespace - ignorise se */ }

\n                                  { return EOL; }

.                                    { return INVALID_CHAR; }

%%
