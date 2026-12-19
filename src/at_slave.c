/*
 * at_slave.c
 *
 *  Created on: 03 nov. 2024
 *      Author: Ludo
 */

#include "at_slave.h"

#ifndef EMBEDDED_UTILS_DISABLE_FLAGS_FILE
#include "embedded_utils_flags.h"
#endif
#include "error.h"
#include "parser.h"
#include "terminal.h"
#include "types.h"

#if (!(defined EMBEDDED_UTILS_AT_SLAVE_DRIVER_DISABLE) && (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 0))

/*** AT SLAVE local macros ***/

#define AT_SLAVE_INSTANCES_NUMBER_MAX       2

#define AT_SLAVE_HEADER                     "AT"

#define AT_SLAVE_REPLY_OK                   "OK"
#define AT_SLAVE_REPLY_ERROR                "ERROR:"
#define AT_SLAVE_REPLY_TAB                  "    "
#define AT_SLAVE_REPLY_ENDING_CR_LF         "\r\n"
#define AT_SLAVE_REPLY_ENDING_CR            "\r"
#define AT_SLAVE_REPLY_ENDING_LF            "\n"

#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER == 1)
#define AT_SLAVE_CTX                        at_slave_ctx
#define AT_SLAVE_IRQ_CALLBACK               &_AT_SLAVE_rx_irq_callback
#define AT_SLAVE_PROCESS_CALLBACK()         AT_SLAVE_CTX.process_callback()
#define AT_SLAVE_COMMAND_CALLBACK()         callback()
#define AT_SLAVE_RESET_PARSER()             _AT_reset_parser()
#define AT_SLAVE_PRINT_OK()                 _AT_print_ok()
#define AT_SLAVE_PRINT_ERROR(s)             _AT_print_error(s)
#else
#define AT_SLAVE_INSTANCE                   instance
#define AT_SLAVE_CTX                        at_slave_ctx[instance]
#define AT_SLAVE_IRQ_CALLBACK               AT_SLAVE_RX_IRQ_CALLBACK[instance]
#define AT_SLAVE_PROCESS_CALLBACK()         AT_SLAVE_CTX.process_callback(instance)
#define AT_SLAVE_COMMAND_CALLBACK()         callback(instance)
#define AT_SLAVE_RESET_PARSER()             _AT_reset_parser(instance)
#define AT_SLAVE_PRINT_OK()                 _AT_print_ok(instance)
#define AT_SLAVE_PRINT_ERROR(s)             _AT_print_error(instance, s)
#endif

#ifdef EMBEDDED_UTILS_AT_SLAVE_BAUD_RATE
#define AT_SLAVE_BAUD_RATE                  EMBEDDED_UTILS_AT_SLAVE_BAUD_RATE
#else
#define AT_SLAVE_BAUD_RATE                  (configuration->terminal_baud_rate)
#endif

/*** AT SLAVE local structures ***/

/*******************************************************************/
typedef union {
    uint8_t all;
    struct {
#ifndef EMBEDDED_UTILS_AT_SLAVE_FORCE_OK
        uint8_t reply_sent :1;
#endif
        uint8_t process_pending :1;
        uint8_t process :1;
        uint8_t irq_enable :1;
    } __attribute__((scalar_storage_order("big-endian"))) __attribute__((packed));
} AT_SLAVE_flags_t;

/*******************************************************************/
typedef struct {
    uint8_t terminal_instance;
#ifdef AT_SLAVE_DYNAMIC_COMMAND_TRIGGER
    uint8_t command_trigger_cr_enable;
    uint8_t command_trigger_lf_enable;
#endif
#ifdef AT_SLAVE_DYNAMIC_REPLY_ENDING
    uint8_t reply_ending_cr_enable;
    uint8_t reply_ending_lf_enable;
#endif
    AT_SLAVE_process_callback_t process_callback;
    volatile AT_SLAVE_flags_t flags;
    const AT_SLAVE_command_t* commands_list[EMBEDDED_UTILS_AT_SLAVE_COMMANDS_LIST_SIZE];
    uint8_t commands_count;
    char_t rx_buffer[EMBEDDED_UTILS_AT_SLAVE_BUFFER_SIZE];
    uint32_t rx_buffer_size;
    PARSER_context_t parser;
} AT_SLAVE_context_t;

