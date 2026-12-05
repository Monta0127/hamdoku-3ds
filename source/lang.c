#include "lang.h"

#ifdef __3DS__
#include <3ds.h>
#endif

Lang g_lang = LANG_JA;

Lang lang_from_system(void)
{
#ifdef __3DS__
    u8 sys = CFG_LANGUAGE_EN;
    if (R_SUCCEEDED(cfguInit())) {
        if (R_FAILED(CFGU_GetSystemLanguage(&sys))) sys = CFG_LANGUAGE_EN;
        cfguExit();
    }
    return sys == CFG_LANGUAGE_JP ? LANG_JA : LANG_EN;
#else
    return LANG_JA;
#endif
}

Lang lang_from_pref(unsigned pref)
{
    if (pref == LANG_PREF_JA) return LANG_JA;
    if (pref == LANG_PREF_EN) return LANG_EN;
    return lang_from_system();
}
