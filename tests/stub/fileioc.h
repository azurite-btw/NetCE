/* PC stand-in for the calculator's fileioc library. Implemented in test_state.c. */
#ifndef FILEIOC_STUB_H
#define FILEIOC_STUB_H

#include <stddef.h>
#include <stdint.h>

uint8_t ti_Open(const char *name, const char *mode);
int ti_Close(uint8_t handle);
size_t ti_Write(const void *data, size_t size, size_t count, uint8_t handle);
size_t ti_Read(void *data, size_t size, size_t count, uint8_t handle);
int ti_Resize(size_t size, uint8_t handle);
void *ti_GetDataPtr(uint8_t handle);
int ti_Delete(const char *name);
uint8_t ti_Rename(const char *old_name, const char *new_name);

#endif
