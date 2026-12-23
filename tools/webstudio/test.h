#ifndef _webstudio_test_h
#define _webstudio_test_h
#include "base.h"
#include <stdio.h>
using namespace ws;
extern int g_ok, g_bad;
extern Str g_work, g_root;
#define CHECK(x) do { if (x) g_ok++; else { g_bad++; printf ("%s:%d : %s\n", __FILE__, __LINE__, #x); } } while (0)
#define SAME(a, b) do { Str a_ = (a), b_ = (b); if (a_ == b_) g_ok++; else { g_bad++; fflush (stdout); printf ("%s:%d :\n  a       [%s]\n  attendu [%s]\n", __FILE__, __LINE__, a_.c_str (), b_.c_str ()); } } while (0)
void more ();								// le reseau, l'envoi, les rapports (test2.cpp)
void yet_more ();							// git, les modeles, les bases (test3.cpp)
#endif
