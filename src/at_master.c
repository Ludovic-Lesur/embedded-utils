/*
 * at_master.c
 *
 *  Created on: 17 dec. 2026
 *      Author: Ludo
 */

#include "at_master.h"

#ifndef EMBEDDED_UTILS_DISABLE_FLAGS_FILE
#include "embedded_utils_flags.h"
#endif
#include "error.h"
#include "parser.h"
#include "terminal.h"
#include "types.h"

#if (!(defined EMBEDDED_UTILS_AT_MASTER_DRIVER_DISABLE) && (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > 0))

/*** AT MASTER local macros ***/

#define AT_MASTER_INSTANCES_NUMBER_MAX      2

#define AT_MASTER_COMMAND_ENDING_CR_LF      "\r\n"
#define AT_MASTER_COMMAND_ENDING_CR         "\r"
#define AT_MASTER_COMMAND_ENDING_LF         "\n"

#define AT_MASTER_REPLY_PARSING_DELAY_MS    20
#define AT_MASTER_REPLY_OK                  "OK"
#define AT_MASTER_REPLY_ERROR               "ERROR"

#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER == 1)
#define AT_MASTER_CTX                       at_master_ctx
#define AT_MASTER_IRQ_CALLBACK              &_AT_MASTER_rx_irq_callback
#define AT_MASTER_FLUSH_REPLY(i)            _AT_MASTER_flush_reply(i)
#define AT_MASTER_FLUSH_REPLIES()           _AT_MASTER_flush_replies()
#define AT_MASTER_WAIT_REPLY(c, r, n, s)    _AT_MASTER_wait_reply(c, r, n, s)
#else
#define AT_MASTER_CTX                       at_master_ctx[instance]
#define AT_MASTER_IRQ_CALLBACK              AT_MASTER_RX_IRQ_CALLBACK[instance]
#define AT_MASTER_FLUSH_REPLY(i)            _AT_MASTER_flush_reply(instance, i)
#define AT_MASTER_FLUSH_REPLIES()           _AT_MASTER_flush_replies(instance)
#define AT_MASTER_WAIT_REPLY(c, r, n, s)    _AT_MASTER_wait_reply(instance, c, r, n, s)
#endif

#ifdef EMBEDDED_UTILS_AT_MASTER_BAUD_RATE
#define AT_MASTER_BAUD_RATE                 EMBEDDED_UTILS_AT_MASTER_BAUD_RATE
#else
#define AT_MASTER_BAUD_RATE                 (configuration->terminal_baud_rate)
#endif

/*** AT MASTER local structures ***/

/*******************************************************************/
typedef struct {
    volatile char_t buffer[EMBEDDED_UTILS_AT_MASTER_BUFFER_SIZE];
    volatile uint32_t size;
    volatile uint8_t line_end_flag;
    PARSER_context_t parser;
} AT_MASTER_reply_buffer_t;

/*******************************************************************/
typedef struct {
    uint8_t terminal_instance;
#ifdef AT_MASTER_DYNAMIC_COMMAND_ENDING
    uint8_t command_ending_cr_enable;
    uint8_t command_ending_lf_enable;
#endif
#ifdef AT_MASTER_DYNAMIC_REPLY_TRIGGER
    uint8_t reply_trigger_cr_enable;
    uint8_t reply_trigger_lf_enable;
#endif
    AT_MASTER_reply_buffer_t reply[EMBEDDED_UTILS_AT_MASTER_BUFFER_DEPTH];
    volatile uint8_t reply_write_idx;
    volatile uint8_t reply_read_idx;
} AT_MASTER_context_t;

/*** AT local functions declaration ***/

#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > 1)
static void _AT_MASTER_0_rx_irq_callback(uint8_t data);
static void _AT_MASTER_1_rx_irq_callback(uint8_t data);
#endif

/*** AT local global variables ***/

#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER == 1)
static AT_MASTER_context_t at_master_ctx;
#else
static AT_MASTER_context_t at_master_ctx[EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER];
static TERMINAL_rx_irq_cb_t AT_MASTER_RX_IRQ_CALLBACK[AT_MASTER_INSTANCES_NUMBER_MAX] = { &_AT_MASTER_0_rx_irq_callback, &_AT_MASTER_1_rx_irq_callback };
#endif

/*** AT local functions ***/

/*******************************************************************/
static void _AT_MASTER_rx_irq_callback(AT_MASTER_INSTANCE_MULTIPLE uint8_t data) {
    // Read current index.
    uint32_t idx = AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_write_idx].size;
    // Check instance.
    AT_MASTER_EXIT_INSTANCE(>= EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER);
    // Check RX trigger
