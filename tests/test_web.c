/* PC test for url.c, http.c, html.c, page.c, images.c and web.c. See "Test" in DEVELOPING.md for the command. */
#undef NDEBUG
#include <assert.h>
#include <fileioc.h>
#include <graphx.h>
#include <keypadc.h>
#include <lwip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "browser_state.h"
#include "config.h"
#include "font.h"
#include "html.h"
#include "http.h"
#include "images.h"
#include "page.h"
#include "unpack.h"
#include "url.h"
#include "web.h"

int font_char_width(char c, bool bold) { return c ? 6 + bold : 0; }

/* No saved data. */
uint8_t ti_Open(const char *name, const char *mode) { (void)name; (void)mode; return 0; }
int ti_Close(uint8_t h) { return h; }
size_t ti_Write(const void *d, size_t s, size_t c, uint8_t h) { (void)d; (void)s; (void)c; (void)h; return 0; }
size_t ti_Read(void *d, size_t s, size_t c, uint8_t h) { (void)d; (void)s; (void)c; (void)h; return 0; }
int ti_Delete(const char *name) { (void)name; return 0; }
uint8_t ti_Rename(const char *a, const char *b) { (void)a; (void)b; return 1; }

uint16_t gfx_palette[256];
uint8_t gfx_vbuffer[240][320];
void gfx_SetDrawScreen(void) {}
void gfx_SetDrawBuffer(void) {}
static int boxes;
void gfx_SetColor(uint8_t color) { (void)color; }
void gfx_FillRectangle(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; boxes++; }
/* The same as copy.s and image.s. */
void copy_forward(void *dst, const void *src, size_t n) {
    for (size_t i = 0; i < n; i++) ((char *)dst)[i] = ((const char *)src)[i];
}

void image_draw(uint8_t *dst, const uint8_t *src, uint8_t pairs, uint8_t rows, uint8_t color, int skip) {
    for (; rows--; dst += skip)
        for (int i = 0; i < pairs; i++, src++) {
            *dst++ = color | *src >> 4;
            *dst++ = color | (*src & 15);
        }
}

/* A network with one scripted answer per address. */
bool lwip_installed = true;
struct lwip_socket { char host[80]; const char *answer; size_t pos, len; lwip_status_t status; bool secure; };
static struct { const char *start, *answer; size_t len; } sites[4]; /* start: "s host GET /path " with s for TLS. len: 0 for text */
static struct lwip_socket the_socket;
static bool socket_open, link_up = true, keep_open;
static uint32_t now;
static int stops, connections;
static size_t piece = 7;
static char last_request[600];

static struct lwip_traceback_entry trace[8];
static uint8_t trace_count;
static lwip_error_t socket_error = LWIP_ERR_DNS;
const struct lwip_traceback_entry *lwip_get_traceback(uint8_t *count) { *count = trace_count; return trace; }
static bool no_address, on_bridge = true, helper_runs, helper_hangs;
static int helper_tries;
uint8_t kb_EnableInt = 1, kb_IntAcknowledge, kb_IntStatus, kb_mode, keypad_rows = 0xFF;
uint8_t kb_AnyKey(void) { return 0; }
static bool clear_at_start;
bool lwip_start(void) {
    assert(kb_mode == MODE_1_INDISCRIMINATE && kb_EnableInt == KB_MODE_1_PRESS && keypad_rows == kb_Clear);
    kb_IntStatus = clear_at_start ? KB_MODE_1_PRESS : 0;
    return true;
}
char *lwip_get_start_errstring(void) { return "?"; }
bool lwip_network_up(void) { return true; }
void lwip_stop(void) { assert(!socket_open); stops++; }
void lwip_service_events(void) { now += 5; }
uint32_t lwip_now_ms(void) { return now; }
bool lwip_default_netif_info(lwip_netif_info_t *info) {
    static const uint8_t bridge[4] = { 10, 84, 0, 1 };
    info->link_up = link_up;
    info->has_ipv4_gateway = true;
    memcpy(info->ipv4_gateway, bridge, 4);
    if (!on_bridge) info->ipv4_gateway[3] = 2;
    return true;
}
struct lwip_socket *lwip_socket_create(lwip_socket_type_t type, lwip_socket_bind_descriptor_t bind, const void *a, uint32_t t) {
    (void)bind; (void)a; (void)t;
    assert(!socket_open);
    socket_open = true;
    memset(&the_socket, 0, sizeof(the_socket));
    the_socket.secure = type == LWIP_SOCKET_ALTCP_TLS;
    return &the_socket;
}
lwip_error_t lwip_socket_destroy(struct lwip_socket *s) { assert(socket_open && s); socket_open = false; return LWIP_OK; }
lwip_error_t lwip_socket_connect(struct lwip_socket *s, const char *host, uint16_t port) {
    strcpy(s->host, host);
    if (port == 8084) {
        assert(!s->secure && strcmp(host, "10.84.0.1") == 0);
        helper_tries++;
        s->status = !link_up || no_address ? LWIP_STATUS_WAITING_SERVICES : helper_hangs ? LWIP_STATUS_CONNECTING : helper_runs ? LWIP_STATUS_CONNECTED : LWIP_STATUS_RESET;
        return LWIP_OK;
    }
    assert(port == (s->secure ? 443 : 80) || port == 8080);
    connections++;
    s->status = !link_up || no_address ? LWIP_STATUS_WAITING_SERVICES : strcmp(host, "missing.com") ? LWIP_STATUS_CONNECTED : LWIP_STATUS_ERROR;
    return LWIP_OK;
}
lwip_error_t lwip_socket_write(struct lwip_socket *s, const uint8_t *data, size_t len) {
    char key[800];
    if (s->pos && s->pos == s->len) s->answer = NULL, s->pos = 0; /* The next request on the same connection. */
    size_t start = s->answer ? strlen(last_request) : 0; /* A form comes after its headers. */
    assert(start + len < sizeof(last_request));
    memcpy(last_request + start, data, len);
    last_request[start + len] = '\0';
    if (start) return LWIP_OK;
    snprintf(key, sizeof(key), "%s %s %s", s->secure ? "s" : "-", s->host, last_request);
    for (int i = 0; i < 4; i++)
        if (sites[i].start && strncmp(key, sites[i].start, strlen(sites[i].start)) == 0) {
            s->answer = sites[i].answer;
            s->len = sites[i].len ? sites[i].len : strlen(s->answer);
        }
    assert(s->answer);
    return LWIP_OK;
}
size_t lwip_socket_read(struct lwip_socket *s, uint8_t *data, size_t len) {
    if (!s->answer) return 0;
    size_t left = s->len - s->pos;
    if (len > left) len = left;
    if (len > piece) len = piece;
    memcpy(data, s->answer + s->pos, len);
    s->pos += len;
    if (left == 0 && !keep_open && !strstr(last_request, "netce:images")) s->status = LWIP_STATUS_CLOSED;
    return len;
}
lwip_status_t lwip_socket_status(const struct lwip_socket *s) { return s->status; }
lwip_error_t lwip_socket_last_error(const struct lwip_socket *s) { (void)s; return socket_error; }

static void check_resolve(const char *base, const char *link, const char *expected) {
    char out[MAX_URL_LEN];
    bool ok = url_resolve(out, base, link);
    if (ok != (expected != NULL) || (ok && strcmp(out, expected) != 0)) {
        printf("%s + %s = %s, not %s\n", base, link, ok ? out : "(none)", expected ? expected : "(none)");
        exit(1);
    }
}

static void check_typed(const char *text, const char *expected) {
    char out[MAX_URL_LEN];
    assert(url_from_typed(out, text));
    if (strcmp(out, expected) != 0) {
        printf("%s = %s, not %s\n", text, out, expected);
        exit(1);
    }
}

