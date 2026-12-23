/* PC test for the app installer, on simulated flash memory. See "Test" in DEVELOPING.md for the command. */
#undef NDEBUG
#include <assert.h>
#include <sys/mman.h>
#define APPVAR_PREFIX "NETCE"
#define APPVAR_SPLIT_SIZE 65200
#define main installer_main
#pragma GCC diagnostic ignored "-Wpointer-to-int-cast" /* The simulated addresses are as small as the real ones. */
#pragma GCC diagnostic ignored "-Wint-to-pointer-cast"
#include "../installer/src/main.c"
#undef main

#define FLASH 0x0C0000
#define FLASH_END 0x3B0000 /* The first app ends here. */
#define SECTOR 0x10000
#define AT(address) ((uint8_t *)(uintptr_t)(address))
#define TRAILER sizeof(uint24_t) /* 4 here, but 3 on the calculator. */

static struct { uint8_t type; const char *name; uint24_t address; } vars[3];
static int var_count, changes;
static uint24_t last_app;
static uint8_t app[89000];

void *os_GetSymTablePtr(void) { return vars; }
void *os_NextSymEntry(void *entry, uint24_t *type, uint24_t *length, char *name, void **data) {
    int i = (int)(((char *)entry - (char *)vars) / (long)sizeof(vars[0]));
    if (i >= var_count) return NULL;
    *type = vars[i].type;
    *length = (uint24_t)strlen(vars[i].name);
    memcpy(name, vars[i].name, *length); /* No zero at the end. */
    *data = AT(vars[i].address);
    return (char *)entry + sizeof(vars[0]);
}
int os_ChkFindSym(uint8_t type, const char *name, void **entry, void **data) {
    (void)entry;
    for (int i = 0; i < var_count; i++)
        if (vars[i].type == type && strcmp(vars[i].name, name) == 0) return *data = AT(vars[i].address), 1;
    return 0;
}
void *os_FindAppStart(const char *name) { (void)name; return NULL; }
void *find_last_app() { return AT(last_app); }
void fix_relocations(void *start) { (void)start; }
bool confirm_delete_vars(void) { return false; }
void delete_var(const char *name, uint8_t type) { (void)name; (void)type; }
bool port_setup() { return false; }
uint8_t os_GetCSC(void) { return 0; }

void flash_erase(uint8_t page) {
    assert(page >= FLASH / SECTOR && (page + 1u) * SECTOR <= last_app);
    memset(PAGE_TO_ADDR(page), 0xFF, SECTOR);
    changes++;
}
void flash_write(void *dst, const void *src, size_t len) {
    assert(len > 0 && len <= SECTOR && (uint8_t *)dst >= AT(FLASH) && (uint8_t *)dst + len <= AT(last_app));
    for (size_t i = 0; i < len; i++) ((uint8_t *)dst)[i] &= ((const uint8_t *)src)[i]; /* As flash does without erasing. */
    changes++;
}

static void add_part(int part, uint24_t address, size_t size) {
    static const char *const names[] = { "NETCE0", "NETCE1" };
    uint8_t *data = AT(address) + 10 + strlen(names[part]);
    memcpy(data, &(uint16_t){ (uint16_t)size }, 2);
    memcpy(data + 2, app + part * APPVAR_SPLIT_SIZE, size);
    vars[var_count++].address = address;
    vars[var_count - 1].name = names[part];
    vars[var_count - 1].type = OS_TYPE_APPVAR;
}

/* An app of this size, below another one. The flash is blank apart from the installer's files. */
static void prepare(uint24_t end, size_t size, uint24_t first_part) {
    memset(AT(FLASH), 0xFF, FLASH_END - FLASH);
    last_app = end;
    var_count = 0;
    add_part(0, first_part, size < APPVAR_SPLIT_SIZE ? size : APPVAR_SPLIT_SIZE);
    if (size > APPVAR_SPLIT_SIZE) add_part(1, 0x0D0002, size - APPVAR_SPLIT_SIZE);
}

static void check_installed(size_t size) {
    uint24_t stored;
    changes = 0;
    assert(install() == SUCCESS);
    memcpy(&stored, AT(last_app - TRAILER), TRAILER);
    assert(stored == size && memcmp(AT(last_app - TRAILER - size), app, size) == 0);
}
static void check_refused(int error) {
    changes = 0;
    assert(install() == error && changes == 0);
}

int main(void) {
    assert(mmap(AT(FLASH), FLASH_END - FLASH, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == AT(FLASH));
    for (size_t i = 0; i < sizeof(app); i++) app[i] = (uint8_t)(i * i % 251);

    /* Where the last app ends in its sector. The size at the end of the new app must not cross a sector. */
    static const uint24_t ends[] = { 0, TRAILER + 1, 0x100, 0x1860, 0xFFFF };
    for (int i = 0; i < 5; i++) {
        prepare(0x300000 + ends[i], sizeof(app), 0x0C0002);
        check_installed(sizeof(app));
    }
    for (uint24_t end = 1; end <= TRAILER; end++) {
        prepare(0x300000 + end, sizeof(app), 0x0C0002);
        check_refused(UNUSABLE_SPACE);
    }

    /* Old data in the space of the app matters only where nothing erases it. */
    static const struct { uint24_t address; size_t size; int error; } old[] = {
        { 0x301860 - 1, sizeof(app), UNUSABLE_SPACE }, { 0x300000, sizeof(app), UNUSABLE_SPACE }, { 0x2FFFFF, sizeof(app), SUCCESS },
        { 0x301860 - 1000 - TRAILER, 1000, UNUSABLE_SPACE }, { 0x301860 - 1000 - TRAILER - 1, 1000, SUCCESS }
    };
    for (int i = 0; i < 5; i++) {
        prepare(0x301860, old[i].size, 0x0C0002);
        *AT(old[i].address) = 0x7F;
        if (old[i].error) check_refused(old[i].error);
        else check_installed(old[i].size);
    }

    /* The sector below the app is erased too. Only the installer's own files may be there, not the program NETCE. */
    prepare(0x301860, sizeof(app), 0x2D0002); /* The app starts in 0x2E0000. */
    check_installed(sizeof(app));
    static const struct { uint8_t type; const char *name; } others[] = {
        { OS_TYPE_PROT_PRGM, "NETCE" }, { OS_TYPE_PROT_PRGM, "NETCE0" }, { OS_TYPE_APPVAR, "NETCE" }, { OS_TYPE_APPVAR, "NETCESV" }
    };
    for (int i = 0; i < 4; i++) {
        prepare(0x301860, sizeof(app), 0x0C0002);
        vars[2].type = others[i].type, vars[2].name = others[i].name, vars[2].address = 0x2D0002;
        var_count = 3;
        check_refused(NO_SPACE);
    }
    puts("all installer tests passed");
    return 0;
}
