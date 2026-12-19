#ifndef WIKI_READER_HTML_PARSER_H
#define WIKI_READER_HTML_PARSER_H

#include "wiki_api.h"

#include <map>
#include <string>
#include <vector>

enum TextStyleFlags
{
    STYLE_REGULAR  = 0,
    STYLE_BOLD     = 1 << 0,
    STYLE_ITALIC   = 1 << 1,
    STYLE_MONO     = 1 << 2,
    STYLE_LINK     = 1 << 3,
    STYLE_MATH     = 1 << 4,
    STYLE_CITATION = 1 << 5
};

struct TextRun
{
    std::string text;
    int style;
    std::string link_title;  // Wikipedia article title if internal link
    std::string link_anchor; // Optional #anchor
    std::string mathml;      // Raw <math>...</math> XML for unified 2D math rendering

    TextRun() : style(STYLE_REGULAR) {}
};

struct TableCell
{
    bool is_header;
    std::vector<TextRun> runs;

    TableCell() : is_header(false) {}
};

struct CollapsibleGroup
{
    int id;
    std::string title;
    bool is_infobox;
    int total_rows;
    int preview_rows;

    CollapsibleGroup() : id(0), is_infobox(false), total_rows(0), preview_rows(8) {}
};

enum BlockType
{
    BLOCK_HEADING,
    BLOCK_PARAGRAPH,
    BLOCK_LIST_ITEM,
    BLOCK_QUOTE,
    BLOCK_NOTE,
    BLOCK_PRE,
    BLOCK_MATH,
    BLOCK_INFOBOX_TITLE,
    BLOCK_INFOBOX_SUBHEADER,
    BLOCK_INFOBOX_ROW,
    BLOCK_TABLE_TITLE,
    BLOCK_TABLE_ROW,
    BLOCK_IMAGE
};

struct DocBlock
{
    BlockType type;
    int level;                // heading level (1..4) or list indent level (0..3)
    int group_id;             // >0 if part of a collapsible infobox/table
    int row_in_group;         // 0-based row index within group (-1 for title)
    std::string anchor;       // heading/section anchor id
    std::string bullet;       // e.g. "• " or "1. "
    std::string label;        // infobox row key (bold)
    std::vector<TextRun> runs;
    std::vector<TableCell> cells; // structured columns for BLOCK_TABLE_ROW
    std::string image_url;    // for BLOCK_IMAGE
    std::string caption;      // for BLOCK_IMAGE
    std::string mathml;       // raw <math>...</math> XML for 2D BLOCK_MATH rendering

    DocBlock() : type(BLOCK_PARAGRAPH), level(0), group_id(0), row_in_group(-1) {}
};

struct ArticleCitation
{
    std::string id;         // e.g. "cite_note-1"
    std::string text;       // Clean readable citation text
    std::string link_title; // Optional first internal Wikipedia article linked in citation
    std::string link_label; // Display label for that internal link
};

struct ParsedArticle
{
    std::string lang;
    std::string title;
    std::string display_title;
    std::vector<DocBlock> blocks;
    std::vector<CollapsibleGroup> groups;
    std::vector<WikiSection> sections;
    std::vector<WikiLangLink> langlinks;
    std::map<std::string, ArticleCitation> citations;
};

void parse_wikipedia_article(const WikiArticleRaw &raw, ParsedArticle &out, int ref_mode = 1);
std::string format_latex_math(const std::string &latex);

#endif // WIKI_READER_HTML_PARSER_H