static void test_typed(void) {
    check_typed("a.com/b?c", "a.com/b?c");
    check_typed("localhost:80", "localhost:80");
    check_typed("chrome://history", "chrome://history");
    check_typed("help", "help");
    check_typed("", "");
    check_typed("cat", "https://www.bing.com/search?q=cat");
    check_typed(" is a.com down?", "https://www.bing.com/search?q=is+a.com+down%3F");
    check_typed("tiplanet.org forum", "https://www.bing.com/search?q=tiplanet.org+forum");
    check_typed("1+1&2/3", "https://www.bing.com/search?q=1%2B1%262%2F3");

    /* The longest that fits, and one more. */
    char text[MAX_URL_LEN], out[MAX_URL_LEN];
    size_t most = 0;
    for (size_t n = 1; n < MAX_URL_LEN; n++) {
        memset(text, '?', n);
        text[n] = '\0';
        if (!url_from_typed(out, text)) break;
        assert(strlen(out) < MAX_URL_LEN);
        most = n;
    }
    assert(most >= 30 && most < 40);
}

static void test_url(void) {
    Url url;
    assert(url_split(&url, "https://a.com:8080/x?y") && url.secure && url.port == 8080);
    assert(strcmp(url.host, "a.com") == 0 && strcmp(url.path, "/x?y") == 0);
    assert(url_split(&url, "a.com") && !url.secure && url.port == 80 && url.path[0] == '\0');
    assert(!url_split(&url, "word") && !url_split(&url, "") && !url_split(&url, "http://"));
    assert(!url_split(&url, "a.com:0") && !url_split(&url, "a.com:70000") && !url_split(&url, "a.com:8x"));
    assert(!url_split(&url, "a.com:0000000000000000000000000000000000000000000000000000000000000080")); /* Too long for the request. */
    assert(!url_split(&url, "http://user@a.com/") && !url_split(&url, "a.com\r\nX: y"));

    const char *base = "https://a.com/dir/page.html?q=1";
    check_resolve(base, "other.html", "https://a.com/dir/other.html");
    check_resolve(base, "../up.html#part", "https://a.com/up.html");
    check_resolve(base, "../../../up", "https://a.com/up");
    check_resolve(base, "./a/./b/../c", "https://a.com/dir/a/c");
    check_resolve(base, "/root?a=../b", "https://a.com/root?a=../b");
    check_resolve(base, "?q=2", "https://a.com/dir/page.html?q=2");
    check_resolve(base, "//b.org/x", "https://b.org/x");
    check_resolve(base, "HTTP://b.org", "http://b.org");
    check_resolve(base, " a b\xC3\xA9 ", "https://a.com/dir/a%20b%C3%A9");
    check_resolve(base, "a\r\nb", "https://a.com/dir/ab");
    check_resolve("http://a.com:8080", "x", "http://a.com:8080/x");
    check_resolve("http://a.com?q", "x", "http://a.com/x");
    check_resolve(base, "#top", NULL);
    check_resolve(base, "mailto:a@b.c", NULL);
    check_resolve(base, "javascript:void(0)", NULL);
    char longer[200];
    memset(longer, 'a', sizeof(longer));
    longer[199] = '\0';
    check_resolve(base, longer, NULL);
}

/* Every split of the data must give the same body. */
static void check_http(const char *data, const char *body, bool done) {
    for (size_t size = 1; size <= strlen(data); size++) {
        HttpResponse http;
        char out[400] = "";
        http_init(&http);
        for (size_t i = 0; i < strlen(data); i += size) {
            char part[400] = "";
            strncpy(part, data + i, size);
            strncat(out, part, http_take(&http, part, strlen(part)));
        }
        assert(!http.failed && http.in_body);
        assert(strcmp(out, body) == 0);
        assert(http_closed(&http) == done);
    }
}

static void test_http(void) {
    check_http("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhelloextra", "hello", true);
    check_http("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nhello", "hello", false);
    check_http("HTTP/1.0 200 OK\nServer: x\n\nhello\r\n", "hello\r\n", true);
    check_http("HTTP/1.1 200 OK\r\ntransfer-encoding: Chunked\r\n\r\n5;x=1\r\nhello\r\n1\r\n!\r\n0\r\nT: 1\r\n\r\n", "hello!", true);
    check_http("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n", "hello", false);
    check_http("HTTP/1.1 103 Early\r\nLink: x\r\n\r\nHTTP/1.1 204 None\r\n\r\n", "", true);
    HttpResponse http;
    http_init(&http);
    char bad[] = "SSH-2.0-x\r\n";
    http_take(&http, bad, strlen(bad));
    assert(http.failed);
}

/* The page as text: lines end with "|", bold lines start with "*", indented ones with ">" and links are in []. */
static const char *page_text(void) {
    static char out[40000];
    char *o = out;
    for (int i = 0; i < page_lines(); i++) {
        const char *line = page_line(i);
        if (*line & LINE_BOLD) *o++ = '*';
        if (*line & LINE_DIM) *o++ = '%';
        if (*line & LINE_RULE) *o++ = '_';
        for (int n = LINE_INDENT(*line); n; n--) *o++ = '>';
        if (*line & LINE_QUOTE) *o++ = '"';
        if (*line & LINE_IN_LINK) *o++ = '~';
        while (*++line) {
            if (*line == COLUMN) {
                o += sprintf(o, "{%d}", COLUMN_X(*++line));
                continue;
            }
            *o++ = *line == LINK_START ? '[' : *line == LINK_END ? ']' : *line == GLYPH_DOT[0] ? '*' : *line;
        }
        *o++ = '|';
    }
    *o = '\0';
    return out;
}

static void check_html(const char *html, const char *expected) {
    for (size_t size = 1; size < 40; size++) {
        html_begin("http://a.com/", false);
        for (size_t i = 0; i < strlen(html); i += size) {
            size_t n = strlen(html + i);
            html_take(html + i, n < size ? n : size);
        }
        html_end();
        if (strcmp(page_text(), expected) != 0) {
            printf("%s\n got: %s\nwant: %s\n", html, page_text(), expected);
            exit(1);
        }
    }
}

static void test_html(void) {
    check_html("<!DOCTYPE html><html><head><title> My\n page </title><style>p > a {}</style></head><body><h1>Big</h1>"
               "<p>One  <b>two</b>\n three</p><p>Four</p></body></html>", "*_Big||One two three||Four|");
    assert(strcmp(html_title(), "My page ") == 0);
    check_html("a<br>b<br><br>c<br><br><br>d", "a|b||c||d|");
    check_html("<div>a</div><div>b</div><!-- <p>no</p> -- > -->c", "a|b|c|");
    check_html("<ul><li>a<li><p>b</p><ul><li>c</ul></ul>d", ">* a|>|>* b|>>|>>* c||d|");
    check_html("x<ul><li>a<ul><li>b</ul><li>c</ul>d", "x|>|>* a|>>* b|>* c||d|");
    check_html("x <a href='/y?a=1&amp;b=2'>link</a>, <a href=z>two</a>.", "x [link], [two].|");
    assert(page_links() == 2 && strcmp(page_link_href(0), "/y?a=1&b=2") == 0);
    check_html("<a href=x><h2>Title</h2></a><p>text", "*_[Title||text|");
    check_html("<a href='\xC3\xA9.html'>x</a>", "[x]|"); /* Not a field, although its first byte is negative. */
    assert(page_field_type(0) == 0 && !page_has_fields());
    /* 50 characters fit. The space after them does not, but the last word stays. */
    check_html("aaaaaaaaa bbbbbbbbb ccccccccc ddddddddd eeeeeeeeee ffff", "aaaaaaaaa bbbbbbbbb ccccccccc ddddddddd eeeeeeeeee|ffff|");
}

static void test_find(void) {
    check_html("<h2>One</h2><p>big <a href=x>Cat</a>s cat<p><b>no</b><h2>Two cats</h2>end",
               "*_One||big [Cat]s cat||no|*|*_Two cats|end|");
    assert(page_heading(-1, 1) == 0 && page_heading(0, 1) == 6 && page_heading(6, 1) == -1);
    assert(page_heading(6, -1) == 0 && page_heading(0, -1) == -1);
    PageMatch m = { 0 };
    const int lines[] = { 2, 2, 6, 2 };
    for (int i = 0; i < 4; i++) {
        page_find("CAT", 1, &m);
        assert(m.count == 3 && m.number == i % 3 + 1 && m.line == lines[i]);
    }
    page_find("cat", -1, &m); /* Around the start. */
    assert(m.number == 3);
    page_find("cat", -1, &m);
    assert(m.number == 2);
    m = (PageMatch){ 0 };
    page_find("big cats cat", 1, &m); /* Through a link. */
    assert(m.count == 1 && m.length == 14);
    page_find("two cats end", 1, &m); /* Into the next line. */
    assert(m.count == 1 && m.line == 6);
    page_find("ends", 1, &m); /* Not past the end of the page. */
    assert(m.count == 0 && m.number == 0);
}

