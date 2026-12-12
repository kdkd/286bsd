/* A compact scanner for the GNU bc grammar on 286BSD. */

/*  This file is part of bc written for MINIX.
    Copyright (C) 1991, 1992, 1993, 1994 Free Software Foundation, Inc.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License , or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; see the file COPYING.  If not, write to
    the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

    You may contact the author by:
       e-mail:  phil@cs.wwu.edu
      us-mail:  Philip A. Nelson
                Computer Science Department, 9062
                Western Washington University
                Bellingham, WA 98226-9062

*************************************************************************/

#include "bcdefs.h"
#include "y.tab.h"
#include "global.h"
#include "proto.h"

FILE *yyin;

static char *token;
static size_t length, capacity;

static const struct {
  const char *name;
  int value;
} keywords[] = {
  {"auto", Auto}, {"break", Break}, {"continue", Continue},
  {"define", Define}, {"else", Else}, {"for", For},
  {"halt", Halt}, {"ibase", Ibase}, {"if", If},
  {"last", Last}, {"length", Length}, {"limits", Limits},
  {"obase", Obase}, {"print", Print}, {"quit", Quit},
  {"read", Read}, {"return", Return}, {"scale", Scale},
  {"sqrt", Sqrt}, {"warranty", Warranty}, {"while", While}
};

static int
next_byte (void)
{
  int ch = getc (yyin);
  if (ch == EOF && ferror (yyin))
    {
      fputs ("bc: input error\n", stderr);
      exit (1);
    }
  return ch;
}

static void
push_byte (int ch)
{
  if (ch != EOF)
    ungetc (ch, yyin);
}

static void
store_byte (int ch)
{
  char *grown;
  size_t size;

  if (length == BC_STRING_MAX + 1)
    {
      fputs ("bc: token too long\n", stderr);
      exit (1);
    }
  if (length == capacity)
    {
      size = capacity ? 2 * capacity : 32;
      if (size > BC_STRING_MAX + 1)
        size = BC_STRING_MAX + 1;
      grown = realloc (token, size);
      if (!grown)
        out_of_memory ();
      token = grown;
      capacity = size;
    }
  token[length++] = ch;
}

static int
decimal_digit (int ch)
{
  return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F');
}

static int
read_number (int ch)
{
  int fraction = 0;
  char *number;

  while (decimal_digit (ch) || (!fraction && ch == '.'))
    {
      if (ch == '.')
        fraction = 1;
      store_byte (ch);
      ch = next_byte ();
      while (ch == '\\')
        {
          ch = next_byte ();
          if (ch != '\n')
            {
              yyerror ("newline expected after backslash");
              break;
            }
          ++line_no;
          ch = next_byte ();
        }
    }
  push_byte (ch);
  if (length && token[length - 1] == '.')
    --length;
  if (!length)
    {
      yyerror ("illegal character: .");
      return -1;
    }
  store_byte (0);
  number = token;
  while (number[0] == '0' && number[1])
    ++number;
  yylval.s_value = strcopyof (number);
  return NUMBER;
}

static int
read_name (int ch)
{
  unsigned int i;

  do
    {
      store_byte (ch);
      ch = next_byte ();
    }
  while ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
         ch == '_');
  push_byte (ch);
  store_byte (0);
  for (i = 0; i < sizeof(keywords) / sizeof(keywords[0]); ++i)
    if (!strcmp (token, keywords[i].name))
      return keywords[i].value;
  yylval.s_value = strcopyof (token);
  return NAME;
}

static int
read_string (void)
{
  int ch;

  store_byte ('"');
  while ((ch = next_byte ()) != '"')
    {
      if (ch == EOF || ch == 0)
        {
          yyerror ("invalid or unterminated string");
          return -1;
        }
      if (ch == '\n')
        ++line_no;
      store_byte (ch);
    }
  store_byte ('"');
  store_byte (0);
  yylval.s_value = strcopyof (token);
  return STRING;
}

static void
skip_comment (void)
{
  int ch, previous = 0;

  while ((ch = next_byte ()) != EOF)
    {
      if (previous == '*' && ch == '/')
        return;
      if (ch == '\n')
        ++line_no;
      previous = ch;
    }
  yyerror ("EOF encountered in a comment");
}

static int
read_operator (int ch)
{
  int second = next_byte ();
  char spelling[3];

  if ((ch == '&' || ch == '|') && second == ch)
    return ch == '&' ? AND : OR;
  if (ch == '<' || ch == '>' ||
      ((ch == '=' || ch == '!') && second == '='))
    {
      spelling[0] = ch;
      spelling[1] = 0;
      if (second == '=')
        {
          spelling[1] = '=';
          spelling[2] = 0;
        }
      else
        push_byte (second);
      yylval.s_value = strcopyof (spelling);
      return REL_OP;
    }
  if (ch == '/' && second == '*')
    {
      skip_comment ();
      return -1;
    }
  yylval.c_value = ch;
  if ((ch == '+' || ch == '-') && second == ch)
    return INCR_DECR;
  if (second == '=')
    {
      if (ch == '+' || ch == '-' || ch == '*' || ch == '/' ||
          ch == '%' || ch == '^')
        return ASSIGN_OP;
      push_byte (second);
    }
  else
    push_byte (second);
  if (ch == '*' || ch == '/' || ch == '%')
    return MUL_OP;
  if (ch == '=')
    return ASSIGN_OP;
  if (ch == '!')
    return NOT;
  if (ch == '+' || ch == '-' || ch == '^')
    return ch;
  yyerror ("illegal character: %c", ch);
  return -1;
}

int
yylex (void)
{
  int ch, result;

  for (;;)
    {
      length = 0;
      ch = next_byte ();
      if (ch == EOF)
        {
          if (!open_new_file ())
            return 0;
        }
      else if (ch == '\n')
        {
          ++line_no;
          return NEWLINE;
        }
      else if (decimal_digit (ch) || ch == '.')
        {
          result = read_number (ch);
          if (result >= 0)
            return result;
        }
      else if (ch >= 'a' && ch <= 'z')
        return read_name (ch);
      else if (ch == '"')
        {
          result = read_string ();
          if (result >= 0)
            return result;
        }
      else if (ch == '\\')
        {
          ch = next_byte ();
          if (ch == '\n')
            ++line_no;
          else
            {
              push_byte (ch);
              yyerror ("newline expected after backslash");
            }
        }
      else if (ch != 0 && strchr ("<>=!+-*/%&|^", ch))
        {
          result = read_operator (ch);
          if (result >= 0)
            return result;
        }
      else if (ch != 0 && strchr (";(){}[],", ch))
        return ch;
      else if (ch != ' ' && ch != '\t' && ch != '\r')
        yyerror ("illegal byte: %u", (unsigned int)(unsigned char)ch);
    }
}
