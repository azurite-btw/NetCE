#include "web.h"
#include "config.h"
#include "html.h"
#include "http.h"
#include "images.h"
#include "page.h"
#include "unpack.h"
#include "url.h"
#include <keypadc.h>
#include <libload.h>
#include <lwip.h>
#include <string.h>

#define PASS_TIME 16           /* ms, as in main.c */
#define CONNECT_TIMEOUT 60000  /* A TLS handshake takes the calculator a while. */
#define LINK_TIMEOUT 10000
#define ADDRESS_TIMEOUT 20000 /* From the network, with the cable connected. */
#define STALL_TIMEOUT 30000
#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)
#define IMAGES_ROOM_TEXT TEXT(IMAGES_ROOM)
#define SCROLL_PAUSE 250 /* Images that only pass by are not loaded. */
#define MAX_REDIRECTS 5
#define NO_NETWORK "No network: check the cable and the bridge"

/* tools/web_helper.py, on the computer that runs the USB bridge. */
#define HELPER_HOST "10.84.0.1"
#define HELPER_PORT 8084
#define HELPER_TIMEOUT 5000

typedef enum { WEB_IDLE, WEB_HELD, WEB_WAITING, WEB_CONNECTING, WEB_RECEIVING, WEB_DONE, WEB_FAILED } WebState;

static WebState web_state;
static bool network_up;
static bool drawn_early; /* The first screen of text was drawn before the end arrived. */
static uint8_t redirects;
static const char *error;
static struct lwip_socket *connection;
static uint32_t helper_deadline;
static bool through_helper; /* The connection goes to the helper, which loads the page. */
static uint32_t last_progress;
static char address[MAX_URL_LEN]; /* Of the page in memory. */
static HttpResponse http;
static bool getting_images; /* The connection is for the images of a complete page. */
static int image = -1;      /* The one that arrives, or -1 for none. */
static bool image_asked;
static bool no_images; /* The user stopped loading, which counts for the images too. */
static bool want_large; /* The picture for the large view has not arrived yet. */
static const char *view; /* What the helper does with the large picture. NULL to open the selected image. */
static bool of_page;     /* It is a picture of the page. */
static uint8_t zoom;     /* How often it was enlarged. */
#define MAX_ZOOM 4       /* As in tools/page.js */
#define LARGE MAX_IMAGES /* In image */
static bool connection_used; /* For another image before. */
static bool sending; /* A form. Its page stays on screen until the answer, so that no text is lost. */
static uint16_t form_len;
static uint8_t buffer[512]; /* Received data, or the form until it is sent. */
IN_PROGRAM static char scratch[MAX_URL_LEN + 8]; /* Only within one function. */

bool web_available(void) {
    return libload_IsLibLoaded(LWIP);
}

bool web_loading(void) {
    return web_state >= WEB_WAITING && web_state <= WEB_RECEIVING;
}

const char *web_error(void) {
    return web_state == WEB_FAILED ? error : NULL;
}

static void disconnect(void) {
    if (connection) lwip_socket_destroy(connection);
    connection = NULL;
    unpack_end();
    if (getting_images) images_stop(false);
    getting_images = false;
    image = -1;
}

static void set_progress(BrowserState *state, int w) {
    state->loading_target = (int16_t)w;
    state->needs_redraw = true;
}

static void clear_page(BrowserState *state) {
    page_clear();
    images_clear();
    if (state->focus == FOCUS_FIELD || state->focus == FOCUS_OPTIONS || state->focus == FOCUS_FIND)
        state->focus = FOCUS_VIEWPORT;
}

/* The connection starts in web_update(), after the page change is drawn. */
static void load(BrowserState *state) {
    disconnect();
    clear_page(state);
    sending = false;
    strcpy(address, state->tab->url);
    web_state = WEB_WAITING;
    drawn_early = state->tab->scroll_y > 0; /* Drawing half a page would scroll up. */
    state->loading_w = 1;
    set_progress(state, 40);
    browser_redraw_page(state);
}

void web_show(BrowserState *state) {
    if (state->page_type != PAGE_WEB) {
        if (web_loading()) {
            disconnect();
            web_state = WEB_IDLE;
        }
    } else if ((web_state != WEB_DONE && !web_loading()) || strcmp(address, state->tab->url) != 0) {
        redirects = 0;
        load(state);
    } else if (web_state == WEB_DONE && html_title()[0]) {
        browser_set_title(state->tab, html_title());
    }
}