static void test_html_details(void) {
    check_html("<a href='x'><img src=i alt='Logo'></a> <a href=y><img src=i></a> <a href=#z>part</a>", "[Logo] part|");
    assert(page_links() == 1);
    check_html("&lt;b&gt; &amp;&nbsp;x &eacute;&#233;&#xE9; \xC3\xA9 \xE9 \xE2\x80\x94 \xF0\x9F\x98\x80\xEF\x80\x81! AT&T & &unknown;", "<b> & x eee e e - ! AT&T & &unknown;|");
    check_html("<script>if (a</b) '</scrip>' <p></script >ok<SCRIPT>x</SCRIPT>!", "ok!|");
    check_html("1 < 2 <3 a<b class=\"x>y\" checked>c</b>", "1 < 2 <3 ac|");
    check_html("<pre>a\n  b\n\nc</pre>d", "a|  b||c||d|");
    check_html("<table><tr><td>a<td>b<tr><td>c</table>", "a b|c|");
    check_html("", "");
    html_begin("http://a.com/", true);
    html_take("<p>&amp;\r\n  x", 13);
    html_end();
    assert(strcmp(page_text(), "<p>&amp;|  x|") == 0);
}

static void test_structure(void) {
    check_html("<TR><netcehead><TD>Name</TD><TD x=60>Year</TD></TR><TR><TD>A <a href=x>b</a></TD><TD x=60><a href=y>2004</a></TD></TR>c",
               "*Name{60}Year|A [b]{60}[2004]|c|");
    /* The second column wraps to its own start, and moves down if the first one is too long. */
    check_html("<tr><td>a<td x=200>one two three four five six<br>seven</tr>b", "a{200}one two three|{200}four five six|{200}seven|b|");
    check_html("<tr><td>much too long for it<td x=40>x</tr>", "much too long for it|{40}x|");
    check_html("<tr><td>a<td x=300>b</tr>", "a b|");
    check_html("<tr><td>a<a href=x><td x=60>b</a></tr>", "a{60}[b]|");
    check_html("<figure>a<figcaption>b</figcaption></figure>c<hr>d<blockquote>e</blockquote>f", "a|%b||c|_|d|>|>\"e||f|");
}

/* As in tools/layout.js. */
static void test_placed(void) {
    check_html("<netceh>Head<TD x=60>x<netcerow><netcerow>a<TD x=100><a href=/b>b</a><netcerow><HR>c<netcerow>", "*Head{60}x||a{100}[b]|_|c|");
    check_html("Name <TD x=40><netcefield n=1 type=text value='v' wide=90><TD x=140>x<netcerow>y", "Name{40}[\f]{140}x|y|");
    char wide[MAX_URL_LEN];
    assert(page_field_get(0, PART_WIDTH, wide) == 2 && strcmp(wide, "90") == 0);

    images_clear();
    static const char html[] = "a<netceimg w=100 h=30 x=51>b<netcerow><netceimg w=20 h=10 x=1>c<netcerow><netceimg w=280 h=10 x=101>";
    html_begin("http://a.com/", false);
    html_take(html, sizeof(html) - 1);
    html_end();
    assert(strcmp(page_text(), "ab|c|") == 0);
    assert(images_count() == 3 && images_line(0) == 0 && images_x(0) == 50 && images_line(1) == 1 && images_x(1) == 0);
    assert(images_x(2) == 0); /* It would not fit there. */
    images_clear();

    /* The lines of a link share its address, but fields never do. */
    check_html("<a href=/one>a</a><netcerow><a href=/two>b</a><netcerow><a href=/one>c</a><netcebutton n=1>d</netcebutton><netcebutton n=1>e</netcebutton>",
               "[a]|[b]|[c][\vd\v][\ve\v]|");
    assert(page_links() == 5 && page_link_same(0, 2) && !page_link_same(0, 1) && !page_link_same(3, 4) && !page_link_same(0, 5));
    assert(page_link_repeats(2) && !page_link_repeats(0) && !page_link_repeats(1) && !page_link_repeats(4));
    assert(strcmp(page_link_href(1), "/two") == 0 && strcmp(page_link_href(2), "/one") == 0);
}

static const char *part_of(int link, char part) {
    static char out[MAX_URL_LEN];
    return page_field_get(link, part, out) < 0 ? NULL : out;
}

static const char *shown(int link) {
    static char out[MAX_URL_LEN];
    page_field_text(link, out);
    return out;
}

/* In page_text(), a field is "[\f]", a button's padding is "\v" and a checkbox is "\a". */
static void test_fields(void) {
    check_html("Find <netcefield n=3 type=text value=\"a &quot;b&quot; &amp;c\xC3\xA9 AT&T\" label='Search > all'>now", "Find|[\f]||now|");
    assert(page_links() == 1 && page_link_line(0) == 1 && page_field_type(0) == FIELD_TEXT && page_has_fields());
    assert(strcmp(shown(0), "a \"b\" &ce AT&T") == 0 && strcmp(part_of(0, PART_LABEL), "Search > all") == 0);
    assert(strcmp(part_of(0, PART_NUMBER), "3") == 0 && !part_of(0, PART_CHANGED) && !part_of(0, PART_OPTIONS));

    check_html("a <netcebutton n=9100>Go <b>now</b></netcebutton> <netcebutton n=5></netcebutton><a href=x>b</a>", "a [\vGo now\v] [b]|");
    assert(page_links() == 2 && page_field_type(0) == FIELD_BUTTON && page_field_type(1) == 0);
    assert(strcmp(part_of(0, PART_NUMBER), "9100") == 0 && !part_of(1, PART_NUMBER) && strcmp(page_link_href(1), "x") == 0);
    check_html("<p>x<p><netcefield n=1 type=check value=1 label=\"Keep me\">and<netcefield n=2 type=radio value=0>y", "x||[\a Keep me]\v and[\a]\v y|");
    check_html("<li><netcefield n=1 type=text value=''><netcefield n=2 type=select value=b opts='a|b'><p>x", "[\f]||[\f]||x|");

    /* Not complete, or an address that looks like a field. */
    check_html("<netcefield type=text value=a>x<netcefield n=1>y<netcefield><netcebutton>z</netcebutton>", "xyz|");
    html_begin("http://a.com/", false);
    html_take("<a href='\x02\x31\x01xyz'>x</a>", 23);
    html_end();
    assert(!page_has_fields());
}

static void test_field_values(void) {
    html_begin("http://a.com/", false);
    static const char html[] = "<a href=/first>1</a><netcefield n=1 type=text value=one label=L><a href=/mid>2</a>"
        "<netcefield n=2 type=select value=B label=Pick opts='A|B|B|&lt;C&gt;'><netcefield n=3 type=radio value=1 group=7>"
        "<netcefield n=4 type=radio value=0 group=7><netcefield n=5 type=radio value=1 group=8><netcefield n=6 type=check value=0>"
        "<netcefield n=7 type=select value=? opts=''><a href=/last>3</a>";
    html_take(html, sizeof(html) - 1);
    html_end();
    assert(page_links() == 10);
    char longest[MAX_URL_LEN];
    memset(longest, 'x', sizeof(longest) - 1);
    longest[sizeof(longest) - 1] = '\0';
    const char *const values[] = { "", "a", longest, "two words", "one" };
    for (int i = 0; i < 5; i++) {
        assert(page_field_set(1, values[i]) && strcmp(shown(1), values[i]) == 0);
        assert(strcmp(part_of(1, PART_CHANGED), values[i]) == 0 && strcmp(part_of(1, PART_LABEL), "L") == 0);
        assert(strcmp(page_link_href(0), "/first") == 0 && strcmp(page_link_href(2), "/mid") == 0);
        assert(strcmp(page_link_href(9), "/last") == 0 && strcmp(shown(3), "B") == 0);
    }
    page_field_choose(3, -1);
    assert(strcmp(shown(3), "A") == 0 && strcmp(part_of(3, PART_CHANGED), "0") == 0);
    page_field_choose(3, -1);
    for (int i = 0; i < 5; i++) page_field_choose(3, 1);
    assert(strcmp(shown(3), "<C>") == 0 && strcmp(part_of(3, PART_CHANGED), "3") == 0);
    page_field_toggle(5);
    assert(!page_field_is_on(4) && page_field_is_on(5) && page_field_is_on(6) && !part_of(6, PART_CHANGED));
    page_field_toggle(7);
    assert(page_field_is_on(7));
    page_field_toggle(7);
    assert(!page_field_is_on(7));
    page_field_choose(8, 1); /* Its value is not one of the options. */
    page_field_choose(8, 1);
    assert(strcmp(shown(8), "") == 0);

    /* A full page keeps room for typing, but not without end. */
    html_begin("http://a.com/", false);
    for (int i = 0; i < 3; i++) html_take("<netcefield n=1 type=text value=''>", 35);
    while (!page_full()) html_take("some words ", 11);
    html_end();
    assert(page_links() == 3 && page_field_set(0, longest) && page_field_set(2, "short"));
    assert(!page_field_set(1, longest) && strcmp(shown(1), "") == 0 && strcmp(shown(0), longest) == 0);
}

