#ifndef UNITER_CORE_H
#define UNITER_CORE_H

#include <stddef.h>
#include <stdint.h>

/* UNITER Core Contract: zero built-in commands inside core loop */

typedef struct {
    int handled;
    int halt;
    int exit_code;
} uniter_dispatch_result_t;

typedef uniter_dispatch_result_t (*uniter_command_handler_t)(const char *input, void *user_data);
typedef void (*uniter_output_fn_t)(const char *text, void *user_data);
typedef int (*uniter_input_fn_t)(char *out_line, size_t max_len, void *user_data);

typedef struct {
    const char *prompt;
    const char *halt_token;
    uniter_command_handler_t dispatch;
    void *user_data;
    uniter_output_fn_t write_text;
    uniter_input_fn_t read_line;
} uniter_kernel_config_t;

int uniter_core_run(const uniter_kernel_config_t *config);

/* Caller-owned module lifecycle manager (reverse-order rollback/shutdown) */
#define UNITER_MAX_MODULES 24

typedef struct uniter_module {
    const char *name;
    int (*initialize)(void);
    void (*shutdown)(void);
    int active;
} uniter_module_t;

typedef struct {
    uniter_module_t *items[UNITER_MAX_MODULES];
    size_t count;
} uniter_module_manager_t;

void uniter_mm_init(uniter_module_manager_t *mgr);
int uniter_mm_register(uniter_module_manager_t *mgr, uniter_module_t *mod);
int uniter_mm_initialize_all(uniter_module_manager_t *mgr);
void uniter_mm_shutdown_all(uniter_module_manager_t *mgr);

/* Extensible Command & 1,536-Entry Feature Registry */
#define UNITER_MAX_COMMANDS 32
#define UNITER_DOMAIN_COUNT 16
#define UNITER_FEATURES_PER_DOMAIN 96
#define UNITER_TOTAL_FEATURES (UNITER_DOMAIN_COUNT * UNITER_FEATURES_PER_DOMAIN)

struct uniter_registry;

typedef uniter_dispatch_result_t (*uniter_cmd_fn_t)(const char *args, struct uniter_registry *reg);

typedef struct {
    const char *name;
    const char *usage;
    const char *description;
    uniter_cmd_fn_t handler;
} uniter_command_spec_t;

typedef struct {
    uint16_t id;          /* 1..1536 */
    const char *domain;   /* CLI, MATH, ... */
    uint8_t index;        /* 1..96 */
    uint8_t implemented;  /* 1 = implemented, 0 = planned */
} uniter_feature_spec_t;

typedef struct uniter_registry {
    uniter_command_spec_t commands[UNITER_MAX_COMMANDS];
    size_t command_count;
    uniter_cmd_fn_t fallback;
    uniter_output_fn_t output;
    void *output_user_data;
    const uniter_module_manager_t *modules;
} uniter_registry_t;

void uniter_reg_init(uniter_registry_t *reg, uniter_output_fn_t out, void *user_data);
int uniter_reg_register(uniter_registry_t *reg,
                        const char *name,
                        const char *usage,
                        const char *description,
                        uniter_cmd_fn_t handler);
void uniter_reg_set_fallback(uniter_registry_t *reg, uniter_cmd_fn_t fallback);
void uniter_reg_write(const uniter_registry_t *reg, const char *text);
uniter_dispatch_result_t uniter_reg_dispatch(uniter_registry_t *reg, const char *raw_line);

/* Feature catalog queries (1,536 deterministic entries across 16 domains) */
const char *uniter_domain_name(size_t domain_idx);
size_t uniter_feature_total(void);
size_t uniter_feature_implemented_count(void);
size_t uniter_feature_planned_count(void);
int uniter_domain_lookup(const char *domain, size_t *out_start_id, size_t *out_end_id, size_t *out_count, size_t *out_impl);

/* Arithmetic helper */
typedef enum {
    CALC_NO_MATCH = 0,
    CALC_OK,
    CALC_DIV_ZERO,
    CALC_OVERFLOW
} uniter_calc_status_t;

uniter_calc_status_t uniter_try_calc(const char *expr, int64_t *out);

void uniter_register_default_commands(uniter_registry_t *reg);

#endif