void web_hold(BrowserState *state) {
    if (web_state != WEB_WAITING) return;
    web_state = WEB_HELD;
    state->loading_w = state->loading_target = 0;
}

bool web_held(void) {
    return web_state == WEB_HELD;
}

void web_reload(BrowserState *state) {
    redirects = 0;
    state->tab->scroll_y = 0;
    state->tab->selected_link = 0;
    load(state);
}

static void fail(BrowserState *state, const char *message) {
    disconnect();
    if (sending) {
        sending = false;
        web_state = WEB_DONE;
        state->loading_w = 0;
        browser_set_status(state, message);
        state->status_timer = 180;
        return;
    }
    clear_page(state);
    web_state = WEB_FAILED;
    error = message;
    state->loading_w = 0;
    browser_redraw_page(state);
}

static void close_large(BrowserState *state, const char *message) {
    want_large = false;
    state->focus = FOCUS_VIEWPORT;
    browser_redraw_page(state);
    browser_set_status(state, message);
}

static void end_images(BrowserState *state, bool failed) {
    if (failed && image == LARGE && state->focus == FOCUS_IMAGE) close_large(state, "This picture can't be shown");
    images_stop(failed);
    disconnect();
}

void web_open_image(BrowserState *state) {
    if (getting_images && image >= 0) end_images(state, false);
    want_large = true;
    view = NULL;
    of_page = false;
    zoom = 0;
    state->focus = FOCUS_IMAGE;
    browser_redraw_page(state);
    browser_set_status(state, "2ND: zoom in, ALPHA: out");
}

void web_open_view(BrowserState *state) {
    static char where[6] = "at";
    if (web_state != WEB_DONE || !through_helper) {
        browser_set_status(state, "Pictures need the helper");
        return;
    }
    browser_append_number(where + 2, browser_scroll_percent(state));
    web_open_image(state);
    view = where;
    of_page = true;
}

void web_move_view(BrowserState *state, const char *where) {
    static char level[] = "zoom0"; /* Not a step, because a request may not arrive. */
    if (want_large && (!view || *view == 'a')) return; /* The helper may not know the picture yet. */
    const bool in = *where == 'i';
    if (in ? zoom == MAX_ZOOM : !zoom && (*where == 'o' || !of_page)) return; /* Nothing would change. */
    if (in || *where == 'o') {
        zoom = (uint8_t)(in ? zoom + 1 : zoom - 1);
        level[4] = (char)('0' + zoom);
        where = level;
    }
    if (image >= 0) end_images(state, false);
    want_large = true; /* The old picture stays until the new one covers it. */
    view = where;
    browser_set_status(state, "Loading...");
}

/* Loads what is near the screen. The connection stays open for the next image. */
static void load_images(BrowserState *state) {
    static int scroll_y;
    static uint32_t scrolled;
    if (state->tab->scroll_y != scroll_y) {
        scroll_y = state->tab->scroll_y;
        scrolled = lwip_now_ms();
    }
    if (web_state != WEB_DONE || !through_helper || state->page_type != PAGE_WEB) return;
    if (connection && (!getting_images || image >= 0)) return;
    int wanted;
    if (state->focus == FOCUS_IMAGE) {
        if (!want_large) return;
        wanted = LARGE;
        if (!images_begin_large()) {
            close_large(state, "Not enough memory");
            return;
        }
    } else {
        if (no_images || lwip_now_ms() - scrolled < SCROLL_PAUSE) return;
        bool redraw = false;
        wanted = images_want(scroll_y, &redraw);
        if (redraw) browser_redraw_page(state);
        if (wanted < 0 || !images_begin(wanted)) return;
    }
    image = wanted;
    image_asked = false;
    connection_used = connection != NULL;
    http_init(&http);
    last_progress = lwip_now_ms();
    if (connection) return;
    getting_images = true;
    connection = lwip_socket_create(LWIP_SOCKET_ALTCP, LWIP_NETIF_EXT, NULL, HELPER_TIMEOUT);
    if (!connection || lwip_socket_connect(connection, HELPER_HOST, HELPER_PORT) != LWIP_OK) end_images(state, true);
}