/* Checks each line's width and each link's line in long, random pages. */
static void test_wrapping(void) {
    static const char *const parts[] = { "word ", "longerword ", "<a href=/l>", "<netcebutton n=1>", "</netcebutton>", "<netcefield n=1 type=text value=v>",
        "<netcefield n=1 type=check value=1 label='some label'>", "</a>", "<p>", "<br>", "<li>", "<h2>", "</h2>",
        "<ul>", "</ul>", "a", "verylongwordwithoutanyspacesthatmustbecutsomewherebecauseitdoesnotfitonasingleline", " ", "<pre>", "</pre>", "\n",
        "<td x=60>", "<td x=200>", "<td x=300>", "</tr>", "<hr>", "<figcaption>", "</figcaption>", "<blockquote>", "</blockquote>", "<netcehead>" };
    srand(1);
    for (int run = 0; run < 3000; run++) {
        html_begin("http://a.com/", false);
        for (int i = rand() % (run % 50 ? 200 : 6000); i > 0; i--) {
            const char *part = parts[rand() % (sizeof(parts) / sizeof(parts[0]))];
            html_take(part, strlen(part));
        }
        html_end();
        int link = 0;
        bool open = false;
        for (int i = 0; i < page_lines(); i++) {
            const char *line = page_line(i);
            int style = *line++, w = LINE_INDENT(style) * PAGE_INDENT;
            assert(style & (LINE_STYLE | LINE_BOLD));
            assert(open || !(style & LINE_IN_LINK));
            open = style & LINE_IN_LINK;
            for (; *line; line++) {
                if (*line == COLUMN) {
                    int x = LINE_INDENT(style) * PAGE_INDENT + COLUMN_X(*++line);
                    assert(x >= w);
                    w = x;
                } else if (*line == LINK_START) {
                    assert(!open && page_link_line(link++) == i);
                    open = true;
                    assert(line[1] && line[1] != LINK_END);
                } else if (*line == LINK_END) {
                    assert(open);
                    open = false;
                } else {
                    w += font_char_width(*line, style & LINE_BOLD);
                }
            }
            assert(w <= 304);
        }
        assert(link == page_links());
        for (int i = 0; i < link; i++) assert(strcmp(page_link_href(i), "/l") == 0 || strcmp(part_of(i, PART_NUMBER), "1") == 0);
    }
}

/* Text that arrives at once takes a faster way than single characters. The page must be the same. */
static void test_runs(void) {
    static const char *const parts[] = { "word", " ", "  ", "\n", "longerword ", "\x7f", "\xc3\xa9", "&amp;", "<a href=/l>", "</a>", "<br>", "<h3>",
        "</h3>", "<td x=60>", "<pre>", "</pre>", "<li>", "<b>" };
    static char html[60000], one[40000];
    srand(1);
    for (int run = 0; run < 1000; run++) {
        size_t len = 0;
        for (int i = rand() % (run % 50 ? 200 : 9000); i > 0; i--)
            len += (size_t)sprintf(html + len, "%s", parts[rand() % (rand() % 3 ? 5 : sizeof(parts) / sizeof(parts[0]))]);
        html_begin("http://a.com/", false);
        for (size_t i = 0; i < len; i++) html_take(html + i, 1);
        html_end();
        strcpy(one, page_text());
        html_begin("http://a.com/", false);
        html_take(html, len);
        html_end();
        assert(strcmp(one, page_text()) == 0);
    }
}

static BrowserState state;

static void run(int passes) {
    while (passes--) {
        state.needs_redraw = state.page_changed = false; /* As if drawn. */
        web_update(&state);
    }
}

static void test_load(void) {
    browser_state_init(&state);
    sites[0].start = "- a.com GET / HTTP/1.1\r\nHost: a.com\r\n";
    sites[0].answer = "HTTP/1.1 301 Moved\r\nLocation: https://www.a.com/start\r\nContent-Length: 3\r\n\r\nxyz";
    sites[1].start = "s www.a.com GET /start ";
    sites[1].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<title>A page</title>Hello <a href=next>next</a>";
    sites[2].start = "s www.a.com GET /next ";
    sites[2].answer = "HTTP/1.1 404 Not Found\r\nContent-Type: text/html\r\nContent-Length: 6\r\n\r\nNo one";
    browser_navigate(&state, "a.com");
    assert(state.page_type == PAGE_WEB && web_loading() && !socket_open);
    state.page_changed = false; /* Drawn, but an animation goes on, which starting lwIP-CE would stop. */
    web_update(&state);
    assert(web_loading() && !socket_open);
    run(100);
    assert(!web_loading() && !web_error() && !socket_open);
    assert(strcmp(page_text(), "Hello [next]|") == 0);
    assert(strcmp(state.tab->url, "https://www.a.com/start") == 0 && strcmp(state.tab->title, "A page") == 0);
    assert(state.tab->history_count == 1 && strcmp(state.tab->history[0], state.tab->url) == 0);

    assert(browser_link_count(&state) == 1);
    browser_navigate(&state, browser_link_url(&state, 0));
    run(100);
    assert(strcmp(page_text(), "No one|") == 0 && strcmp(state.status_msg, "Error 404") == 0);
    assert(state.tab->history_count == 2);

    /* A page stays in memory while built-in pages are shown. */
    int before = connections;
    browser_navigate(&state, "about:help");
    browser_go_back(&state);
    run(10);
    assert(connections == before && !web_error() && page_lines() == 1);
    browser_go_back(&state);
    run(100);
    assert(connections == before + 1 && strcmp(page_text(), "Hello [next]|") == 0);

    /* Leaving stops the load. */
    web_reload(&state);
    run(2);
    assert(socket_open);
    browser_go_home(&state);
    assert(!socket_open && !web_loading());

    /* An address inside another one. */
    sites[3].start = "- ";
    sites[3].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\nx";
    browser_navigate(&state, "web.archive.org/web/2020/http://example.com/");
    run(100);
    assert(strcmp(state.tab->url, "http://web.archive.org/web/2020/http://example.com/") == 0);
    browser_navigate(&state, "a.com/login?next=https://b.org/x");
    run(100);
    assert(strcmp(state.tab->url, "http://a.com/login?next=https://b.org/x") == 0);
}

static void test_helper(void) {
    int direct = connections;
    sites[3].start = "- 10.84.0.1 GET https://www.a.com/start HTTP/1.1\r\nHost: www.a.com\r\n";
    sites[3].answer = "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\nContent-Length: 6\r\n\r\nHelped";
    helper_runs = true;
    browser_navigate(&state, "https://www.a.com/start");
    run(100);
    assert(connections == direct && strcmp(page_text(), "Helped|") == 0);
    assert(strcmp(state.tab->url, "https://www.a.com/start") == 0);

    on_bridge = false; /* Whoever has the address there gets no request. */
    web_reload(&state);
    run(100);
    assert(connections == direct + 1 && strcmp(page_text(), "Hello [next]|") == 0);
    on_bridge = true;
    helper_hangs = true;
    web_reload(&state);
    run(2000);
    assert(connections == direct + 2 && strcmp(page_text(), "Hello [next]|") == 0);
    helper_runs = helper_hangs = false;
    assert(helper_tries > 3);
}