/*** AT SLAVE local functions declaration ***/

#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
static void _AT_SLAVE_0_rx_irq_callback(uint8_t data);
static void _AT_SLAVE_1_rx_irq_callback(uint8_t data);
#endif
#ifdef EMBEDDED_UTILS_AT_SLAVE_INTERNAL_COMMANDS_ENABLE
static AT_SLAVE_status_t _AT_SLAVE_print_commands_list(AT_SLAVE_INSTANCE_SINGLE);
static AT_SLAVE_status_t _AT_SLAVE_print_error_stack(AT_SLAVE_INSTANCE_SINGLE);
static AT_SLAVE_status_t _AT_SLAVE_print_informations(AT_SLAVE_INSTANCE_SINGLE);
#endif

/*** AT SLAVE local global variables ***/

#ifdef EMBEDDED_UTILS_AT_SLAVE_INTERNAL_COMMANDS_ENABLE
static const AT_SLAVE_command_t AT_SLAVE_INTERNAL_COMMANDS_LIST[] = {
    {
        .syntax = STRING_NULL,
        .parameters = NULL,
        .description = "Ping device",
        .callback = NULL
    },
    {
        .syntax = "?",
        .parameters = NULL,
        .description = "List all commands",
        .callback = &_AT_SLAVE_print_commands_list
    },
    {
        .syntax = "I",
        .parameters = NULL,
        .description = "Read board informations",
        .callback = &_AT_SLAVE_print_informations
    },
    {
        .syntax = "$ERROR?",
        .parameters = NULL,
        .description = "Read error stack",
        .callback = &_AT_SLAVE_print_error_stack
    }
};
#endif

#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER == 1)
static AT_SLAVE_context_t at_slave_ctx;
#else
static AT_SLAVE_context_t at_slave_ctx[EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER];
static TERMINAL_rx_irq_cb_t AT_SLAVE_RX_IRQ_CALLBACK[AT_SLAVE_INSTANCES_NUMBER_MAX] = { &_AT_SLAVE_0_rx_irq_callback, &_AT_SLAVE_1_rx_irq_callback };
#endif

/*** AT SLAVE local functions ***/

