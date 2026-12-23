/* PC stand-in for the parts of ti/vars.h that the installer uses. Implemented in test_installer.c. */
#pragma once
#include <stdint.h>
#define os_RamStart ((uint8_t *)0xD00000)
#define OS_TYPE_PROT_PRGM 0x06
#define OS_TYPE_APPVAR 0x15
void *os_GetSymTablePtr(void);
void *os_NextSymEntry(void *entry, uint24_t *type, uint24_t *length, char *name, void **data);
int os_ChkFindSym(uint8_t type, const char *name, void **entry, void **data);