static void receive_image(BrowserState *state) {
    lwip_status_t status = lwip_socket_status(connection);
    bool ended = status >= LWIP_STATUS_CLOSED;
    if (image < 0) {
        if (ended) disconnect();
        return;
    }
    if (image == LARGE && state->focus != FOCUS_IMAGE) { /* Closed before it was complete. */
        end_images(state, false);
        return;
    }
    if (!image_asked) {
        if (status == LWIP_STATUS_CONNECTED) {
            char request[60];
            strcpy(request, "GET netce:images/");
            char *end = request + strlen(request);
            if (image == LARGE && view) end = strcpy(end, view) + strlen(view);
            else end = browser_append_number(end, image == LARGE ? images_selected() : image);
            strcpy(image == LARGE ? strcpy(end, "/large") + 6 : end, " HTTP/1.1\r\nHost: netce\r\n\r\n");
            image_asked = true;
            ended = lwip_socket_write(connection, (const uint8_t *)request, strlen(request)) != LWIP_OK;
        }
        if (ended) end_images(state, !connection_used); /* The helper closes a connection that waits for long. */
        return;
    }
    size_t len = lwip_socket_read(connection, buffer, sizeof(buffer));
    if (!len) {
        if (ended || lwip_now_ms() - last_progress > STALL_TIMEOUT) end_images(state, !connection_used || http.in_body);
        return;
    }
    last_progress = lwip_now_ms();
    len = http_take(&http, (char *)buffer, len);
    int result = !http.in_body ? 0 : http.status == 200 ? images_take(buffer, len) : -1;
    images_scroll_to(state->tab->scroll_y); /* The user may have scrolled while the image arrived. */
    if (result > 0) {
        if (image == LARGE) want_large = false; /* It is on screen already. */
        else if (state->page_type == PAGE_WEB && images_is_visible(image)) browser_redraw_page(state);
        image = -1;
    } else if (http.failed || http.done || result < 0) {
        end_images(state, true);
    }
}

/* message is shown for a moment. It may be NULL. */
static void finish(BrowserState *state, const char *message) {
    disconnect();
    html_end();
    if (page_lines() == 0) {
        fail(state, message ? message : "The page has no text");
        return;
    }
    web_state = WEB_DONE;
    if (html_title()[0]) browser_set_title(state->tab, html_title());
    set_progress(state, SCREEN_WIDTH);
    browser_redraw_page(state);
    if (message) browser_set_status(state, message);
}

static bool write_form(int link) {
    char *text = scratch;
    char *out = (char *)buffer;
    const char *end = out + sizeof(buffer) - 16; /* Room for the longest number and "go=". */
    for (int i = 0; i < page_links(); i++) {
        char type = page_field_type(i);
        if (!type || page_field_get(i, PART_CHANGED, text) < 0) continue;
        if (type == FIELD_RADIO && text[0] == '0') continue; /* The one that is on says enough. */
        page_field_get(i, PART_NUMBER, text);
        out = url_form_encode(out, end, text);
        if (!out) return false;
        *out++ = '=';
        page_field_get(i, PART_CHANGED, text);
        if (type == FIELD_SELECT) out = browser_append_number(out, (uint8_t)text[0] - '0');
        else out = url_form_encode(out, end, text);
        if (!out) return false;
        *out++ = '&';
    }
    memcpy(out, "go=", 3);
    strcpy(text, "0"); /* Only reads the page again. */
    if (link >= 0) page_field_get(link, PART_NUMBER, text);
    out = url_form_encode(out + 3, end, text);
    form_len = out ? (uint16_t)(out - (char *)buffer) : 0;
    return out != NULL;
}

void web_submit(BrowserState *state, int link) {
    if (web_loading()) {
        browser_set_status(state, "Wait until the page is loaded");
        return;
    }
    if (!write_form(link)) {
        browser_set_status(state, "Too much text to send at once");
        return;
    }
    disconnect(); /* Images may still arrive. */
    sending = true;
    web_state = WEB_WAITING;
    state->loading_w = 1;
    set_progress(state, 40);
}