#if ((defined EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_CR_ENABLE) && (defined EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_LF_ENABLE))
    if ((data == STRING_CHAR_CR) || (data == STRING_CHAR_LF)) {
#elif (defined EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_CR_ENABLE)
    if (data == STRING_CHAR_CR) {
#elif (defined EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_LF_ENABLE)
    if (data == STRING_CHAR_LF) {
#else
    if (((data == STRING_CHAR_CR) && (AT_MASTER_CTX.reply_trigger_cr_enable != 0)) || ((data == STRING_CHAR_LF) && (AT_MASTER_CTX.reply_trigger_lf_enable != 0))) {
#endif
        // Set flag on current buffer.
        AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_write_idx].buffer[idx] = STRING_CHAR_NULL;
        AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_write_idx].line_end_flag = 1;
        // Switch buffer.
        AT_MASTER_CTX.reply_write_idx = (uint8_t) ((AT_MASTER_CTX.reply_write_idx + 1) % EMBEDDED_UTILS_AT_MASTER_BUFFER_DEPTH);
    }
    else {
        // Store incoming byte.
        AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_write_idx].buffer[idx] = (char_t) data;
        // Manage index.
        idx = (uint32_t) ((idx + 1) % EMBEDDED_UTILS_AT_MASTER_BUFFER_SIZE);
        AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_write_idx].size = idx;
    }
}

#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > 1)
/*******************************************************************/
static void _AT_MASTER_0_rx_irq_callback(uint8_t data) {
    _AT_MASTER_rx_irq_callback(0, data);
}
#endif

#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > 1)
/*******************************************************************/
static void _AT_MASTER_1_rx_irq_callback(uint8_t data) {
    _AT_MASTER_rx_irq_callback(1, data);
}
#endif

/*******************************************************************/
static void _AT_MASTER_flush_reply(AT_MASTER_INSTANCE_MULTIPLE uint8_t reply_index) {
    // Local variables.
    uint32_t idx = 0;
    // Flush buffer.
    for (idx = 0; idx < EMBEDDED_UTILS_AT_MASTER_BUFFER_SIZE; idx++) {
        AT_MASTER_CTX.reply[reply_index].buffer[idx] = STRING_CHAR_NULL;
    }
    AT_MASTER_CTX.reply[reply_index].size = 0;
    // Reset flag.
    AT_MASTER_CTX.reply[reply_index].line_end_flag = 0;
    // Reset parser.
    AT_MASTER_CTX.reply[reply_index].parser.buffer = (char_t*) AT_MASTER_CTX.reply[reply_index].buffer;
    AT_MASTER_CTX.reply[reply_index].parser.buffer_size = 0;
    AT_MASTER_CTX.reply[reply_index].parser.separator_index = 0;
    AT_MASTER_CTX.reply[reply_index].parser.start_index = 0;
}

/*******************************************************************/
static void _AT_MASTER_flush_replies(AT_MASTER_INSTANCE_SINGLE) {
    // Local variables.
    uint8_t idx = 0;
    // Reset replies buffers.
    for (idx = 0; idx < EMBEDDED_UTILS_AT_MASTER_BUFFER_DEPTH; idx++) {
        AT_MASTER_FLUSH_REPLY(idx);
    }
    // Reset index and count.
    AT_MASTER_CTX.reply_write_idx = 0;
    AT_MASTER_CTX.reply_read_idx = 0;
}

