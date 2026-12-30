#pragma once
#include <stdint.h>
/* One game instance, one user. Publish from the existing user-state callback. */
void mk_user(int state, uint32_t uid);
void mk_stop(void);
int mk_serve(uint16_t port);
