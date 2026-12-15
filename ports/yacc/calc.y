%{
#include <stdio.h>
int yylex(void);
void yyerror(const char *);
%}
%token NUMBER
%left '+'
%left '*'
%%
input : expr { printf("%d\n", $1); }
      ;
expr  : NUMBER { $$ = $1; }
      | expr '+' expr { $$ = $1 + $3; }
      | expr '*' expr { $$ = $1 * $3; }
      | '(' expr ')' { $$ = $2; }
      ;
%%
int yylex(void)
{
    int c = getchar();
    while (c == ' ') c = getchar();
    if (c == EOF || c == '\n') return 0;
    if (c >= '0' && c <= '9') {
        yylval = c - '0';
        return NUMBER;
    }
    return c;
}

void yyerror(const char *message)
{
    puts(message);
}

int main(void)
{
    return yyparse();
}
