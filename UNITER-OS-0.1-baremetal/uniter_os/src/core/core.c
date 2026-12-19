#include "uniter/core.h"
#include "uniter/kstring.h"

/*
 * UNITER Core Loop:
 * Intentionally contains ZERO built-in commands, ZERO math, and ZERO catalog logic.
 */
int uniter_core_run(const uniter_kernel_config_t *config) {
    if (!config || !config->read_line || !config->write_text) {
        return 1;
    }

    char line[256];
    const char *prompt = config->prompt ? config->prompt : "D:> ";
    const char *halt_token = config->halt_token ? config->halt_token : "HALT";

    for (;;) {
        config->write_text(prompt, config->user_data);
        if (!config->read_line(line, sizeof(line), config->user_data)) {
            return 0;
        }

        const char *trimmed = ktrim_left(line);
        if (kstrcmp(trimmed, halt_token) == 0) {
            return 0;
        }

        if (config->dispatch) {
            uniter_dispatch_result_t res = config->dispatch(trimmed, config->user_data);
            if (res.halt) {
                return res.exit_code;
            }
            if (!res.handled && trimmed[0] != '\0') {
                config->write_text("Unknown command. Type 'help'.\n", config->user_data);
            }
        }
    }
}