static void check_error(const char *url, const char *error) {
    browser_navigate(&state, url);
    run(6000);
    assert(!web_loading() && !socket_open);
    if (!web_error() || strcmp(web_error(), error) != 0) {
        printf("%s: %s, not %s\n", url, web_error() ? web_error() : "(none)", error);
        exit(1);
    }
}

static void test_errors(void) {
    sites[0].start = "- a.com GET /";
    check_error("word", "This is not a web address");
    check_error("missing.com", "Site not found");
    socket_error = LWIP_ERR_CONNECT;
    check_error("http://missing.com/2", "Could not connect");
    check_error("https://missing.com/3", "No secure connection");
    const struct lwip_traceback_entry errors[] = { /* Newest first */
        { LWIP_DBG_MOD_LWIP, LWIP_EV_ERROR, 0, 0, 0 },
        { LWIP_DBG_MOD_TLS, LWIP_EV_ERROR, LWIP_FILE_TLS, 99, 0 },
        { LWIP_DBG_MOD_TLS, LWIP_EV_ERROR, LWIP_FILE_HANDSHAKE, 1463, 0x65 },
        { LWIP_DBG_MOD_TLS, LWIP_EV_WARN, LWIP_FILE_HANDSHAKE, 12, 0x03 },
        { LWIP_DBG_MOD_LWIP, LWIP_EV_ERROR, 0, 0, 0 },
        { LWIP_DBG_MOD_TLS, LWIP_EV_ERROR, LWIP_FILE_HANDSHAKE, 5, 0 } /* An earlier connection */
    };
    memcpy(trace, errors, sizeof(errors));
    trace_count = 6;
    check_error("https://missing.com/4", "Site's certificate is not trusted (2:1463)");
    trace[2].extra = 0x03;
    trace[2].line = 2118;
    trace_count = 3;
    check_error("https://missing.com/5", "Certificate date: check the clock (2:2118)");
    trace[2].extra = 0;
    check_error("https://missing.com/6", "No secure connection (2:2118)");
    trace_count = 1;
    check_error("https://missing.com/7", "No secure connection");
    sites[0].answer = "HTTP/1.1 302 Found\r\nLocation: /again\r\n\r\n";
    check_error("a.com/1", "Too many redirects");
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\n\r\nx";
    check_error("a.com/2", "NetCE can't show this type of file");
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Encoding: gzip\r\n\r\nx";
    check_error("a.com/3", "NetCE can't show this type of file");
    sites[0].answer = "junk\r\n";
    check_error("a.com/4", "The answer is not a web page");
    sites[0].answer = "HTTP/1.1 500 Bad\r\nContent-Type: text/html\r\nContent-Length: 0\r\n\r\n";
    check_error("a.com/5", "Error 500");
    sites[0].answer = "";
    check_error("a.com/6", "The site did not answer");
    keep_open = true;
    check_error("a.com/7", "The site did not answer");
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\npart";
    browser_navigate(&state, "a.com/8");
    run(6000);
    assert(!web_loading() && !web_error() && strcmp(state.status_msg, "The connection was lost") == 0);
    browser_navigate(&state, "a.com/9");
    run(20);
    assert(web_loading());
    web_stop(&state);
    assert(!web_loading() && strcmp(page_text(), "part|") == 0);
    keep_open = false;
    link_up = false;
    check_error("a.com/10", "No network: check the cable and the bridge");
    link_up = true;
    no_address = true;
    uint32_t before = now;
    check_error("https://a.com/11", "No network: check the cable and the bridge");
    assert(now - before < 60000);
    no_address = false;

    /* A restored page waits for the user. */
    browser_navigate(&state, "a.com/12");
    web_hold(&state);
    int tries = helper_tries;
    run(100);
    assert(web_held() && !web_loading() && !web_error() && state.loading_target == 0 && helper_tries == tries);
    web_reload(&state);
    assert(!web_held() && web_loading());
    run(6000);
    assert(helper_tries == tries + 1);

    /* A page that is too long is cut off. */
    static char big[60000] = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n";
    while (strlen(big) < sizeof(big) - 100) strcat(big, "some words <a href=/x>and a link</a> ");
    sites[0].answer = big;
    piece = 512;
    browser_navigate(&state, "a.com/11");
    run(1000);
    assert(!web_error() && page_full() && page_lines() > 50 && page_links() > 50);
    assert(strcmp(state.status_msg, "Long page: the end is cut off") == 0);
    web_quit();
    assert(stops == 1);
}

/* Two images: 4 x 3 pixels, and 2 x 2 whose rows are the same. */
#define COLORS "0123456789abcdef0123456789abcdef"
static const char image_data[] = COLORS "\x01\x12\x34\x81\x02\x00" COLORS "\x01\x56\x56";

static bool is_loaded(int image) {
    int before = boxes, frame = images_selected();
    images_select(-1); /* The frame has boxes too. */
    images_draw(image, 0, 0, 0, 240);
    images_select(frame);
    return boxes == before;
}

static bool redraw;

static int loaded_images(void) {
    int n = 0;
    for (int i = 0; i < images_count(); i++) n += is_loaded(i);
    return n;
}

/* Loads everything that is wanted, as web.c does. Returns how many images that were. */
static int load_wanted(int scroll_y, int w) {
    static uint8_t data[32 + 3 * 200];
    int n = 0;
    for (int image; (image = images_want(scroll_y, &redraw)) >= 0; n++) {
        assert(!is_loaded(image) && images_begin(image) && n < 100);
        /* 1 byte, and then the same one for the rest of w x 120. */
        size_t size = 34;
        memset(data, 0, sizeof(data));
        for (int left = w / 2 * 120 - 1; left > 0; size += 3) {
            int part = left > 130 ? 130 : left;
            if (left - part > 0 && left - part < 3) part -= 3;
            data[size] = (uint8_t)(part + 125);
            data[size + 1] = 1;
            left -= part;
        }
        assert(images_take(data, size) == 1 && is_loaded(image));
    }
    return n;
}

static void test_culling(void) {
    images_clear();
    for (int i = 0; i < 6; i++) { /* There is memory for three. */
        assert(images_add(130, 120) == i);
        images_place(i, i * 22, 0); /* 220 pixels apart, starting at 8. */
    }
    assert(load_wanted(0, 130) == 2 && is_loaded(0) && is_loaded(1) && images_want(0, &redraw) == -1);
    assert(images_is_visible(0) && !images_is_visible(1));
    assert(load_wanted(440, 130) > 0 && is_loaded(1) && is_loaded(2) && is_loaded(3) && loaded_images() == 3);
    assert(load_wanted(1000, 130) > 0 && is_loaded(5) && !is_loaded(2) && loaded_images() == 3);
    assert(load_wanted(0, 130) == 2 && is_loaded(0) && is_loaded(1));

    /* Two images are visible, with memory for one: the one that is less hidden is loaded. */
    images_clear();
    for (int i = 0; i < 3; i++) images_add(280, 120), images_place(i, i * 13, 0);
    assert(load_wanted(0, 280) == 1 && is_loaded(0) && !is_loaded(1) && images_is_visible(1));
    redraw = false;
    assert(load_wanted(20, 280) == 0 && load_wanted(70, 280) == 1 && !is_loaded(0) && is_loaded(1) && images_is_visible(0) && redraw);
    redraw = false;
    assert(load_wanted(30, 280) == 1 && is_loaded(0) && load_wanted(140, 280) == 1 && is_loaded(1) && load_wanted(1000, 280) == 0);

    /* All positions, both ways: no picture is missing on the screen. */
    images_clear();
    for (int i = 0; i < MAX_IMAGES; i++) images_add(130, 120), images_place(i, i * 13, 0);
    for (int y = 0; y < 2 * MAX_IMAGES * 130; y += 7) {
        int scroll_y = y < MAX_IMAGES * 130 ? y : 2 * MAX_IMAGES * 130 - y;
        load_wanted(scroll_y, 130);
        for (int i = 0; i < MAX_IMAGES; i++) assert(is_loaded(i) || !images_is_visible(i));
        assert(loaded_images() <= 3);
    }

    /* Many small ones: only 13 have colors. */
    images_clear();
    for (int i = 0; i < MAX_IMAGES; i++) images_add(20, 120), images_place(i, 0, 0);
    assert(load_wanted(0, 20) == 13 && loaded_images() == 13);
    images_clear();

    /* An image without room is tried again after scrolling, but not before. One that failed is not. */
    for (int i = 0; i < 12; i++) images_add(20, 120), images_place(i, 0, 0);
    assert(load_wanted(0, 20) == 12);
    images_add(20, 120), images_place(12, 0, 0);
    images_add(20, 120), images_place(13, 30, 0);
    assert(images_want(0, &redraw) == 12 && images_begin(12) && !images_begin(13));
    images_stop(true); /* Now there is room. */
    assert(images_want(0, &redraw) == -1 && images_want(10, &redraw) == 13 && images_want(0, &redraw) == 13);
    images_clear();
    assert(images_count() == 0);
}