/*******************************************************************/
static AT_MASTER_status_t _AT_MASTER_wait_reply(AT_MASTER_INSTANCE_MULTIPLE AT_MASTER_command_t* command, AT_MASTER_data_t* data, uint8_t data_size, AT_MASTER_reply_status_t* reply_status) {
    // Local variables.
    AT_MASTER_status_t status = AT_MASTER_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    PARSER_status_t parser_status = PARSER_SUCCESS;
    uint32_t reply_time_ms = 0;
    uint32_t sequence_time_ms = 0;
    uint8_t reply_count = 0;
    char_t separator = STRING_CHAR_COMMA;
    uint8_t idx = 0;
    // Reset status.
    reply_status->all = 0;
    // Directly exit function with success if there is not data to read.
    if ((data == NULL) || (data_size == 0)) goto errors;
    // Enable receiver.
    terminal_status = TERMINAL_enable_rx(AT_MASTER_CTX.terminal_instance);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
    // Main reception loop.
    while (1) {
        // Delay.
        terminal_status = TERMINAL_delay_milliseconds(AT_MASTER_CTX.terminal_instance, AT_MASTER_REPLY_PARSING_DELAY_MS);
        TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
        // Update timers.
        reply_time_ms += AT_MASTER_REPLY_PARSING_DELAY_MS;
        sequence_time_ms += AT_MASTER_REPLY_PARSING_DELAY_MS;
        // Check write index.
        if (AT_MASTER_CTX.reply_write_idx != AT_MASTER_CTX.reply_read_idx) {
            // Check line end flag.
            if (AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].line_end_flag != 0) {
                // Increment parsing count.
                reply_count++;
                // Reset time and flag.
                reply_time_ms = 0;
                AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].line_end_flag = 0;
                // Update buffer length.
                AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].parser.buffer_size = AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].size;
                // Check error.
                parser_status = PARSER_compare(&AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].parser, PARSER_MODE_HEADER, AT_MASTER_REPLY_ERROR);
                if (parser_status == PARSER_SUCCESS) {
                    // Update output data.
                    reply_status->error_received = 1;
                    goto errors;
                }
                // Data loop.
                for (idx = 0; idx < data_size; idx++) {
                    // Update separator.
                    separator = (idx == (data_size - 1)) ? STRING_CHAR_NULL : STRING_CHAR_COMMA;
                    // Check type.
                    switch (data[idx].type) {
                    case AT_MASTER_DATA_TYPE_OK:
                        // Compare to reference string.
                        parser_status = PARSER_compare(&AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].parser, PARSER_MODE_STRICT, AT_MASTER_REPLY_OK);
                        break;
                    case AT_MASTER_DATA_TYPE_VALUE:
                        // Parse value.
                        parser_status = PARSER_get_parameter(&AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].parser, data[idx].format, separator, data[idx].value);
                        break;
                    case AT_MASTER_DATA_TYPE_BYTE_ARRAY:
                        // Parse byte array.
                        parser_status = PARSER_get_byte_array(&AT_MASTER_CTX.reply[AT_MASTER_CTX.reply_read_idx].parser, separator, data[idx].maximum_size, data[idx].exact_size, data[idx].byte_array, data[idx].extracted_size);
                        break;
                    default:
                        status = AT_MASTER_ERROR_REPLY_TYPE;
                        break;
                    }
                }
                // Check if all data have been fully parsed.
                if (parser_status == PARSER_SUCCESS) {
                    // Update status and exit.
                    reply_status->all = 0;
                    goto errors;
                }
            }
            // Update read index.
            AT_MASTER_FLUSH_REPLY(AT_MASTER_CTX.reply_read_idx);
            AT_MASTER_CTX.reply_read_idx = (uint8_t) ((AT_MASTER_CTX.reply_read_idx + 1) % EMBEDDED_UTILS_AT_MASTER_BUFFER_DEPTH);
        }
        // Exit if timeout.
        if (reply_time_ms > (command->reply_timeout_ms)) {
            // Set status to timeout if none reply has been received, otherwise the parser error code is returned.
            if (reply_count == 0) {
                reply_status->reply_timeout = 1;
            }
            else {
                reply_status->parser_error = 1;
            }
            break;
        }
        if (sequence_time_ms > (command->sequence_timeout_ms)) {
            // Set status to timeout in any case.
            reply_status->sequence_timeout = 1;
            break;
        }
    }
errors:
    TERMINAL_disable_rx(AT_MASTER_CTX.terminal_instance);
    return status;
}

/*** AT MASTER functions ***/

/*******************************************************************/
AT_MASTER_status_t AT_MASTER_init(AT_MASTER_INSTANCE_MULTIPLE AT_MASTER_configuration_t* configuration) {
    // Local variables.
    AT_MASTER_status_t status = AT_MASTER_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_MASTER_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER);
    // Check parameter.
    if (configuration == NULL) {
        status = AT_MASTER_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Init context.
    AT_MASTER_CTX.terminal_instance = (configuration->terminal_instance);
#ifdef AT_MASTER_DYNAMIC_COMMAND_ENDING
    AT_MASTER_CTX.command_ending_cr_enable = (configuration->command_ending_cr_enable);
    AT_MASTER_CTX.command_ending_lf_enable = (configuration->command_ending_lf_enable);
#endif
#ifdef AT_MASTER_DYNAMIC_REPLY_TRIGGER
    AT_MASTER_CTX.reply_trigger_cr_enable = (configuration->reply_trigger_cr_enable);
    AT_MASTER_CTX.reply_trigger_lf_enable = (configuration->reply_trigger_lf_enable);
#endif
    AT_MASTER_FLUSH_REPLIES();
    // Init terminal.
    terminal_status = TERMINAL_open(AT_MASTER_CTX.terminal_instance, AT_MASTER_BAUD_RATE, AT_MASTER_IRQ_CALLBACK);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
errors:
    return status;
}

