// Only the premium tab can restart a completed download.
// Never cancel an in-flight request or touch the product arrays.
static int r2_refresh(unsigned tab, int *state) {
    if (tab || !state) return 0;
    int done = 2;
    return __atomic_compare_exchange_n(state, &done, 0, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}