#define FIRST_LEN 38 /* image_data has two images. */

static const char *image_answer(int image) {
    static char answers[2][200];
    const size_t size = image ? sizeof(image_data) - 1 - FIRST_LEN : FIRST_LEN;
    int head = sprintf(answers[image], "HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n", (int)size);
    memcpy(answers[image] + head, (const char *)image_data + (image ? FIRST_LEN : 0), size);
    sites[1 + image].start = image ? "- 10.84.0.1 GET netce:images/1 " : "- 10.84.0.1 GET netce:images/0 ";
    sites[1 + image].len = (size_t)head + size;
    return sites[1 + image].answer = answers[image];
}

static char unpacked[70000];
static size_t unpacked_len;
static void put_unpacked(const char *data, size_t len) {
    memcpy(unpacked + unpacked_len, data, len);
    unpacked_len += len;
}

static void test_unpack(void) {
    static char want[70000];
    static uint8_t packed[70000];
    srand(5);
    for (int round = 0; round < 60; round++) {
        size_t n = 0, size = 0, target = (size_t)(1 + rand() % 60000);
        while (n < target) {
            size_t len = (size_t)(rand() % 128 + 1), reach = n < UNPACK_REACH ? n : UNPACK_REACH;
            if (reach && rand() % 3) {
                size_t back = rand() % 4 ? (size_t)rand() % reach + 1 : rand() % 2 ? reach : 1;
                packed[size++] = (uint8_t)(len + 2 + 125);
                packed[size++] = (uint8_t)back;
                packed[size++] = (uint8_t)(back >> 8);
                for (len += 2; len; len--, n++) want[n] = want[n - back];
            } else {
                packed[size++] = (uint8_t)(len - 1);
                for (; len; len--) want[n++] = (char)(packed[size++] = (uint8_t)rand());
            }
        }
        unpacked_len = 0;
        assert(unpack_begin());
        for (size_t at = 0, part; at < size; at += part) {
            part = (size_t)(rand() % (round % 2 ? 4 : 512) + 1);
            if (part > size - at) part = size - at;
            assert(unpack_take(packed + at, part, put_unpacked));
        }
        assert(unpacked_len == n && memcmp(unpacked, want, n) == 0);
    }
    assert(unpack_begin() && !unpack_take((const uint8_t *)"\0a\x80\2\0", 5, put_unpacked)); /* Before the start. */
    assert(unpack_begin() && !unpack_take((const uint8_t *)"\0a\x80\0\0", 5, put_unpacked));
    unpack_end();
    assert(!unpack_take((const uint8_t *)"\0a", 2, put_unpacked));

    /* A page from the helper. */
    static const char answer[] = "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\nContent-Encoding: netce\r\nContent-Length: 16\r\n\r\n"
                                 "\x06" "Hello, \x84\7\0" "\3bye!";
    memset(sites, 0, sizeof(sites));
    sites[0].start = "- 10.84.0.1 GET http://a.com/packed ";
    sites[0].answer = answer, sites[0].len = sizeof(answer) - 1;
    helper_runs = on_bridge = true;
    browser_navigate(&state, "a.com/packed");
    run(200);
    assert(!web_error() && strcmp(page_line(0) + 1, "Hello, Hello, bye!") == 0);
    assert(strstr(last_request, "Accept-Encoding: netce\r\n"));
    static char damaged[sizeof(answer)];
    memcpy(damaged, answer, sizeof(answer));
    damaged[sizeof(answer) - 1 - 7] = 9;
    sites[0].answer = damaged;
    web_reload(&state);
    run(200);
    assert(web_error() && strcmp(web_error(), "The page arrived damaged") == 0);
    helper_runs = false;
}