/*******************************************************************/
static void _AT_SLAVE_rx_irq_callback(AT_SLAVE_INSTANCE_MULTIPLE uint8_t data) {
    // Ignore null data.
    if ((data == 0x00) || (AT_SLAVE_CTX.flags.irq_enable == 0)) goto errors;
    // Check RX trigger
#if ((defined EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_CR_ENABLE) && (defined EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_LF_ENABLE))
    if ((data == STRING_CHAR_CR) || (data == STRING_CHAR_LF)) {
#elif (defined EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_CR_ENABLE)
    if (data == STRING_CHAR_CR) {
#elif (defined EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_LF_ENABLE)
    if (data == STRING_CHAR_LF) {
#else
    if (((data == STRING_CHAR_CR) && (AT_SLAVE_CTX.command_trigger_cr_enable != 0)) || ((data == STRING_CHAR_LF) && (AT_SLAVE_CTX.command_trigger_lf_enable != 0))) {
#endif
        // Set flag.
        AT_SLAVE_CTX.flags.process = 1;
        // Ask for processing.
        if ((AT_SLAVE_CTX.process_callback != NULL) && (AT_SLAVE_CTX.flags.process_pending == 0)) {
            // Ensure callback is called only once.
            AT_SLAVE_CTX.flags.process_pending = 1;
            AT_SLAVE_PROCESS_CALLBACK();
        }
    }
    else {
        // Store new byte in buffer.
        AT_SLAVE_CTX.rx_buffer[AT_SLAVE_CTX.rx_buffer_size] = (char_t) data;
        AT_SLAVE_CTX.rx_buffer_size = (AT_SLAVE_CTX.rx_buffer_size + 1) % EMBEDDED_UTILS_AT_SLAVE_BUFFER_SIZE;
    }
errors:
    return;
}

#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
/*******************************************************************/
static void _AT_SLAVE_0_rx_irq_callback(uint8_t data) {
    _AT_SLAVE_rx_irq_callback(0, data);
}
#endif

#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
/*******************************************************************/
static void _AT_SLAVE_1_rx_irq_callback(uint8_t data) {
    _AT_SLAVE_rx_irq_callback(1, data);
}
#endif

#ifdef EMBEDDED_UTILS_AT_SLAVE_INTERNAL_COMMANDS_ENABLE
/*******************************************************************/
static AT_SLAVE_status_t _AT_SLAVE_print_commands_list(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    uint8_t idx = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // List all commands registered in the current instance.
    for (idx = 0; idx < AT_SLAVE_CTX.commands_count; idx++) {
        // Print syntax.
        AT_SLAVE_REPLY_ADD_STRING(AT_SLAVE_HEADER);
        AT_SLAVE_REPLY_ADD_STRING((char_t*) ((AT_SLAVE_CTX.commands_list[idx])->syntax));
        // Print parameters.
        AT_SLAVE_REPLY_ADD_STRING((char_t*) ((AT_SLAVE_CTX.commands_list[idx])->parameters));
        AT_SLAVE_REPLY_SEND();
        // Print description.
        AT_SLAVE_REPLY_ADD_STRING(AT_SLAVE_REPLY_TAB);
        AT_SLAVE_REPLY_ADD_STRING((char_t*) ((AT_SLAVE_CTX.commands_list[idx])->description));
        AT_SLAVE_REPLY_SEND();
    }
#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
errors:
#endif
    return status;
}
#endif

#ifdef EMBEDDED_UTILS_AT_SLAVE_INTERNAL_COMMANDS_ENABLE
/*******************************************************************/
static AT_SLAVE_status_t _AT_SLAVE_print_error_stack(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    ERROR_code_t error = EMBEDDED_UTILS_ERROR_STACK_SUCCESS_VALUE;
    uint32_t count = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
#ifdef EMBEDDED_UTILS_ERROR_STACK_SIGFOX
    // Import Sigfox errors into MCU stack.
    ERROR_import_sigfox_stack();
#endif
    // Unstack all errors.
    do {
        error = ERROR_stack_read();
        if (error != EMBEDDED_UTILS_ERROR_STACK_SUCCESS_VALUE) {
            if (count > 0) {
                AT_SLAVE_REPLY_ADD_STRING(":");
            }
            AT_SLAVE_REPLY_ADD_INTEGER((int32_t) error, STRING_FORMAT_HEXADECIMAL, 0);
            count++;
        }
    }
    while (error != EMBEDDED_UTILS_ERROR_STACK_SUCCESS_VALUE);
    if (count == 0) {
        AT_SLAVE_REPLY_ADD_STRING("EMPTY");
    }
    AT_SLAVE_REPLY_SEND();
#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
errors:
#endif
    return status;
}
#endif

#ifdef EMBEDDED_UTILS_AT_SLAVE_INTERNAL_COMMANDS_ENABLE
/*******************************************************************/
static AT_SLAVE_status_t _AT_SLAVE_print_informations(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // Print board name.
#ifdef EMBEDDED_UTILS_AT_SLAVE_BOARD_NAME
    AT_SLAVE_REPLY_ADD_STRING(EMBEDDED_UTILS_AT_SLAVE_BOARD_NAME);
    AT_SLAVE_REPLY_SEND();
#endif
#ifdef EMBEDDED_UTILS_AT_SLAVE_HW_VERSION_MAJOR
    // Print hardware version.
    AT_SLAVE_REPLY_ADD_STRING("hw");
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) EMBEDDED_UTILS_AT_SLAVE_HW_VERSION_MAJOR, STRING_FORMAT_DECIMAL, 0);
    AT_SLAVE_REPLY_ADD_STRING(".");
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) EMBEDDED_UTILS_AT_SLAVE_HW_VERSION_MINOR, STRING_FORMAT_DECIMAL, 0);
    AT_SLAVE_REPLY_SEND();
