/* Test14 only. Select the short mode_t variant before OpenOrbis headers.
 * profile.c and SQLite must see the same stat layout. */
#ifdef __DEFINED_mode_t
#error mode_t was already selected
#endif
typedef unsigned short mode_t;
#define __DEFINED_mode_t