static void test_images(void) {
    static const uint8_t *data = (const uint8_t *)image_data;
    const size_t size = sizeof(image_data) - 1;
    static uint8_t bad[40];
    images_clear();
    assert(images_add(3, 2) == -1 && images_add(282, 2) == -1 && images_add(2, 121) == -1);
    assert(images_want(0, &redraw) == -1); /* No images. */
    assert(images_add(4, 3) == 0 && images_add(2, 2) == 1);
    images_place(0, 0, 0), images_place(1, 1, 0);
    assert(images_want(0, &redraw) == 0 && images_begin(0));
    for (size_t i = 0; i < FIRST_LEN; i++) assert(images_take(data + i, 1) == (i + 1 == FIRST_LEN));
    assert(images_want(0, &redraw) == 1 && images_begin(1) && !is_loaded(1) && images_take(data + FIRST_LEN, size - FIRST_LEN) == 1);
    assert(memcmp(&gfx_palette[48], COLORS, 32) == 0 && memcmp(&gfx_palette[64], COLORS, 32) == 0);
    assert(images_want(0, &redraw) == -1 && images_take(data, 1) == -1); /* Nothing is arriving. */

    boxes = 0;
    memset(gfx_vbuffer, 0, sizeof(gfx_vbuffer));
    images_draw(0, 10, 19, 20, 21); /* Only the middle row is visible. */
    assert(memcmp(&gfx_vbuffer[20][9], "\0\x31\x32\x33\x34", 6) == 0 && !gfx_vbuffer[19][10] && !gfx_vbuffer[21][10]);
    images_draw(0, 10, 21, 20, 21);
    images_draw(0, 10, 17, 20, 21);
    assert(!gfx_vbuffer[21][10] && boxes == 0);

    assert(images_colors() == (is_loaded(1) ? 32 : 16));

    /* Bad data: too long, and a repeat from before the start. A failed image is not wanted again. */
    images_clear();
    images_add(4, 3), images_add(2, 2);
    images_place(0, 0, 0), images_place(1, 1, 0);
    assert(images_want(0, &redraw) == 0 && images_begin(0) && images_take(data, 5) == 0);
    images_draw(0, 10, 19, 20, 21);
    assert(boxes == 1);
    images_stop(false);
    assert(loaded_images() == 0 && images_want(0, &redraw) == 0);
    memcpy(bad, COLORS, 32);
    bad[32] = 6;
    assert(images_begin(0) && images_take(bad, 33) == -1);
    images_stop(false);
    memcpy(bad + 32, "\x00\x12\x80\x02\x00", 5);
    assert(images_begin(0) && images_take(bad, 37) == -1);
    images_stop(true);
    assert(images_want(0, &redraw) == 1 && loaded_images() == 0);

    images_clear();
    for (int i = 0; i < MAX_IMAGES; i++) assert(images_add(2, 2) == i);
    assert(images_add(2, 2) == -1);
    images_clear();

    /* Through the helper: the text first, then the images. */
    memset(sites, 0, sizeof(sites));
    sites[0].start = "- 10.84.0.1 GET http://a.com/pic ";
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\nOne<netceimg w=4 h=23>two<netceimg w=2 h=2><p>x";
    image_answer(0), image_answer(1);
    helper_runs = on_bridge = true;
    piece = 7;
    browser_navigate(&state, "a.com/pic");
    run(400);
    assert(!web_loading() && !web_error() && images_count() == 2 && strstr(last_request, "netce:images/1"));
    assert(images_line(0) == 1 && strstr(page_line(4), "two") && images_line(1) == 5 && strstr(page_line(6), "x"));
    assert(!is_loaded(0) && is_loaded(1)); /* The first one is larger than its data. */

    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<netceimg w=4 h=3><netceimg w=2 h=2>x";
    web_reload(&state);
    int tries = helper_tries;
    run(400);
    assert(is_loaded(0) && is_loaded(1) && socket_open && helper_tries == tries + 2); /* One connection for all images. */
    the_socket.status = LWIP_STATUS_CLOSED;
    run(1);
    assert(!socket_open && is_loaded(0));
    state.tab->scroll_y = 20000; /* The next image is wanted after a pause, on a new connection. */
    images_add(2, 2), images_place(2, 20009 / PAGE_LINE_H, 0);
    sites[3] = sites[2];
    sites[3].start = "- 10.84.0.1 GET netce:images/2 ";
    run(5);
    assert(!socket_open);
    run(100);
    assert(strstr(last_request, "netce:images/2") && helper_tries == tries + 3);
    state.tab->scroll_y = 0;

    /* Stopping the text or an image stops all images, until the page loads again. */
    for (int in_text = 0; in_text < 2; in_text++) {
        web_reload(&state);
        while (in_text ? page_lines() == 0 : web_loading() || !strstr(last_request, "netce:images") || !the_socket.pos) run(1);
        assert(web_loading() == in_text && socket_open && web_stop(&state));
        assert(!web_loading() && !socket_open && state.loading_w == 0 && strcmp(state.status_msg, "Stopped") == 0);
        assert(!web_stop(&state));
        tries = helper_tries;
        run(400);
        assert(!socket_open && helper_tries == tries && loaded_images() == 0);
    }
    web_reload(&state);
    run(400);
    assert(is_loaded(0) && is_loaded(1));

    /* The first image follows the text at once, although the page before was scrolled and an animation goes on. */
    state.tab->scroll_y = 50;
    run(1);
    web_reload(&state);
    piece = 1;
    for (int i = 0; i < 400 && web_loading(); i++) state.page_changed = false, web_update(&state);
    assert(!web_loading() && state.needs_redraw && state.page_changed && !strstr(last_request, "netce:images"));
    state.page_changed = false;
    web_update(&state);
    assert(strstr(last_request, "netce:images/0"));
    piece = 7;

    /* An image that arrives after scrolling to it is drawn. */
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<netceimg w=4 h=3>x";
    web_reload(&state);
    while (web_loading() || !strstr(last_request, "netce:images/0") || the_socket.pos < 5) run(1);
    images_place(0, 30, 0); /* Below the screen, and wanted there. */
    state.tab->scroll_y = 200;
    bool drawn = false;
    for (int i = 0; i < 100; i++) run(1), drawn |= state.page_changed;
    assert(is_loaded(0) && drawn);
    state.tab->scroll_y = 0;
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<netceimg w=4 h=3><netceimg w=2 h=2>x";

    /* An image that the helper does not have. */
    sites[1].answer = "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    sites[1].len = 0;
    web_reload(&state);
    run(400);
    assert(!is_loaded(0) && is_loaded(1) && images_want(0, &redraw) == -1);
    image_answer(0);

    /* A link starts below its image. */
    sites[0].answer = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\nx <a href=/z><netceimg w=4 h=3><img alt=Image></a> y<netceimg w=2 h=2>";
    web_reload(&state);
    run(400);
    assert(page_links() == 1 && images_line(0) == 1 && page_link_line(0) == 2 && strstr(page_line(2), "Image"));

    /* The large view: 208 colors, a gray area, and the last pixel. The other images get their colors back. */
    enum { AREA = SCREEN_WIDTH * VIEWPORT_H };
    static char large[2400];
    int n = sprintf(large, "HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n", 416 + 2 + (AREA - 2 + 129) / 130 * 3 + 2);
    memset(large + n, 0x21, 416), n += 416;
    large[n++] = 0, large[n++] = 50;
    for (int left = AREA - 2, part; left > 0; left -= part) {
        part = left > 130 ? 130 : left;
        large[n++] = (char)(part + 125), large[n++] = 1, large[n++] = 0;
    }
    large[n++] = 0, large[n++] = 77;
    assert((AREA - 2) % 130 >= 3 && n <= (int)sizeof(large));
    sites[3].start = "- 10.84.0.1 GET netce:images/1/large ";
    sites[3].answer = large, sites[3].len = (size_t)n;
    uint16_t before = gfx_palette[48];
    assert(before != 0x2121 && images_next(0) == 0 && images_next(100) == 0);
    images_select(1);
    assert(images_next(0) == 0);
    web_open_image(&state);
    run(400);
    assert(state.focus == FOCUS_IMAGE && gfx_palette[48] == 0x2121 && gfx_palette[255] == 0x2121 && is_loaded(0) && is_loaded(1));
    assert(gfx_vbuffer[VIEWPORT_Y][0] == 50 && gfx_vbuffer[NAVBAR_Y - 1][318] == 50 && gfx_vbuffer[NAVBAR_Y - 1][319] == 77);
    assert(gfx_vbuffer[NAVBAR_Y][0] != 50 && gfx_vbuffer[VIEWPORT_Y - 1][319] != 50);
    /* It moves only when zoomed in, and zooms in four times. */
    last_request[0] = '\0';
    web_move_view(&state, "out");
    web_move_view(&state, "down");
    run(20);
    assert(!last_request[0]);
    static const char *const steps[] = { "in", "in", "in", "in", "in", "out", "down" };
    static const char *const asked[] = { "zoom1", "zoom2", "zoom3", "zoom4", "zoom4", "zoom3", "down" };
    for (int i = 0; i < 7; i++) {
        static char start[60];
        sprintf(start, "- 10.84.0.1 GET netce:images/%s/large ", asked[i]);
        sites[3].start = start;
        web_move_view(&state, steps[i]);
        run(400);
        assert(state.focus == FOCUS_IMAGE && strstr(last_request, asked[i]));
    }
    sites[3].start = "- 10.84.0.1 GET netce:images/1/large ";
    images_close_large(); /* As when the page is drawn again. */
    assert(gfx_palette[48] == before && gfx_vbuffer[NAVBAR_Y - 1][319] == COL_BG_PRIMARY);
    state.focus = FOCUS_VIEWPORT;

    web_open_image(&state); /* Closed while it arrives. */
    run(20);
    assert(state.focus == FOCUS_IMAGE && gfx_palette[48] == 0x2121);
    state.focus = FOCUS_VIEWPORT;
    images_close_large();
    run(100);
    assert(gfx_palette[48] == before && gfx_vbuffer[VIEWPORT_Y][0] == COL_BG_PRIMARY && !web_error());

    sites[3].answer = "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n", sites[3].len = 0;
    web_open_image(&state);
    run(100);
    assert(state.focus == FOCUS_VIEWPORT && strstr(state.status_msg, "This picture can't") && images_selected() == 1);
    images_close_large();

    /* Pictures of the page. */
    state.max_scroll_y = 200;
    state.tab->scroll_y = 100;
    sites[3].start = "- 10.84.0.1 GET netce:images/at50/large ";
    sites[3].answer = large, sites[3].len = (size_t)n;
    web_open_view(&state);
    run(400);
    assert(state.focus == FOCUS_IMAGE && gfx_vbuffer[VIEWPORT_Y][0] == 50);
    gfx_vbuffer[VIEWPORT_Y][0] = 99;
    sites[3].start = "- 10.84.0.1 GET netce:images/down/large ";
    web_move_view(&state, "down");
    run(20);
    web_move_view(&state, "down"); /* Again while it arrives. */
    run(400);
    assert(state.focus == FOCUS_IMAGE && gfx_vbuffer[VIEWPORT_Y][0] == 50 && gfx_vbuffer[NAVBAR_Y - 1][319] == 77);
    state.focus = FOCUS_VIEWPORT;
    images_close_large();
    assert(gfx_palette[48] == before);
    state.max_scroll_y = state.tab->scroll_y = 0;

    /* Another page while the images arrive. */
    web_reload(&state);
    while (!strstr(last_request, "netce:images")) run(1);
    browser_navigate(&state, "a.com/pic");
    assert(images_count() == 0 && images_selected() == -1);
    run(400);
    assert(images_count() == 2 && is_loaded(0) && is_loaded(1));
    web_reload(&state);
    assert(strcmp(web_error() ? web_error() : "", "") == 0);
    run(2);
    helper_runs = false;
    images_clear();
    web_quit();
    stops = 1;
}

