#ifndef HAMDOKU_LANG_H
#define HAMDOKU_LANG_H

/* UI language. The game's name "Hamdoku" is never translated. */
typedef enum { LANG_JA = 0, LANG_EN = 1 } Lang;

extern Lang g_lang;

/* Pick the Japanese or English text for the current language. */
#define L(ja, en) (g_lang == LANG_EN ? (en) : (ja))

/* Saved choice (0 = follow the console language, 1 = Japanese, 2 = English). */
#define LANG_PREF_AUTO 0
#define LANG_PREF_JA   1
#define LANG_PREF_EN   2

/* Japanese when the console language is Japanese, English otherwise. */
Lang lang_from_system(void);
Lang lang_from_pref(unsigned pref);

#endif