#endif
#ifdef EMBEDDED_UTILS_AT_SLAVE_SW_VERSION_MAJOR
    // Print software version.
    AT_SLAVE_REPLY_ADD_STRING("sw");
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) EMBEDDED_UTILS_AT_SLAVE_SW_VERSION_MAJOR, STRING_FORMAT_DECIMAL, 0);
    AT_SLAVE_REPLY_ADD_STRING(".");
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) EMBEDDED_UTILS_AT_SLAVE_SW_VERSION_MINOR, STRING_FORMAT_DECIMAL, 0);
    AT_SLAVE_REPLY_ADD_STRING(".");
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) EMBEDDED_UTILS_AT_SLAVE_SW_VERSION_INDEX, STRING_FORMAT_DECIMAL, 0);
    if (EMBEDDED_UTILS_AT_SLAVE_SW_VERSION_DIRTY_FLAG != 0) {
        AT_SLAVE_REPLY_ADD_STRING(".dev");
    }
    AT_SLAVE_REPLY_ADD_STRING(":");
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) EMBEDDED_UTILS_AT_SLAVE_SW_VERSION_ID, STRING_FORMAT_HEXADECIMAL, 0);
    AT_SLAVE_REPLY_SEND();
#endif
#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 1)
errors:
#endif
    return status;
}
#endif

/*******************************************************************/
static void _AT_reset_parser(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    uint32_t idx = 0;
    // Flush buffers.
    for (idx = 0; idx < EMBEDDED_UTILS_AT_SLAVE_BUFFER_SIZE; idx++) {
        AT_SLAVE_CTX.rx_buffer[idx] = STRING_CHAR_NULL;
    }
    AT_SLAVE_CTX.rx_buffer_size = 0;
    // Reset parser.
    AT_SLAVE_CTX.parser.buffer = (char_t*) (AT_SLAVE_CTX.rx_buffer);
    AT_SLAVE_CTX.parser.buffer_size = 0;
    AT_SLAVE_CTX.parser.separator_index = 0;
    AT_SLAVE_CTX.parser.start_index = 0;
}

/*******************************************************************/
static void _AT_print_ok(AT_SLAVE_INSTANCE_SINGLE) {
    // Reply OK.
    AT_SLAVE_REPLY_ADD_STRING(AT_SLAVE_REPLY_OK);
    AT_SLAVE_REPLY_SEND();
}

/*******************************************************************/
static void _AT_print_error(AT_SLAVE_INSTANCE_MULTIPLE AT_SLAVE_status_t at_slave_status) {
    // Erase eventual pending reply.
    TERMINAL_tx_buffer_flush(AT_SLAVE_CTX.terminal_instance);
    // Reply error code.
    AT_SLAVE_REPLY_ADD_STRING(AT_SLAVE_REPLY_ERROR);
    AT_SLAVE_REPLY_ADD_INTEGER((int32_t) at_slave_status, STRING_FORMAT_HEXADECIMAL, 0);
    AT_SLAVE_REPLY_SEND();
}

/*** AT functions ***/

