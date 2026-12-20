#ifndef WIKI_READER_I18N_H
#define WIKI_READER_I18N_H

#include <string>

enum UiLangId
{
    UI_LANG_EN = 0,
    UI_LANG_CS,
    UI_LANG_SK,
    UI_LANG_DE,
    UI_LANG_FR,
    UI_LANG_ES,
    UI_LANG_PL,
    UI_LANG_COUNT
};

void i18n_set_lang(const std::string &code);
std::string i18n_get_lang_code();
int i18n_get_lang_index();

int i18n_lang_count();
const char *i18n_lang_code(int idx);
const char *i18n_lang_name(int idx);

// Translate an English UI string key into the active UI language.
// Falls back cleanly to en_key if not found.
const char *tr(const char *en_key);

#endif // WIKI_READER_I18N_H