#define OK_HTML "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n"

static void open_form(void) {
    browser_navigate(&state, "http://a.com/form");
    web_reload(&state);
    run(200);
    assert(page_links() == 5 && strcmp(state.tab->url, "http://a.com/form") == 0);
    page_field_set(0, "caf\x7f & 1+1=2");
    page_field_choose(1, 1);
    page_field_toggle(3);
}

static const char *body(void) {
    assert(strncmp(last_request, "POST netce:act HTTP/1.1\r\nHost: netce\r\n", 38) == 0 && strstr(last_request, "\r\nX-NetCE-Room: 24000\r\n"));
    const char *text = strstr(last_request, "\r\n\r\n") + 4;
    assert(atoi(strstr(last_request, "Content-Length: ") + 16) == (int)strlen(text));
    return text;
}

static void test_forms(void) {
    memset(sites, 0, sizeof(sites));
    sites[0].start = "- 10.84.0.1 GET http://a.com/form ";
    sites[0].answer = OK_HTML "\r\n<netcefield n=1 type=text value=''><netcefield n=2 type=select value=a opts='a|b'>"
        "<netcefield n=3 type=radio value=1 group=1><netcefield n=4 type=radio value=0 group=1><netcebutton n=300>Go</netcebutton>";
    sites[1].start = "- 10.84.0.1 POST netce:act ";
    sites[1].answer = OK_HTML "X-NetCE-Address: http://a.com/found?q=1#top\r\n\r\n<title>Found</title>Result";
    helper_runs = on_bridge = true;
    piece = 50;
    browser_new_tab(&state, "about:help");
    open_form();
    int entries = state.tab->history_count;
    web_submit(&state, 4);
    assert(web_loading() && page_links() == 5); /* The page stays until the answer. */
    web_submit(&state, 4);
    assert(strstr(state.status_msg, "Wait"));
    run(200);
    assert(strcmp(body(), "1=caf%7F+%26+1%2B1%3D2&2=1&4=1&go=300") == 0);
    assert(strcmp(page_text(), "Result|") == 0 && strcmp(state.tab->title, "Found") == 0 && !web_loading());
    assert(strcmp(state.tab->url, "http://a.com/found?q=1") == 0 && state.tab->history_count == entries + 1);

    /* Reload and Back only ask for the address. */
    sites[2].start = "- 10.84.0.1 GET http://a.com/found?q=1 ";
    sites[2].answer = OK_HTML "\r\nAgain";
    web_reload(&state);
    run(200);
    assert(strcmp(page_text(), "Again|") == 0);
    browser_go_back(&state);
    run(200);
    assert(page_links() == 5 && !part_of(0, PART_CHANGED));

    /* The same address, or none: no new history entry, and the scroll position stays. */
    static const char *const same[] = { OK_HTML "X-NetCE-Address: http://a.com/form\r\n\r\nSame", OK_HTML "\r\nSame" };
    for (int i = 0; i < 2; i++) {
        sites[1].answer = same[i];
        open_form();
        entries = state.tab->history_count;
        state.tab->scroll_y = 5;
        state.focus = FOCUS_FIELD; /* The user went on typing. */
        web_submit(&state, -1);
        run(200);
        assert(strcmp(strrchr(body(), '&'), "&go=0") == 0 && strcmp(page_text(), "Same|") == 0);
        assert(state.tab->history_count == entries && state.tab->scroll_y == 5 && state.focus == FOCUS_VIEWPORT);
    }

    /* Another part of the page starts at its top. */
    sites[1].answer = "HTTP/1.1 201 Created\r\nContent-Type: text/html\r\nX-NetCE-Address: http://a.com/form\r\n\r\nMore";
    open_form();
    state.tab->scroll_y = 5;
    state.tab->selected_link = 4;
    web_submit(&state, 4);
    run(200);
    assert(strcmp(page_text(), "More|") == 0 && state.tab->scroll_y == 0 && state.tab->selected_link == 0);

    /* Expired: loads the page again, without the form. */
    sites[1].answer = "HTTP/1.1 410 Gone\r\nContent-Type: text/plain\r\n\r\nx";
    open_form();
    web_submit(&state, 4);
    run(400);
    assert(strstr(last_request, "GET http://a.com/form ") && page_links() == 5 && !part_of(0, PART_CHANGED));
    assert(strcmp(state.status_msg, "The page had expired") == 0);

    /* Without an answer the text is not lost, and nothing is sent again. */
    sites[1].answer = "";
    open_form();
    web_submit(&state, 4);
    run(400);
    assert(!web_loading() && !web_error() && strcmp(state.status_msg, "The site did not answer") == 0);
    assert(strcmp(part_of(0, PART_CHANGED), "caf\x7f & 1+1=2") == 0);
    web_submit(&state, 4);
    web_stop(&state);
    assert(!web_loading() && page_links() == 5 && strcmp(state.status_msg, "Stopped") == 0);
    images_add(2, 2), images_place(0, 50, 0); /* The helper may have those of the next page already. */
    state.tab->scroll_y = 500;
    int tries = helper_tries;
    run(100);
    assert(helper_tries == tries);
    int direct = connections;
    helper_runs = false;
    web_submit(&state, 4);
    run(400);
    assert(connections == direct && page_links() == 5 && strstr(state.status_msg, "Not sent: the helper"));
    helper_runs = true;

    /* Too much text for one form */
    char marks[MAX_URL_LEN];
    memset(marks, '%', sizeof(marks) - 1);
    marks[sizeof(marks) - 1] = '\0';
    sites[0].answer = OK_HTML "\r\n<netcefield n=9001 type=text value=''><netcefield n=9002 type=text value=''>";
    web_reload(&state);
    run(200);
    assert(page_field_set(0, marks) && page_field_set(1, marks));
    web_submit(&state, 1);
    assert(!web_loading() && strstr(state.status_msg, "Too much text"));
    helper_runs = false;
    web_reload(&state);
    web_stop(&state);
    assert(web_error());
    web_quit();
    assert(web_error() && !web_loading()); /* The page keeps its look while NetCE closes. */
    stops = 1;
}

/* CLEAR while lwIP-CE starts: no connection is made, and the next load works. */
static void test_clear_at_start(void) {
    int before = connections, tries = helper_tries;
    clear_at_start = true;
    check_error("a.com/1", "Stopped");
    assert(connections == before && helper_tries == tries && !socket_open);
    assert(kb_mode == MODE_0_IDLE && kb_EnableInt == 1 && keypad_rows == 0xFF);
    link_up = false; /* No site is scripted here. The second try gets as far as looking for the network. */
    check_error("a.com/1", "No network: check the cable and the bridge");
    assert(helper_tries == tries + 1);
    link_up = true;
    web_quit();
    clear_at_start = false;
    stops = 1;
}

static void test_not_installed(void) {
    lwip_installed = false;
    int before = connections;
    browser_navigate(&state, "https://tiplanet.org");
    assert(state.page_type == PAGE_TIPLANET && !web_loading());
    browser_navigate(&state, "a.com");
    assert(state.page_type == PAGE_UNKNOWN);
    run(100);
    web_quit();
    assert(connections == before && stops == 1);
}

int main(void) {
    test_typed();
    test_url();
    test_http();
    test_html();
    test_structure();
    test_placed();
    test_find();
    test_html_details();
    test_fields();
    test_field_values();
    test_wrapping();
    test_runs();
    test_load();
    test_helper();
    test_errors();
    test_culling();
    test_unpack();
    test_images();
    test_forms();
    test_clear_at_start();
    test_not_installed();
    puts("all web tests passed");
    return 0;
}
