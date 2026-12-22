#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include "browser_state.h"

void input_init(void);                   /* Ignores the keys that are held now. */
bool input_update(BrowserState *state);  /* Returns false to quit. */

#endif
