// alias <datei> <ziel>: Alias-Daten fuer das Hintergrundbild, wie der Finder sie in .DS_Store erwartet
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#import <CoreServices/CoreServices.h>
#include <stdio.h>
int main(int c, char **v) { FSRef r; AliasHandle h = NULL; if (c < 3 || FSPathMakeRef((const UInt8 *)v[1], &r, NULL) || FSNewAlias(NULL, &r, &h) || !h) { fprintf(stderr, "Alias\n"); return 1; }
  FILE *f = fopen(v[2], "wb"); if (!f) return 1; fwrite(*h, 1, GetHandleSize((Handle)h), f); return fclose(f); }