bool web_stop(BrowserState *state) {
    if (image < 0 && !web_loading()) return false;
    no_images = true;
    if (image < 0 && !(web_state == WEB_RECEIVING && http.in_body)) {
        fail(state, "Stopped");
        return true;
    }
    if (image < 0) finish(state, "Stopped");
    else disconnect();
    state->loading_w = 0;
    browser_set_status(state, "Stopped");
    return true;
}

/* The tab and its history follow redirects, so links and Back use the final address. */
static void set_address(BrowserState *state, const char *url) {
    BrowserTab *tab = state->tab;
    if (url != address) strcpy(address, url);
    strcpy(tab->url, url);
    strcpy(tab->history[tab->history_index], url);
}

static void open_connection(BrowserState *state, const Url *url) {
    disconnect();
    connection = lwip_socket_create(url->secure && !through_helper ? LWIP_SOCKET_ALTCP_TLS : LWIP_SOCKET_ALTCP,
                                    LWIP_NETIF_EXT, NULL, CONNECT_TIMEOUT);
    if (!connection || lwip_socket_connect(connection, through_helper ? HELPER_HOST : url->host,
                                           through_helper ? HELPER_PORT : url->port) != LWIP_OK) {
        fail(state, "Could not start the connection");
        return;
    }
    http_init(&http);
    last_progress = lwip_now_ms();
    helper_deadline = last_progress + HELPER_TIMEOUT;
    web_state = WEB_CONNECTING;
}

/* On other networks, the helper's address could belong to a stranger. */
static bool helper_may_exist(void) {
    static const uint8_t address[4] = { 10, 84, 0, 1 };
    lwip_netif_info_t info;
    return lwip_default_netif_info(&info) && info.has_ipv4_gateway && memcmp(info.ipv4_gateway, address, 4) == 0;
}

/* Starting lwIP-CE takes seconds, and no key is read meanwhile. The keypad itself notes a press of CLEAR. */
#ifndef KEYPAD_ROWS
#define KEYPAD_ROWS (*(volatile uint8_t *)0xF50006) /* The rows that it watches for this. */
#endif

static bool start_network(bool *stopped) {
    while (kb_AnyKey()) {} /* ENTER may still be down. */
    uint8_t rows = KEYPAD_ROWS, signals = kb_EnableInt;
    KEYPAD_ROWS = 1 << 6;
    kb_EnableInt = KB_MODE_1_PRESS;
    kb_SetMode(MODE_1_INDISCRIMINATE);
    kb_IntAcknowledge = 7;
    bool ok = lwip_start();
    *stopped = kb_IntStatus & KB_MODE_1_PRESS;
    kb_SetMode(MODE_0_IDLE);
    kb_EnableInt = signals;
    KEYPAD_ROWS = rows;
    while (kb_AnyKey()) {} /* It must not count as a second press. */
    return ok;
}

static void start(BrowserState *state) {
    char *full = scratch;
    Url url;
    /* Add the scheme and encode what was typed. */
    strcpy(full, strncmp(address + strcspn(address, ":/?#"), "://", 3) == 0 ? "" : "http://");
    strcat(full, address);
    if (!url_resolve(address, full, full) || !url_split(&url, address)) {
        fail(state, "This is not a web address");
        return;
    }
    set_address(state, address);

    if (!network_up) {
        bool stopped;
        if (!start_network(&stopped)) {
            static char message[60];
            strcpy(message, "lwIP-CE: ");
            strlcpy(message + 9, lwip_get_start_errstring(), sizeof(message) - 9);
            fail(state, message);
            return;
        }
        network_up = true; /* From here on, web_quit() has to stop it. */
        if (!lwip_network_up()) {
            lwip_stop();
            network_up = false;
            fail(state, "The USB network did not start");
            return;
        }
        if (stopped) {
            web_stop(state);
            return;
        }
    }
    through_helper = true;
    set_progress(state, 90);
    open_connection(state, &url);
}

