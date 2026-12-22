#ifndef PAGE_H
#define PAGE_H

#include <stdbool.h>
#include <stdint.h>

/* The text of one web page, already broken into lines. Only one page is kept in memory. */
#define PAGE_LINE_H 11
#define PAGE_INDENT 8 /* Pixels per level. */

/* The first byte of each line is a style. The text follows it. */
#define LINE_STYLE  0x40 /* Always set, so that the byte is never 0. */
#define LINE_BOLD   0x01
#define LINE_IN_LINK 0x02 /* Starts inside the link of an earlier line. */
#define LINE_INDENT(style) (((style) >> 2) & 3)

/* These mark links in the text. */
#define LINK_START '\x0e'
#define LINK_END   '\x0f'

void page_clear(void);
void page_put(char c);          /* Joins spaces and wraps lines. */
void page_break(bool gap);      /* Ends the line. gap leaves an empty line before the next text. */
void page_br(void);
void page_bullet(void);
void page_set_bold(bool bold);  /* Bold and indent apply to whole lines, so call page_break() first. */
void page_set_pre(bool pre);    /* Keeps spaces and line ends. */
int page_indent(int change);     /* Returns the new level. */
void page_image(int w, int h);  /* Leaves empty lines for an image, and adds it to images.c. */
void page_link(const char *href);
void page_link_end(void);       /* Removes the link if it has no text. */
bool page_link_is_empty(void);  /* Inside a link without text so far. */

bool page_full(void);
int page_lines(void);           /* 0 if there is no text. */
const char *page_line(int line);
int page_links(void);
int page_link_line(int link);
const char *page_link_href(int link);

#endif
