/* text.c - text.c's rules on a PC: test_web.py builds and runs it */
#include "../../web/text.c"
#include <stdio.h>
#include <stdlib.h>
#include <wctype.h>
void *ihu_alloc(size_t n) { return calloc(1, n); }
void ihu_free(void *p) { free(p); }
static signed char pc_kind(int c) { return c >= 0x300 && c < 0x370 ? 6 : c >= 0x660 && c < 0x66A ? 9 : (c >= 0xC0 && c < 0x2000 && c != 0xD7) || (c >= 0x3040 && c < 0xD7A4) ? 5 : 0; }
static const int *rest;
static int pc_next(void *t) { (void)t; return *rest ? *rest++ : -1; }
static int bad;
static void is(int kind, const wchar_t *t, const char *want)      /* where it is split */
{
  int e = 0, o = 0, last = 0;
  char got[200] = "";
  splitter *s = brk_open(kind, "en", (const u16 *)t, -1, &e);
  for (int i = brk_first(s); i != DONE; i = brk_next(s)) o += sprintf(got + o, "%d ", i);
  if (strcmp(got, want)) { bad++; printf("FAIL %d: %s instead of %s\n", kind, got, want); }
  for (int i = -2; i <= s->n + 2; i++) {               /* all ways to ask agree, and none goes outside */
    int b = brk_is_boundary(s, i), f = brk_following(s, i), p = brk_preceding(s, i);
    if (b != (i >= 0 && i <= s->n && splits(s, i)) || (f != DONE && (f <= i && i >= 0)) || (p != DONE && p >= i) || f > s->n) { bad++; printf("FAIL %d at %d: %d %d %d\n", kind, i, b, f, p); }
    if (b) last = i;
  }
  if (last != s->n) bad++;
  brk_close(s);
}
int main(void)
{
  kind_of = pc_kind; next_of = pc_next;
  is(BY_LETTER, L"abc", "0 1 2 3 "); is(BY_LETTER, L"e\u0301x", "0 2 3 "); is(BY_LETTER, L"\xD83D\xDE00!", "0 2 3 "); is(BY_LETTER, L"\r\n.", "0 2 3 "); is(BY_LETTER, L"", "0 ");
  is(BY_LETTER, L"\xD83D", "0 1 "); is(BY_LETTER, L"\xDE00\xD83D", "0 1 2 ");
  is(BY_WORD, L"Don't stop, 3.14!", "0 5 6 10 11 12 16 17 "); is(BY_WORD, L"www.bbc.co", "0 10 "); is(BY_WORD, L"\u65E5\u672C", "0 1 2 ");
  is(BY_LINE, L"one two-three", "0 4 8 13 "); is(BY_LINE, L"a  b", "0 3 4 "); is(BY_LINE, L"a\u00A0b -5", "0 4 6 "); is(BY_LINE, L"\u65E5\u672C\u3002x", "0 1 3 4 "); is(BY_LINE, L"a\nb", "0 2 3 "); is(BY_LINE, L"(\u65E5)", "0 3 ");
  is(BY_SENTENCE, L"Yes. No? \"Oh.\" Ok", "0 5 9 15 17 ");
  int e = 0, big[600];
  for (int i = 0; i < 599; i++) big[i] = i % 5 ? 'a' : 0x1F600;
  big[599] = 0; rest = big;
  splitter *s = brk_open(BY_LETTER, 0, 0, 0, &e);
  if (brk_next(s) != DONE || !brk_is_boundary(s, 0)) bad++;
  brk_set_utext(s, 0, &e);
  if (s->n != 599 + 120 || brk_following(s, 0) != 2 || brk_following(s, 2) != 3) { bad++; printf("FAIL WebKit's text: %d\n", s->n); }
  brk_close(s);
  s = brk_open(BY_WORD, 0, (const u16 *)L"ab 12", 5, &e); brk_following(s, 0); if (brk_status(s) != 200) bad++; brk_next(s); if (brk_status(s)) bad++; brk_next(s); if (brk_status(s) != 100) bad++; brk_close(s);
#define ORDER(a, b) col_compare(0, (const u16 *)a, -1, (const u16 *)b, -1)
  if (ORDER(L"a", L"B") >= 0 || ORDER(L"a", L"A") >= 0 || ORDER(L"ab", L"a") <= 0 || ORDER(L"x", L"x")) { bad++; printf("FAIL order\n"); }
  e = 1; if (brk_open(BY_LETTER, 0, 0, 0, &e)) bad++;
  if (brk_is_boundary(0, 5) != 1 || brk_following(0, 1) != DONE) bad++;
  printf("%s\n", bad ? "text: FAILED" : "text: ok");
  return bad != 0;
}