static bool send_request(void) {
    static char request[MAX_URL_LEN + MAX_HOST_LEN + 210];
    if (sending) {
        strcpy(request, "POST netce:act HTTP/1.1\r\nHost: netce\r\nConnection: close\r\n"
                        "Content-Type: application/x-www-form-urlencoded\r\nX-NetCE-Room: " IMAGES_ROOM_TEXT
                        "\r\nContent-Length: ");
        browser_append_number(request + strlen(request), form_len);
        strcat(request, "\r\n\r\n");
        return lwip_socket_write(connection, (const uint8_t *)request, strlen(request)) == LWIP_OK &&
               lwip_socket_write(connection, buffer, form_len) == LWIP_OK;
    }
    Url url;
    if (!url_split(&url, address)) return false;
    strcpy(request, through_helper || url.path[0] == '/' ? "GET " : "GET /");
    strcat(request, through_helper ? address : url.path);
    strcat(request, " HTTP/1.1\r\nHost: ");
    const char *host = url_host(address);
    strncat(request, host, (size_t)(url.path - host)); /* With the port, if there is one. */
    strcat(request, "\r\nUser-Agent: NetCE (TI-84 Plus CE)\r\nAccept: text/html, text/plain\r\n"
                    "Connection: close\r\nAccept-Encoding: ");
    strcat(request, through_helper && unpack_begin() ? "netce" : "identity");
    if (through_helper) strcat(request, "\r\nX-NetCE-Layout: 1\r\nX-NetCE-Room: " IMAGES_ROOM_TEXT);
    strcat(request, "\r\n\r\n");
    return lwip_socket_write(connection, (const uint8_t *)request, strlen(request)) == LWIP_OK;
}

/* Names the first TLS error of the last connection. lwIP-CE lists errors newest first, and ends those of
 * a failed connection with an entry that has no file. The code is the file and line in lwIP-CE's source. */
static const char *secure_error(void) {
    static char message[64];
    const char *reason = "No secure connection";
    const struct lwip_traceback_entry *first = NULL;
    uint8_t count = 0;
    const struct lwip_traceback_entry *entry = lwip_get_traceback(&count);
    if (!entry) return reason;
    for (; count && !entry->file; count--) entry++;
    for (; count && entry->file; count--, entry++)
        if (entry->kind == LWIP_EV_ERROR && entry->module == LWIP_DBG_MOD_TLS) first = entry;
    if (!first) return reason;

    if (first->file == LWIP_FILE_HANDSHAKE) {
        if (first->extra == 0x65 || first->extra == 0x66) reason = "Site's certificate is not trusted";
        else if (first->extra == 0x03) reason = "Certificate date: check the clock";
    }
    strcpy(message, reason);
    strcat(message, " (");
    char *end = browser_append_number(message + strlen(message), first->file);
    *end++ = ':';
    strcpy(browser_append_number(end, first->line), ")");
    return message;
}

static const char *connect_error(void) {
    lwip_netif_info_t info;
    if (!lwip_default_netif_info(&info) || !info.link_up) return NO_NETWORK;
    switch (lwip_socket_last_error(connection)) {
        case LWIP_ERR_DNS: return "Site not found";
        case LWIP_ERR_MEM: return "Not enough memory to connect";
        case LWIP_ERR_NETIF:
        case LWIP_ERR_SERVICES: return "The network is not ready";
        default: return strncmp(address, "https", 5) == 0 ? secure_error() : "Could not connect";
    }
}

/* Called once, when the headers are complete. Returns false if the body is not wanted. */
static bool begin_body(BrowserState *state) {
    char *target = scratch;
    if (sending && http.status == 410) {
        web_reload(state);
        browser_set_status(state, "The page had expired");
        state->status_timer = 180;
        return false;
    }
    if (http.status >= 300 && http.status < 400 && http.location[0]) {
        if (redirects++ == MAX_REDIRECTS) {
            fail(state, "Too many redirects");
        } else if (!url_resolve(target, address, http.location)) {
            fail(state, "Redirected to an address NetCE can't open");
        } else {
            set_address(state, target);
            browser_title_from_url(state->tab->title, target);
            load(state);
        }
        return false;
    }
    if (http.is_encoded || !http.is_text) {
        fail(state, "NetCE can't show this type of file");
        return false;
    }
    if (sending) {
        size_t len = strlen(address);
        if (http.status == 201) state->tab->scroll_y = state->tab->selected_link = 0; /* Another part of a long page. */
        sending = false;
        clear_page(state);
        /* Chrome adds the "/" after a host. */
        if (http.location[0] && url_resolve(target, address, http.location) &&
            (strncmp(target, address, len) != 0 || (target[len] && strcmp(target + len, "/") != 0))) {
            strcpy(address, target); /* First, so that this does not load it. */
            browser_navigate(state, target);
        } else {
            drawn_early = state->tab->scroll_y > 0; /* Drawing half a page would scroll up. */
        }
    }
    no_images = false;
    html_begin(address, !http.is_html);
    set_progress(state, 220);
    return true;
}