/*******************************************************************/
AT_SLAVE_status_t AT_SLAVE_init(AT_SLAVE_INSTANCE_MULTIPLE AT_SLAVE_configuration_t* configuration, PARSER_context_t** parser_context_ptr) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    uint8_t idx = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // Check parameters.
    if ((configuration == NULL) || (parser_context_ptr == NULL)) {
        status = AT_SLAVE_ERROR_NULL_PARAMETER;
        goto errors;
    }
    if ((configuration->process_callback) == NULL) {
        status = AT_SLAVE_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Init context.
    AT_SLAVE_CTX.terminal_instance = (configuration->terminal_instance);
    AT_SLAVE_CTX.process_callback = (configuration->process_callback);
#ifdef AT_SLAVE_DYNAMIC_COMMAND_TRIGGER
    AT_SLAVE_CTX.command_trigger_cr_enable = (configuration->command_trigger_cr_enable);
    AT_SLAVE_CTX.command_trigger_lf_enable = (configuration->command_trigger_lf_enable);
#endif
#ifdef AT_SLAVE_DYNAMIC_REPLY_ENDING
    AT_SLAVE_CTX.reply_ending_cr_enable = (configuration->reply_ending_cr_enable);
    AT_SLAVE_CTX.reply_ending_lf_enable = (configuration->reply_ending_lf_enable);
#endif
    AT_SLAVE_CTX.flags.all = 0;
    for (idx = 0; idx < EMBEDDED_UTILS_AT_SLAVE_COMMANDS_LIST_SIZE; idx++) {
        AT_SLAVE_CTX.commands_list[idx] = NULL;
    }
    AT_SLAVE_CTX.commands_count = 0;
    AT_SLAVE_RESET_PARSER();
    // Update parser pointer.
    (*parser_context_ptr) = &(AT_SLAVE_CTX.parser);
#ifdef EMBEDDED_UTILS_AT_SLAVE_INTERNAL_COMMANDS_ENABLE
    // Register internal commands.
    for (idx = 0; idx < (sizeof(AT_SLAVE_INTERNAL_COMMANDS_LIST) / (sizeof(AT_SLAVE_command_t))); idx++) {
        AT_SLAVE_REGISTER_COMMAND(&(AT_SLAVE_INTERNAL_COMMANDS_LIST[idx]));
    }
#endif
    // Open terminal.
    terminal_status = TERMINAL_open(AT_SLAVE_CTX.terminal_instance, AT_SLAVE_BAUD_RATE, AT_SLAVE_IRQ_CALLBACK);
    TERMINAL_exit_error(AT_SLAVE_ERROR_BASE_TERMINAL);
    // Enable interrupt.
    AT_SLAVE_CTX.flags.irq_enable = 1;
    // Enable receiver.
    terminal_status = TERMINAL_enable_rx(AT_SLAVE_CTX.terminal_instance);
    TERMINAL_exit_error(AT_SLAVE_ERROR_BASE_TERMINAL);
errors:
    return status;
}

/*******************************************************************/
AT_SLAVE_status_t AT_SLAVE_de_init(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // Disable interrupt.
    AT_SLAVE_CTX.flags.irq_enable = 0;
    // Disable receiver.
    TERMINAL_disable_rx(AT_SLAVE_CTX.terminal_instance);
    // Close terminal.
    terminal_status = TERMINAL_close(AT_SLAVE_CTX.terminal_instance);
    TERMINAL_exit_error(AT_SLAVE_ERROR_BASE_TERMINAL);
errors:
    return status;
}

/*******************************************************************/
AT_SLAVE_status_t AT_SLAVE_process(AT_SLAVE_INSTANCE_SINGLE) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_ERROR_UNKOWN_COMMAND;
    PARSER_mode_t parser_mode = PARSER_MODE_STRICT;
    uint8_t command_idx = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // Check process flag.
    if (AT_SLAVE_CTX.flags.process == 0) goto errors;
    // Disable interrupt and clear flag.
    AT_SLAVE_CTX.flags.irq_enable = 0;
    AT_SLAVE_CTX.flags.process = 0;
    // Disable receiver.
    TERMINAL_disable_rx(AT_SLAVE_CTX.terminal_instance);
    // Update parser and reset reply flag.
    AT_SLAVE_CTX.parser.buffer_size = AT_SLAVE_CTX.rx_buffer_size;
#ifndef EMBEDDED_UTILS_AT_SLAVE_FORCE_OK
    AT_SLAVE_CTX.flags.reply_sent = 0;
