#ifndef PAGE_H
#define PAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The text of one web page, already broken into lines. Only one page is kept in memory. */
#define PAGE_LINE_H 10 /* LINE_H in tools/layout.js */
#define PAGE_INDENT 8 /* Pixels per level. */

/* The first byte of each line is a style. The text follows it. */
#define LINE_STYLE  0x40 /* Set except in headings. Those are bold, so the byte is never 0. */
#define LINE_BOLD   0x01
#define LINE_IN_LINK 0x02 /* Starts inside the link of an earlier line. */
#define LINE_INDENT(style) (((style) >> 2) & 3)
#define LINE_DIM    0x10 /* Captions */
#define LINE_RULE   0x20 /* A divider below the text, or through the middle of an empty line. */
#define LINE_QUOTE  0x80

/* The text after this and one more byte starts at a column of a table. */
#define COLUMN '\x04'
#define COLUMN_X(byte) (((byte) - 33) * 4)

/* These mark links in the text. */
#define LINK_START '\x0e'
#define LINK_END   '\x0f'

/* Fields and buttons are links too. Instead of an address they have parts, each with one of these before it. */
enum { PART_VALUE = 1, PART_NUMBER, PART_TYPE, PART_LABEL, PART_OPTIONS, PART_GROUP, PART_WIDTH, PART_CHANGED, PART_END };
#define FIELD_TEXT   't' /* The first letter of the type. */
#define FIELD_CHECK  'c'
#define FIELD_RADIO  'r'
#define FIELD_SELECT 's'
#define FIELD_BUTTON 'b'
#define FIELD_BOX  '\x0c' /* Stands for a text field or select, which take two lines. */
#define BUTTON_PAD '\x0b' /* Space at both ends of a button. */

#ifdef NETCE_APP
bool page_init(void); /* Call first. Returns false if there is not enough memory. */
#endif
void page_clear(void);
void page_put(char c);          /* Joins spaces and wraps lines. */
size_t page_put_run(const char *data, size_t len); /* Adds what needs no special care, and returns its length. */
void page_break(bool gap);      /* Ends the line. gap leaves an empty line before the next text. */
void page_br(void);
void page_rule(void);           /* Below the current line if it has text. Ends the line. */
void page_column(int x);        /* The next text starts here, and wraps to here until page_break(). */
void page_row(void);            /* Ends the line, also if it is empty. */
void page_bullet(void);
void page_set_bold(bool bold);  /* Bold and indent apply to whole lines, so call page_break() first. */
void page_set_heading(bool heading); /* Bold, and found by page_heading(). */
void page_set_dim(bool dim);
void page_set_quote(bool quote);
void page_set_pre(bool pre);    /* Keeps spaces and line ends. */
int page_indent(int change);     /* Returns the new level. */
/* Adds an image to images.c, and leaves empty lines for it. With an x above 0, it leaves none, and x - 1 is its place. */
void page_image(int w, int h, int x);
void page_link(const char *href);
void page_link_end(void);       /* Removes the link if it has no text. */
bool page_link_is_empty(void);  /* Inside a link without text so far. */

bool page_line_is_empty(void);
bool page_full(void);
int page_lines(void);           /* 0 if there is no text. */
const char *page_line(int line);
int page_heading(int line, int dir); /* The next heading below this line, or above it with dir -1. -1 if there is none. */

typedef struct {
    int line, start, length; /* Bytes of the line. A match can go on in the next one. */
    int number, count;       /* Which one of how many. 0 of 0 if there is none. */
} PageMatch;

/* Finds the next match after this one, or before it with dir -1. Goes on at the other end of the page.
 * Ignores case. A space also matches the end of a line. */
void page_find(const char *words, int dir, PageMatch *match);

int page_links(void);
int page_link_line(int link);
const char *page_link_href(int link);
bool page_link_same(int a, int b);  /* Links close to each other with the same address, such as the lines of one link. */
bool page_link_repeats(int link);   /* The same as an earlier one. */

/* With a width, the field takes no line of its own. parts must have at least a number and a value. Buttons use page_link() and page_link_end() instead. */
void page_field(const char *parts);
bool page_has_fields(void);     /* Or buttons. */
char page_field_type(int link); /* 0 for a normal link. */
/* Copies at most MAX_URL_LEN - 1 characters. Returns the length of the whole part, or -1 if there is none. The
 * value of a changed select is '0' plus the option's index, as one character. PART_CHANGED gives only changed values. */
int page_field_get(int link, char part, char *out);
bool page_field_set(int link, const char *value); /* Returns false if there is not enough memory. */
void page_field_text(int link, char *out);        /* What a text field or select shows. */
bool page_field_is_on(int link);                  /* A checkbox or radio button. */
void page_field_toggle(int link);                 /* Turns off the other radio buttons of the group. */
void page_field_choose(int link, int step);       /* Another option of a select. Stops at both ends. */

char lower(char c);

#endif