static const char *status_message(void) {
    static char message[] = "Error 000";
    if (page_full()) return "Long page: the end is cut off";
    if (http.status < 400) return NULL;
    message[6] = (char)('0' + http.status / 100 % 10);
    message[7] = (char)('0' + http.status / 10 % 10);
    message[8] = (char)('0' + http.status % 10);
    return message;
}

static void receive(BrowserState *state, bool ended) {
    size_t len = lwip_socket_read(connection, buffer, sizeof(buffer));
    if (len) {
        last_progress = lwip_now_ms();
        bool had_headers = http.in_body;
        len = http_take(&http, (char *)buffer, len);
        if (http.failed) {
            fail(state, "The answer is not a web page");
            return;
        }
        if (!had_headers && http.in_body && !begin_body(state)) return;
        if (!http.is_packed) {
            html_take((char *)buffer, len);
        } else if (!unpack_take(buffer, len, html_take)) {
            fail(state, "The page arrived damaged");
            return;
        }
        if (http.done || page_full()) {
            finish(state, status_message());
        } else if (!drawn_early && page_lines() > VIEWPORT_H / PAGE_LINE_H) {
            drawn_early = true;
            browser_redraw_page(state);
        }
    } else if (ended || lwip_now_ms() - last_progress > STALL_TIMEOUT) {
        if (ended && http_closed(&http)) finish(state, status_message());
        else if (http.in_body) finish(state, "The connection was lost");
        else fail(state, "The site did not answer");
    }
}

static void step(BrowserState *state) {
    if (getting_images) {
        receive_image(state);
        return;
    }
    lwip_status_t status = lwip_socket_status(connection);
    bool ended = status >= LWIP_STATUS_CLOSED;
    if (web_state == WEB_CONNECTING && through_helper) {
        if (status == LWIP_STATUS_WAITING_SERVICES) {
            helper_deadline = lwip_now_ms() + HELPER_TIMEOUT;
        } else if (ended || !helper_may_exist() || (int32_t)(lwip_now_ms() - helper_deadline) > 0) {
            if (sending) {
                fail(state, "Not sent: the helper isn't running");
                return;
            }
            Url url;
            through_helper = false;
            if (url_split(&url, address)) open_connection(state, &url);
            return;
        }
    }
    if (web_state == WEB_RECEIVING) {
        receive(state, ended);
    } else if (ended) {
        fail(state, connect_error());
    } else if (status == LWIP_STATUS_CONNECTED) {
        if (!send_request()) {
            fail(state, "Could not send the request");
            return;
        }
        last_progress = lwip_now_ms();
        web_state = WEB_RECEIVING;
        set_progress(state, 160);
    } else if (status == LWIP_STATUS_WAITING_SERVICES) {
        /* Without a network this would otherwise take the whole timeout. The link is also up when
         * another program on the computer has opened the calculator's port. */
        lwip_netif_info_t info;
        uint32_t waited = lwip_now_ms() - last_progress;
        if (waited > ADDRESS_TIMEOUT ||
            (waited > LINK_TIMEOUT && (!lwip_default_netif_info(&info) || !info.link_up)))
            fail(state, NO_NETWORK);
    }
}

bool web_update(BrowserState *state) {
    /* Animations go on while a page loads. Only starting lwIP-CE takes so long that they would seem to hang. */
    if (web_state == WEB_WAITING && !(network_up ? state->page_changed : state->needs_redraw)) start(state);
    if (!network_up) return false;
    uint32_t begin = lwip_now_ms();
    do {
        lwip_service_events();
        if (connection) step(state);
        if (!state->page_changed) load_images(state);
    } while (connection && !(getting_images && (image < 0 || state->page_changed)) && lwip_now_ms() - begin < PASS_TIME);
    return lwip_now_ms() - begin >= PASS_TIME;
}

void web_quit(void) {
    if (!network_up) return;
    disconnect();
    lwip_stop();
    network_up = false; /* web_state stays, because the page is still shown while it fades. */
}