#endif
    // Check header.
    if (PARSER_compare(&(AT_SLAVE_CTX.parser), PARSER_MODE_HEADER, AT_SLAVE_HEADER) == PARSER_SUCCESS) {
        // Loop on available commands.
        for (command_idx = 0; command_idx < (AT_SLAVE_CTX.commands_count); command_idx++) {
            // Update parsing mode.
            parser_mode = (((AT_SLAVE_CTX.commands_list[command_idx])->parameters) == NULL) ? PARSER_MODE_STRICT : PARSER_MODE_HEADER;
            // Check type.
            if (PARSER_compare(&(AT_SLAVE_CTX.parser), parser_mode, (char_t*) ((AT_SLAVE_CTX.commands_list[command_idx])->syntax)) == PARSER_SUCCESS) {
                // Execute callback.
                if ((AT_SLAVE_CTX.commands_list[command_idx])->callback != NULL) {
                    status = (AT_SLAVE_CTX.commands_list[command_idx])->AT_SLAVE_COMMAND_CALLBACK();
                }
                else {
                    status = AT_SLAVE_SUCCESS;
                }
                goto end;
            }
        }
    }
end:
    if (status != AT_SLAVE_SUCCESS) {
        AT_SLAVE_PRINT_ERROR(status);
    }
    else {
#ifndef EMBEDDED_UTILS_AT_SLAVE_FORCE_OK
        if (AT_SLAVE_CTX.flags.reply_sent == 0) {
#endif
        AT_SLAVE_PRINT_OK();
#ifndef EMBEDDED_UTILS_AT_SLAVE_FORCE_OK
        }
#endif
    }
    AT_SLAVE_RESET_PARSER();
    // Enable interrupt.
    AT_SLAVE_CTX.flags.process_pending = 0;
    AT_SLAVE_CTX.flags.irq_enable = 1;
errors:
    // Enable receiver.
    TERMINAL_enable_rx(AT_SLAVE_CTX.terminal_instance);
    return status;
}

/*******************************************************************/
AT_SLAVE_status_t AT_SLAVE_register_command(AT_SLAVE_INSTANCE_MULTIPLE const AT_SLAVE_command_t* command) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    uint8_t idx = 0;
    uint8_t register_success = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // Check parameter.
    if (command == NULL) {
        status = AT_SLAVE_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Search free index in commands list.
    for (idx = 0; idx < EMBEDDED_UTILS_AT_SLAVE_COMMANDS_LIST_SIZE; idx++) {
        // Check if index is free.
        if (AT_SLAVE_CTX.commands_list[idx] == NULL) {
            // Register pointer.
            AT_SLAVE_CTX.commands_list[idx] = command;
            AT_SLAVE_CTX.commands_count++;
            // Exit loop.
            register_success = 1;
            break;
        }
    }
    if (register_success == 0) {
        status = AT_SLAVE_ERROR_COMMANDS_LIST_FULL;
        goto errors;
    }
errors:
    return status;
}

/*******************************************************************/
AT_SLAVE_status_t AT_SLAVE_unregister_command(AT_SLAVE_INSTANCE_MULTIPLE const AT_SLAVE_command_t* command) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    uint8_t idx = 0;
    uint8_t unregister_success = 0;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER);
    // Check parameter.
    if (command == NULL) {
        status = AT_SLAVE_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Search pointer in commands list.
    for (idx = 0; idx < EMBEDDED_UTILS_AT_SLAVE_COMMANDS_LIST_SIZE; idx++) {
        // Check pointer
        if (AT_SLAVE_CTX.commands_list[idx] == command) {
            // Free index.
            AT_SLAVE_CTX.commands_list[idx] = NULL;
            if (AT_SLAVE_CTX.commands_count > 0) {
                AT_SLAVE_CTX.commands_count--;
            }
            // Exit loop.
            unregister_success = 1;
            break;
        }
    }
    if (unregister_success == 0) {
        status = AT_SLAVE_ERROR_COMMANDS_LIST_NOT_FOUND;
        goto errors;
    }
errors:
    return status;
}