/*******************************************************************/
AT_MASTER_status_t AT_MASTER_de_init(AT_MASTER_INSTANCE_SINGLE) {
    // Local variables.
    AT_MASTER_status_t status = AT_MASTER_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_MASTER_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER);
    // Release low level interface.
    // Release bus terminal.
    terminal_status = TERMINAL_close(AT_MASTER_CTX.terminal_instance);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
errors:
    return status;
}

/*******************************************************************/
AT_MASTER_status_t AT_MASTER_send_command(AT_MASTER_INSTANCE_MULTIPLE AT_MASTER_command_t* command, AT_MASTER_data_t* data, uint8_t data_size, AT_MASTER_reply_status_t* reply_status) {
    // Local variables.
    AT_MASTER_status_t status = AT_MASTER_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_MASTER_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER);
    // Check parameters.
    if ((command == NULL) || (reply_status == NULL)) {
        status = AT_MASTER_ERROR_NULL_PARAMETER;
        goto errors;
    }
    // Build command.
    terminal_status = TERMINAL_tx_buffer_flush(AT_MASTER_CTX.terminal_instance);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
    terminal_status = TERMINAL_tx_buffer_add_string(AT_MASTER_CTX.terminal_instance, (command->syntax));
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
#if ((defined EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_CR_ENABLE) && (defined EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_LF_ENABLE))
    terminal_status = TERMINAL_tx_buffer_add_string(AT_MASTER_CTX.terminal_instance, AT_MASTER_COMMAND_ENDING_CR_LF);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
#elif (defined EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_CR_ENABLE)
    terminal_status = TERMINAL_tx_buffer_add_string(AT_MASTER_CTX.terminal_instance, AT_MASTER_COMMAND_ENDING_CR);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
#elif (defined EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_LF_ENABLE)
    terminal_status = TERMINAL_tx_buffer_add_string(AT_MASTER_CTX.terminal_instance, AT_MASTER_COMMAND_ENDING_LF);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
#else
    if (AT_MASTER_CTX.command_ending_cr_enable != 0) {
        terminal_status = TERMINAL_tx_buffer_add_string(AT_MASTER_CTX.terminal_instance, AT_MASTER_COMMAND_ENDING_CR);
        TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
    }
    if (AT_MASTER_CTX.command_ending_lf_enable != 0) {
        terminal_status = TERMINAL_tx_buffer_add_string(AT_MASTER_CTX.terminal_instance, AT_MASTER_COMMAND_ENDING_LF);
        TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
    }
#endif
    // Reset replies.
    AT_MASTER_FLUSH_REPLIES();
    // Send command.
    terminal_status = TERMINAL_tx_buffer_send(AT_MASTER_CTX.terminal_instance);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
    // Wait for slave reply.
    status = AT_MASTER_WAIT_REPLY(command, data, data_size, reply_status);
    if (status != AT_MASTER_SUCCESS) goto errors;
errors:
    return status;
}

#ifdef EMBEDDED_UTILS_TERMINAL_MODE_BUS
/*******************************************************************/
AT_MASTER_status_t AT_MASTER_set_destination_address(AT_MASTER_INSTANCE_MULTIPLE uint8_t destination_address) {
    // Local variables.
    AT_MASTER_status_t status = AT_MASTER_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_MASTER_CHECK_INSTANCE(>= EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER);
    // Set address.
    terminal_status = TERMINAL_set_destination_address(AT_MASTER_CTX.terminal_instance, destination_address);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
errors:
    return status;
}
#endif

/*******************************************************************/
AT_MASTER_status_t AT_MASTER_delay_milliseconds(AT_MASTER_INSTANCE_MULTIPLE uint32_t delay_ms) {
    // Local variables.
    AT_MASTER_status_t status = AT_MASTER_SUCCESS;
    TERMINAL_status_t terminal_status = TERMINAL_SUCCESS;
    // Check instance.
    AT_MASTER_CHECK_INSTANCE();
    // Perform delay.
    terminal_status = TERMINAL_delay_milliseconds(AT_MASTER_CTX.terminal_instance, delay_ms);
    TERMINAL_exit_error(AT_MASTER_ERROR_BASE_TERMINAL);
errors:
    return status;
}

/*** AT MASTER compilation flags check ***/

#if (EMBEDDED_UTILS_TERMINAL_INSTANCES_NUMBER == 0)
#error "embedded-utils: Terminal instance missing for AT master driver"
#endif
#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > AT_MASTER_INSTANCES_NUMBER_MAX)
#error "embedded-utils: Two many AT master instances"
#endif

#endif /* EMBEDDED_UTILS_AT_MASTER_DRIVER_DISABLE */
