#ifndef WIKI_READER_HTML_PARSER_H
#define WIKI_READER_HTML_PARSER_H

#include "wiki_api.h"

#include <string>
#include <vector>

enum TextStyleFlags
{
    STYLE_REGULAR = 0,
    STYLE_BOLD    = 1 << 0,
    STYLE_ITALIC  = 1 << 1,
    STYLE_MONO    = 1 << 2,
    STYLE_LINK    = 1 << 3
};

struct TextRun
{
    std::string text;
    int style;
    std::string link_title;  // Wikipedia article title if internal link
    std::string link_anchor; // Optional #anchor

    TextRun() : style(STYLE_REGULAR) {}
};

enum BlockType
{
    BLOCK_HEADING,
    BLOCK_PARAGRAPH,
    BLOCK_LIST_ITEM,
    BLOCK_QUOTE,
    BLOCK_NOTE,
    BLOCK_PRE,
    BLOCK_INFOBOX_TITLE,
    BLOCK_INFOBOX_ROW,
    BLOCK_TABLE_ROW,
    BLOCK_IMAGE
};

struct DocBlock
{
    BlockType type;
    int level;                // heading level (1..4) or list indent level (0..3)
    std::string anchor;       // heading/section anchor id
    std::string bullet;       // e.g. "• " or "1. "
    std::string label;        // infobox row key (bold)
    std::vector<TextRun> runs;
    std::string image_url;    // for BLOCK_IMAGE
    std::string caption;      // for BLOCK_IMAGE

    DocBlock() : type(BLOCK_PARAGRAPH), level(0) {}
};

struct ParsedArticle
{
    std::string lang;
    std::string title;
    std::string display_title;
    std::vector<DocBlock> blocks;
    std::vector<WikiSection> sections;
    std::vector<WikiLangLink> langlinks;
};

void parse_wikipedia_article(const WikiArticleRaw &raw, ParsedArticle &out);

#endif // WIKI_READER_HTML_PARSER_H
