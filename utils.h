#ifndef WIKI_READER_UTILS_H
#define WIKI_READER_UTILS_H

#include <ctime>
#include <string>
#include <vector>

std::string trim_whitespace(const std::string &s);
std::string collapse_whitespace(const std::string &s);
std::string to_lower_ascii(const std::string &s);
std::string to_upper_ascii(const std::string &s);
std::string url_encode(const std::string &s);
std::string url_decode(const std::string &s);
std::string strip_html_tags(const std::string &html);
std::string decode_html_entities(const std::string &s);
std::string format_timestamp(time_t t);
std::string normalize_wiki_title(const std::string &title);
std::string sanitize_lang_code(const std::string &lang);
bool starts_with_ci(const std::string &s, const std::string &prefix);
size_t utf8_next_char(const std::string &s, size_t pos);

#endif // WIKI_READER_UTILS_H
