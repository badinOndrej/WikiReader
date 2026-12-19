#include "html_parser.h"
#include "utils.h"

#include <libxml/HTMLparser.h>
#include <libxml/tree.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>

namespace
{
std::string get_attr(xmlNode *node, const char *name)
{
    if (!node) return "";
    xmlChar *val = xmlGetProp(node, (const xmlChar *)name);
    if (!val) return "";
    std::string out((const char *)val);
    xmlFree(val);
    return out;
}

bool has_class(const std::string &cls_attr, const char *needle)
{
    if (cls_attr.empty() || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    size_t pos = 0;
    while (pos < cls_attr.size())
    {
        while (pos < cls_attr.size() && (unsigned char)cls_attr[pos] <= 0x20)
            pos++;
        size_t start = pos;
        while (pos < cls_attr.size() && (unsigned char)cls_attr[pos] > 0x20)
            pos++;
        if (pos - start == nlen && cls_attr.compare(start, nlen, needle) == 0)
            return true;
    }
    return false;
}

bool has_any_skip_class(const std::string &cls)
{
    if (cls.empty()) return false;
    static const char *skip_classes[] = {
        "mw-editsection", "navbox", "navbox-styles", "vertical-navbox",
        "sistersitebox", "noprint", "nomobile", "metadata",
        "ambox", "tmbox", "ombox", "cmbox", "fmbox", "mbox-small",
        "toc", "mw-empty-elt", "catlinks", "mw-jump-link", "mw-indicators",
        "mw-cite-backlink", "magnify", "shortdescription", "authority-control",
        "portalbox", "side-box", "barbox", "mw-kartographer-map",
        "reference-accessdate", "mw-ext-cite-error", "stub"
    };
    for (size_t i = 0; i < sizeof(skip_classes) / sizeof(skip_classes[0]); i++)
    {
        if (has_class(cls, skip_classes[i]))
            return true;
    }
    return false;
}

bool is_non_article_namespace(const std::string &title)
{
    size_t colon = title.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    std::string ns = to_lower_ascii(title.substr(0, colon));
    static const char *blocked[] = {
        "file", "image", "special", "help", "category", "wikipedia",
        "template", "talk", "portal", "user", "module", "mediawiki",
        "draft", "timedtext", "book", "media",
        // Czech & common European namespaces
        "soubor", "speciální", "nápověda", "kategorie",
        "wikipedie", "šablona", "diskuse", "portál", "wikipedista",
        "modul", "datei", "spezial", "hilfe", "vorlage", "benutzer",
        "fichier", "spécial", "aide", "catégorie", "modèle"
    };
    for (size_t i = 0; i < sizeof(blocked) / sizeof(blocked[0]); i++)
    {
        if (ns == blocked[i])
            return true;
    }
    return false;
}

bool is_useful_image_url(const std::string &url, int w_attr, int h_attr)
{
    if (url.empty()) return false;
    if ((w_attr > 0 && w_attr < 55) || (h_attr > 0 && h_attr < 45))
        return false;
    std::string lower = to_lower_ascii(url);
    if (lower.find(".svg") != std::string::npos && lower.find(".png") == std::string::npos)
        return false; // raw un-rasterized SVG
    if (lower.find("static/images") != std::string::npos)
        return false;
    if (lower.find("question_book") != std::string::npos ||
        lower.find("wiki_letter") != std::string::npos ||
        lower.find("ambox_") != std::string::npos ||
        lower.find("commons-logo") != std::string::npos ||
        lower.find("wiktionary-logo") != std::string::npos ||
        lower.find("wikiquote-logo") != std::string::npos ||
        lower.find("oojs_ui_icon") != std::string::npos ||
        lower.find("loudspeaker") != std::string::npos ||
        lower.find("flag_of_") != std::string::npos ||
        lower.find("icon_") != std::string::npos ||
        lower.find("crystal_clear") != std::string::npos ||
        lower.find("edit-clear") != std::string::npos ||
        lower.find("semi-protection") != std::string::npos ||
        lower.find("padlock") != std::string::npos)
        return false;
    return true;
}

struct ParseCtx
{
    std::vector<DocBlock> blocks;
    std::vector<CollapsibleGroup> groups;
    std::set<std::string> seen_images;
    int next_group_id;

    ParseCtx() : next_group_id(1) {}

    void append_run(std::vector<TextRun> &runs, const std::string &txt, int style,
                    const std::string &link_title, const std::string &link_anchor)
    {
        if (txt.empty()) return;
        if (!runs.empty() &&
            runs.back().style == style &&
            runs.back().link_title == link_title &&
            runs.back().link_anchor == link_anchor)
        {
            runs.back().text += txt;
            return;
        }
        TextRun r;
        r.text = txt;
        r.style = style;
        r.link_title = link_title;
        r.link_anchor = link_anchor;
        runs.push_back(r);
    }

    void normalize_runs(std::vector<TextRun> &runs)
    {
        std::vector<TextRun> clean;
        bool prev_ended_space = true;
        for (size_t i = 0; i < runs.size(); i++)
        {
            std::string t = collapse_whitespace(runs[i].text);
            if (prev_ended_space && !t.empty() && t[0] == ' ')
                t.erase(0, 1);
            if (t.empty()) continue;
            prev_ended_space = (t[t.size() - 1] == ' ');
            runs[i].text = t;
            clean.push_back(runs[i]);
        }
        // Trim trailing whitespace on last run
        while (!clean.empty())
        {
            std::string &last = clean.back().text;
            while (!last.empty() && last[last.size() - 1] == ' ')
                last.pop_back();
            if (last.empty())
                clean.pop_back();
            else
                break;
        }
        runs.swap(clean);
    }

    std::string runs_to_plain(const std::vector<TextRun> &runs)
    {
        std::string out;
        for (size_t i = 0; i < runs.size(); i++)
            out += runs[i].text;
        return trim_whitespace(collapse_whitespace(out));
    }

    void extract_inline(xmlNode *node, std::vector<TextRun> &runs, int style,
                        const std::string &link_title, const std::string &link_anchor)
    {
        for (xmlNode *cur = node; cur != NULL; cur = cur->next)
        {
            if (cur->type == XML_TEXT_NODE)
            {
                if (cur->content)
                    append_run(runs, (const char *)cur->content, style, link_title, link_anchor);
                continue;
            }
            if (cur->type != XML_ELEMENT_NODE)
                continue;

            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");

            if (tag == "script" || tag == "style" || tag == "noscript" ||
                tag == "svg" || tag == "audio" || tag == "video" ||
                tag == "button" || tag == "input")
                continue;

            if (has_any_skip_class(cls))
                continue;

            // Skip citation superscripts like [1], [2], [citation needed]
            if (tag == "sup" && (has_class(cls, "reference") || has_class(cls, "noprint") ||
                                 has_class(cls, "Inline-Template")))
                continue;

            if (tag == "br")
            {
                append_run(runs, " ", style, link_title, link_anchor);
                continue;
            }

            if (tag == "img")
            {
                // For inline LaTeX math images, emit alt text if present
                if (has_class(cls, "mwe-math-fallback-image-inline") ||
                    has_class(cls, "mwe-math-fallback-image-display"))
                {
                    std::string alt = get_attr(cur, "alt");
                    if (!alt.empty() && alt.size() < 120)
                        append_run(runs, " " + alt + " ", style | STYLE_MONO, "", "");
                }
                continue;
            }

            int next_style = style;
            std::string next_title = link_title;
            std::string next_anchor = link_anchor;

            if (tag == "b" || tag == "strong")
                next_style |= STYLE_BOLD;
            else if (tag == "i" || tag == "em" || tag == "cite")
                next_style |= STYLE_ITALIC;
            else if (tag == "code" || tag == "tt" || tag == "kbd" || tag == "samp")
                next_style |= STYLE_MONO;
            else if (tag == "a")
            {
                std::string href = get_attr(cur, "href");
                if (!has_class(cls, "new") && !has_class(cls, "external") && !href.empty())
                {
                    if (href.compare(0, 6, "/wiki/") == 0)
                    {
                        std::string rest = href.substr(6);
                        std::string anc;
                        size_t hash = rest.find('#');
                        if (hash != std::string::npos)
                        {
                            anc = url_decode(rest.substr(hash + 1));
                            rest = rest.substr(0, hash);
                        }
                        std::string decoded = normalize_wiki_title(url_decode(rest));
                        if (!decoded.empty() && !is_non_article_namespace(decoded))
                        {
                            next_style |= STYLE_LINK;
                            next_title = decoded;
                            next_anchor = anc;
                        }
                    }
                    else if (href[0] == '#' && href.size() > 1)
                    {
                        std::string anc = url_decode(href.substr(1));
                        if (anc.compare(0, 9, "cite_note") != 0 && anc.compare(0, 8, "cite_ref") != 0)
                        {
                            next_style |= STYLE_LINK;
                            next_title = "";
                            next_anchor = anc;
                        }
                    }
                }
            }

            extract_inline(cur->children, runs, next_style, next_title, next_anchor);
        }
    }

    bool find_first_image(xmlNode *root, std::string &out_url, std::string &out_alt)
    {
        for (xmlNode *cur = root; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");
            if (has_any_skip_class(cls) || has_class(cls, "noviewer"))
                continue;
            if (tag == "img")
            {
                std::string src = get_attr(cur, "src");
                int w = atoi(get_attr(cur, "width").c_str());
                int h = atoi(get_attr(cur, "height").c_str());
                std::string norm = wiki_normalize_image_url(src, 500);
                if (is_useful_image_url(norm, w, h))
                {
                    out_url = norm;
                    out_alt = get_attr(cur, "alt");
                    return true;
                }
            }
            if (cur->children && find_first_image(cur->children, out_url, out_alt))
                return true;
        }
        return false;
    }

    void emit_image(const std::string &url, const std::string &caption)
    {
        if (url.empty() || seen_images.count(url))
            return;
        seen_images.insert(url);
        DocBlock b;
        b.type = BLOCK_IMAGE;
        b.image_url = url;
        b.caption = trim_whitespace(collapse_whitespace(caption));
        blocks.push_back(b);
    }

    void handle_figure_or_thumb(xmlNode *el)
    {
        std::string url, alt;
        if (!find_first_image(el->children, url, alt))
            return;

        std::string caption;
        // Look for figcaption or .thumbcaption
        std::vector<xmlNode *> stack;
        stack.push_back(el->children);
        while (!stack.empty())
        {
            xmlNode *n = stack.back();
            stack.pop_back();
            for (xmlNode *cur = n; cur != NULL; cur = cur->next)
            {
                if (cur->type != XML_ELEMENT_NODE) continue;
                std::string tag = to_lower_ascii((const char *)cur->name);
                std::string cls = get_attr(cur, "class");
                if (tag == "figcaption" || has_class(cls, "thumbcaption"))
                {
                    std::vector<TextRun> cruns;
                    extract_inline(cur->children, cruns, STYLE_REGULAR, "", "");
                    normalize_runs(cruns);
                    caption = runs_to_plain(cruns);
                    break;
                }
                if (cur->children)
                    stack.push_back(cur->children);
            }
            if (!caption.empty()) break;
        }

        if (caption.empty())
            caption = alt;
        emit_image(url, caption);
    }

    void collect_table_rows(xmlNode *table, std::vector<xmlNode *> &rows, std::string &out_caption)
    {
        for (xmlNode *c = table->children; c != NULL; c = c->next)
        {
            if (c->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)c->name);
            if (tag == "caption" && out_caption.empty())
            {
                std::vector<TextRun> cruns;
                extract_inline(c->children, cruns, STYLE_BOLD, "", "");
                normalize_runs(cruns);
                out_caption = runs_to_plain(cruns);
            }
            else if (tag == "tr")
            {
                rows.push_back(c);
            }
            else if (tag == "tbody" || tag == "thead" || tag == "tfoot")
            {
                for (xmlNode *tr = c->children; tr != NULL; tr = tr->next)
                {
                    if (tr->type == XML_ELEMENT_NODE &&
                        to_lower_ascii((const char *)tr->name) == "tr")
                        rows.push_back(tr);
                }
            }
        }
    }

    void handle_infobox(xmlNode *table)
    {
        // Emit first infobox image if present
        std::string img_url, img_alt;
        if (find_first_image(table->children, img_url, img_alt))
        {
            emit_image(img_url, img_alt);
        }

        std::vector<xmlNode *> rows;
        std::string caption;
        collect_table_rows(table, rows, caption);

        int gid = next_group_id++;
        std::vector<DocBlock> ib_blocks;
        std::string ib_title = caption;
        int row_count = 0;
        const int MAX_INFOBOX_ROWS = 100;

        for (size_t i = 0; i < rows.size() && row_count < MAX_INFOBOX_ROWS; i++)
        {
            xmlNode *tr = rows[i];
            std::string tr_cls = get_attr(tr, "class");
            if (has_any_skip_class(tr_cls)) continue;

            xmlNode *th = NULL;
            xmlNode *td = NULL;
            int cell_count = 0;
            for (xmlNode *cell = tr->children; cell != NULL; cell = cell->next)
            {
                if (cell->type != XML_ELEMENT_NODE) continue;
                std::string ctag = to_lower_ascii((const char *)cell->name);
                if (ctag == "th") { if (!th) th = cell; cell_count++; }
                else if (ctag == "td") { if (!td) td = cell; cell_count++; }
            }

            if (th && td)
            {
                std::vector<TextRun> kruns, vruns;
                extract_inline(th->children, kruns, STYLE_BOLD, "", "");
                extract_inline(td->children, vruns, STYLE_REGULAR, "", "");
                normalize_runs(kruns);
                normalize_runs(vruns);
                std::string key = runs_to_plain(kruns);
                std::string val = runs_to_plain(vruns);
                if (!key.empty() && !val.empty() && val.size() < 400)
                {
                    DocBlock b;
                    b.type = BLOCK_INFOBOX_ROW;
                    b.group_id = gid;
                    b.row_in_group = row_count++;
                    b.label = key;
                    b.runs = vruns;
                    ib_blocks.push_back(b);
                }
            }
            else if (th && !td && cell_count == 1)
            {
                std::vector<TextRun> truns;
                extract_inline(th->children, truns, STYLE_BOLD, "", "");
                normalize_runs(truns);
                std::string txt = runs_to_plain(truns);
                if (!txt.empty() && txt.size() < 120)
                {
                    if (row_count == 0 && ib_title.empty())
                    {
                        ib_title = txt;
                    }
                    else
                    {
                        DocBlock b;
                        b.type = BLOCK_INFOBOX_SUBHEADER;
                        b.group_id = gid;
                        b.row_in_group = row_count++;
                        b.runs = truns;
                        ib_blocks.push_back(b);
                    }
                }
            }
        }

        if (row_count == 0)
            return;

        CollapsibleGroup grp;
        grp.id = gid;
        grp.title = ib_title.empty() ? "Summary" : ib_title;
        grp.is_infobox = true;
        grp.total_rows = row_count;
        grp.preview_rows = 8;
        groups.push_back(grp);

        DocBlock tb;
        tb.type = BLOCK_INFOBOX_TITLE;
        tb.group_id = gid;
        tb.row_in_group = -1;
        append_run(tb.runs, grp.title, STYLE_BOLD, "", "");
        blocks.push_back(tb);

        for (size_t i = 0; i < ib_blocks.size(); i++)
            blocks.push_back(ib_blocks[i]);
    }

    void handle_table(xmlNode *table)
    {
        std::string cls = get_attr(table, "class");
        if (has_any_skip_class(cls) || has_class(cls, "toc") ||
            has_class(cls, "metadata") || cls.find("box-") != std::string::npos)
            return;

        if (cls.find("infobox") != std::string::npos || cls.find("vcard") != std::string::npos)
        {
            handle_infobox(table);
            return;
        }

        std::vector<xmlNode *> rows;
        std::string caption;
        collect_table_rows(table, rows, caption);
        if (rows.empty())
            return;

        int gid = next_group_id++;
        std::vector<DocBlock> tbl_blocks;
        int row_count = 0;
        const int MAX_TABLE_ROWS = 120;

        for (size_t i = 0; i < rows.size() && row_count < MAX_TABLE_ROWS; i++)
        {
            xmlNode *tr = rows[i];
            std::string tr_cls = get_attr(tr, "class");
            if (has_any_skip_class(tr_cls)) continue;

            DocBlock b;
            b.type = BLOCK_TABLE_ROW;
            b.group_id = gid;

            int non_empty_cells = 0;
            for (xmlNode *cell = tr->children; cell != NULL; cell = cell->next)
            {
                if (cell->type != XML_ELEMENT_NODE) continue;
                std::string ctag = to_lower_ascii((const char *)cell->name);
                if (ctag != "th" && ctag != "td") continue;

                TableCell tc;
                tc.is_header = (ctag == "th");
                extract_inline(cell->children, tc.runs, tc.is_header ? STYLE_BOLD : STYLE_REGULAR, "", "");
                normalize_runs(tc.runs);
                if (!tc.runs.empty()) non_empty_cells++;
                b.cells.push_back(tc);
            }

            if (non_empty_cells > 0)
            {
                // Populate fallback flattened runs as well (used for ultra-wide tables or plain-text search)
                for (size_t c = 0; c < b.cells.size(); c++)
                {
                    if (b.cells[c].runs.empty()) continue;
                    if (!b.runs.empty())
                        append_run(b.runs, "  |  ", STYLE_REGULAR, "", "");
                    for (size_t r = 0; r < b.cells[c].runs.size(); r++)
                        b.runs.push_back(b.cells[c].runs[r]);
                }
                b.row_in_group = row_count++;
                tbl_blocks.push_back(b);
            }
        }

        if (row_count == 0)
            return;

        CollapsibleGroup grp;
        grp.id = gid;
        grp.title = caption.empty() ? "Table" : caption;
        grp.is_infobox = false;
        grp.total_rows = row_count;
        grp.preview_rows = 10;
        groups.push_back(grp);

        if (!caption.empty())
        {
            DocBlock tb;
            tb.type = BLOCK_TABLE_TITLE;
            tb.group_id = gid;
            tb.row_in_group = -1;
            append_run(tb.runs, caption, STYLE_BOLD, "", "");
            blocks.push_back(tb);
        }

        for (size_t i = 0; i < tbl_blocks.size(); i++)
            blocks.push_back(tbl_blocks[i]);
    }

    std::string find_heading_anchor(xmlNode *hnode)
    {
        std::string id = get_attr(hnode, "id");
        if (!id.empty()) return id;
        for (xmlNode *c = hnode->children; c != NULL; c = c->next)
        {
            if (c->type != XML_ELEMENT_NODE) continue;
            std::string cid = get_attr(c, "id");
            if (!cid.empty()) return cid;
        }
        return "";
    }

    void handle_list(xmlNode *list_node, bool ordered, int depth)
    {
        int index = 1;
        for (xmlNode *cur = list_node->children; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;
            std::string tag = to_lower_ascii((const char *)cur->name);
            if (tag != "li") continue;

            // Collect inline content of this <li> excluding nested <ul>/<ol>
            std::vector<TextRun> runs;
            std::vector<xmlNode *> nested_lists;
            for (xmlNode *ch = cur->children; ch != NULL; ch = ch->next)
            {
                if (ch->type == XML_ELEMENT_NODE)
                {
                    std::string ctag = to_lower_ascii((const char *)ch->name);
                    if (ctag == "ul" || ctag == "ol")
                    {
                        nested_lists.push_back(ch);
                        continue;
                    }
                }
                if (ch->type == XML_TEXT_NODE && ch->content)
                {
                    append_run(runs, (const char *)ch->content, STYLE_REGULAR, "", "");
                }
                else if (ch->type == XML_ELEMENT_NODE)
                {
                    // Walk single child element via temporary single-node logic
                    xmlNode *saved_next = ch->next;
                    ch->next = NULL;
                    extract_inline(ch, runs, STYLE_REGULAR, "", "");
                    ch->next = saved_next;
                }
            }
            normalize_runs(runs);
            if (!runs.empty())
            {
                DocBlock b;
                b.type = BLOCK_LIST_ITEM;
                b.level = std::min(depth, 3);
                if (ordered)
                {
                    char num[16];
                    snprintf(num, sizeof(num), "%d. ", index);
                    b.bullet = num;
                }
                else
                {
                    b.bullet = "\xE2\x80\xA2 "; // UTF-8 bullet •
                }
                b.runs = runs;
                blocks.push_back(b);
            }
            index++;

            for (size_t i = 0; i < nested_lists.size(); i++)
            {
                bool sub_ord = (to_lower_ascii((const char *)nested_lists[i]->name) == "ol");
                handle_list(nested_lists[i], sub_ord, depth + 1);
            }
        }
    }

    void walk_blocks(xmlNode *node)
    {
        for (xmlNode *cur = node; cur != NULL; cur = cur->next)
        {
            if (cur->type != XML_ELEMENT_NODE) continue;

            std::string tag = to_lower_ascii((const char *)cur->name);
            std::string cls = get_attr(cur, "class");

            if (tag == "script" || tag == "style" || tag == "noscript" ||
                tag == "svg" || tag == "audio" || tag == "video" ||
                tag == "form" || tag == "input" || tag == "button")
                continue;

            if (has_any_skip_class(cls))
                continue;

            // Skip huge reflists cleanly (keep a short note or skip clutter)
            if (has_class(cls, "reflist") || has_class(cls, "mw-references-wrap") ||
                has_class(cls, "refbegin"))
            {
                DocBlock b;
                b.type = BLOCK_NOTE;
                append_run(b.runs, "[References omitted for e-ink readability]", STYLE_ITALIC, "", "");
                blocks.push_back(b);
                continue;
            }

            if (tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "h5")
            {
                int lvl = tag[1] - '1';
                if (lvl < 1) lvl = 1;
                if (lvl > 4) lvl = 4;
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_BOLD, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_HEADING;
                    b.level = lvl;
                    b.anchor = find_heading_anchor(cur);
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "figure" || has_class(cls, "thumb") || has_class(cls, "tmulti"))
            {
                handle_figure_or_thumb(cur);
                continue;
            }

            if (tag == "table")
            {
                handle_table(cur);
                continue;
            }

            if (tag == "p")
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_REGULAR, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_PARAGRAPH;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "ul" || tag == "ol")
            {
                handle_list(cur, tag == "ol", 0);
                continue;
            }

            if (tag == "dl")
            {
                for (xmlNode *ch = cur->children; ch != NULL; ch = ch->next)
                {
                    if (ch->type != XML_ELEMENT_NODE) continue;
                    std::string ctag = to_lower_ascii((const char *)ch->name);
                    if (ctag == "dt" || ctag == "dd")
                    {
                        std::vector<TextRun> runs;
                        extract_inline(ch->children, runs,
                                       ctag == "dt" ? STYLE_BOLD : STYLE_REGULAR, "", "");
                        normalize_runs(runs);
                        if (!runs.empty())
                        {
                            DocBlock b;
                            b.type = (ctag == "dd") ? BLOCK_LIST_ITEM : BLOCK_PARAGRAPH;
                            b.level = (ctag == "dd") ? 1 : 0;
                            b.runs = runs;
                            blocks.push_back(b);
                        }
                    }
                }
                continue;
            }

            if (tag == "blockquote")
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_ITALIC, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_QUOTE;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "pre")
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_MONO, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_PRE;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            if (tag == "div" && (has_class(cls, "hatnote") || has_class(cls, "dablink")))
            {
                std::vector<TextRun> runs;
                extract_inline(cur->children, runs, STYLE_ITALIC, "", "");
                normalize_runs(runs);
                if (!runs.empty())
                {
                    DocBlock b;
                    b.type = BLOCK_NOTE;
                    b.runs = runs;
                    blocks.push_back(b);
                }
                continue;
            }

            // Default container (div, section, span, main, body, html, etc.): recurse
            if (cur->children)
                walk_blocks(cur->children);
        }
    }
};
} // namespace

void parse_wikipedia_article(const WikiArticleRaw &raw, ParsedArticle &out)
{
    out = ParsedArticle();
    out.lang = raw.lang;
    out.title = raw.title;
    out.display_title = raw.display_title.empty() ? raw.title : raw.display_title;
    out.sections = raw.sections;
    out.langlinks = raw.langlinks;

    if (raw.html.empty())
        return;

    std::string wrapped = "<html><head><meta charset=\"UTF-8\"></head><body>" + raw.html + "</body></html>";
    htmlDocPtr doc = htmlReadMemory(wrapped.c_str(), (int)wrapped.size(), "https://wikipedia.org/", "UTF-8",
                                    HTML_PARSE_RECOVER | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING);
    if (!doc)
        return;

    xmlNode *root = xmlDocGetRootElement(doc);
    ParseCtx ctx;
    if (root)
        ctx.walk_blocks(root);

    xmlFreeDoc(doc);
    out.blocks.swap(ctx.blocks);
    out.groups.swap(ctx.groups);
}
