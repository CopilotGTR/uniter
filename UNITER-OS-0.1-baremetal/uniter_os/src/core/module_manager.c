#include "uniter/core.h"

void uniter_mm_init(uniter_module_manager_t *mgr) {
    if (!mgr) return;
    mgr->count = 0;
    for (size_t i = 0; i < UNITER_MAX_MODULES; ++i) {
        mgr->items[i] = 0;
    }
}

int uniter_mm_register(uniter_module_manager_t *mgr, uniter_module_t *mod) {
    if (!mgr || !mod || mgr->count >= UNITER_MAX_MODULES) {
        return 0;
    }
    mod->active = 0;
    mgr->items[mgr->count++] = mod;
    return 1;
}

int uniter_mm_initialize_all(uniter_module_manager_t *mgr) {
    if (!mgr) return 0;
    for (size_t i = 0; i < mgr->count; ++i) {
        uniter_module_t *m = mgr->items[i];
        int ok = (m->initialize) ? m->initialize() : 1;
        if (!ok) {
            /* Reverse-order rollback of previously started modules */
            for (size_t j = i; j > 0; --j) {
                uniter_module_t *prev = mgr->items[j - 1];
                if (prev->active) {
                    if (prev->shutdown) prev->shutdown();
                    prev->active = 0;
                }
            }
            return 0;
        }
        m->active = 1;
    }
    return 1;
}

void uniter_mm_shutdown_all(uniter_module_manager_t *mgr) {
    if (!mgr) return;
    for (size_t i = mgr->count; i > 0; --i) {
        uniter_module_t *m = mgr->items[i - 1];
        if (m->active) {
            if (m->shutdown) m->shutdown();
            m->active = 0;
        }
    }
}
