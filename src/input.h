#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include "browser_state.h"

typedef struct {
    bool quit_requested;
} InputEvents;

void input_init(void);
void input_update(BrowserState *state, InputEvents *events);

#endif /* INPUT_H */