/*******************************************************************/
AT_SLAVE_status_t AT_SLAVE_delay_milliseconds(AT_SLAVE_INSTANCE_MULTIPLE uint32_t delay_ms) {
    // Local variables.
    AT_SLAVE_status_t status = AT_SLAVE_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_SLAVE_CHECK_INSTANCE();
    // Perform delay.
    terminal_status = TERMINAL_delay_milliseconds(AT_SLAVE_CTX.terminal_instance, delay_ms);
    TERMINAL_exit_error(AT_SLAVE_ERROR_BASE_TERMINAL);
errors:
    return status;
}

/*******************************************************************/
void AT_SLAVE_reply_add_string(AT_SLAVE_INSTANCE_MULTIPLE char_t* str) {
    // Check instance.
    AT_SLAVE_EXIT_INSTANCE();
    // Add string.
    TERMINAL_tx_buffer_add_string(AT_SLAVE_CTX.terminal_instance, str);
}

/*******************************************************************/
void AT_SLAVE_reply_add_integer(AT_SLAVE_INSTANCE_MULTIPLE int32_t value, STRING_format_t format, uint8_t print_prefix) {
    // Check instance.
    AT_SLAVE_EXIT_INSTANCE();
    // Add integer.
    TERMINAL_tx_buffer_add_integer(AT_SLAVE_CTX.terminal_instance, value, format, print_prefix);
}

/*******************************************************************/
void AT_SLAVE_reply_add_byte_array(AT_SLAVE_INSTANCE_MULTIPLE uint8_t* data, uint32_t data_size_bytes, uint8_t print_prefix) {
    // Check instance.
    AT_SLAVE_EXIT_INSTANCE();
    // Add byte array.
    TERMINAL_tx_buffer_add_byte_array(AT_SLAVE_CTX.terminal_instance, data, data_size_bytes, print_prefix);
}

/*******************************************************************/
void AT_SLAVE_reply_send(AT_SLAVE_INSTANCE_SINGLE) {
    // Check instance.
    AT_SLAVE_EXIT_INSTANCE();
#if ((defined EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_CR_ENABLE) && (defined EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_LF_ENABLE))
    TERMINAL_tx_buffer_add_string(AT_SLAVE_CTX.terminal_instance, AT_SLAVE_REPLY_ENDING_CR_LF);
#elif (defined EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_CR_ENABLE)
    TERMINAL_tx_buffer_add_string(AT_SLAVE_CTX.terminal_instance, AT_SLAVE_REPLY_ENDING_CR);
#elif (defined EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_LF_ENABLE)
    TERMINAL_tx_buffer_add_string(AT_SLAVE_CTX.terminal_instance, AT_SLAVE_REPLY_ENDING_LF);
#else
    if (AT_SLAVE_CTX.reply_ending_cr_enable != 0) {
        TERMINAL_tx_buffer_add_string(AT_SLAVE_CTX.terminal_instance, AT_SLAVE_REPLY_ENDING_CR);
    }
    if (AT_SLAVE_CTX.reply_ending_lf_enable != 0) {
        TERMINAL_tx_buffer_add_string(AT_SLAVE_CTX.terminal_instance, AT_SLAVE_REPLY_ENDING_LF);
    }
#endif
    // Send buffer.
    TERMINAL_tx_buffer_send(AT_SLAVE_CTX.terminal_instance);
    TERMINAL_tx_buffer_flush(AT_SLAVE_CTX.terminal_instance);
#ifndef EMBEDDED_UTILS_AT_SLAVE_FORCE_OK
    // Update flag.
    AT_SLAVE_CTX.flags.reply_sent = 1;
#endif
}

/*** AT SLAVE compilation flags check ***/

#if (EMBEDDED_UTILS_TERMINAL_INSTANCES_NUMBER == 0)
#error "embedded-utils: Terminal instance missing for AT slave driver"
#endif
#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > AT_SLAVE_INSTANCES_NUMBER_MAX)
#error "embedded-utils: Two many AT slave instances"
#endif

#endif /* EMBEDDED_UTILS_AT_SLAVE_DRIVER_DISABLE */
