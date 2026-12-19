/*
 * at_slave.h
 *
 *  Created on: 03 nov. 2024
 *      Author: Ludo
 */

#ifndef __AT_SLAVE_H__
#define __AT_SLAVE_H__

#ifndef EMBEDDED_UTILS_DISABLE_FLAGS_FILE
#include "embedded_utils_flags.h"
#endif
#include "error.h"
#include "parser.h"
#include "terminal.h"
#include "types.h"

/*** AT SLAVE structures ***/

/*!******************************************************************
 * \enum AT_SLAVE_status_t
 * \brief AT slave driver error codes.
 *******************************************************************/
typedef enum {
    // Driver errors.
    AT_SLAVE_SUCCESS = 0,
    AT_SLAVE_ERROR_INSTANCE,
    AT_SLAVE_ERROR_NULL_PARAMETER,
    AT_SLAVE_ERROR_COMMANDS_LIST_FULL,
    AT_SLAVE_ERROR_COMMANDS_LIST_NOT_FOUND,
    AT_SLAVE_ERROR_UNKOWN_COMMAND,
    AT_SLAVE_ERROR_COMMAND_EXECUTION,
    // Low level drivers errors.
    AT_SLAVE_ERROR_BASE_TERMINAL = ERROR_BASE_STEP,
    AT_SLAVE_ERROR_BASE_PARSER = (AT_SLAVE_ERROR_BASE_TERMINAL + TERMINAL_ERROR_BASE_LAST),
    // Last base value.
    AT_SLAVE_ERROR_BASE_LAST = (AT_SLAVE_ERROR_BASE_PARSER + PARSER_ERROR_BASE_LAST)
} AT_SLAVE_status_t;

#if (!(defined EMBEDDED_UTILS_AT_SLAVE_DRIVER_DISABLE) && (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER > 0))

/*** AT SLAVE macros ***/

#if (EMBEDDED_UTILS_AT_SLAVE_INSTANCES_NUMBER == 1)
#define AT_SLAVE_INSTANCE_SINGLE
#define AT_SLAVE_INSTANCE_MULTIPLE
#define AT_SLAVE_INIT(c, p)                     AT_SLAVE_init(c, p)
#define AT_SLAVE_DE_INIT()                      AT_SLAVE_de_init()
#define AT_SLAVE_PROCESS()                      AT_SLAVE_process()
#define AT_SLAVE_REGISTER_COMMAND(c)            AT_SLAVE_register_command(c)
#define AT_SLAVE_UNREGISTER_COMMAND(c)          AT_SLAVE_unregister_command(c)
#define AT_SLAVE_DELAY_MILLISECONDS(d)          AT_SLAVE_delay_milliseconds(d)
#define AT_SLAVE_REPLY_ADD_STRING(s)            AT_SLAVE_reply_add_string(s)
#define AT_SLAVE_REPLY_ADD_INTEGER(v, f, p)     AT_SLAVE_reply_add_integer(v, f, p)
#define AT_SLAVE_REPLY_BYTE_ARRAY(d, s, p)      AT_SLAVE_reply_add_byte_array(d, s, p)
#define AT_SLAVE_REPLY_SEND()                   AT_SLAVE_reply_send()
#define AT_SLAVE_CHECK_INSTANCE(condition)
#define AT_SLAVE_EXIT_INSTANCE(condition)
#else
#define AT_SLAVE_INSTANCE_SINGLE                uint8_t instance
#define AT_SLAVE_INSTANCE_MULTIPLE              uint8_t instance,
#define AT_SLAVE_INIT(c, p)                     AT_SLAVE_init(AT_SLAVE_INSTANCE, c, p)
#define AT_SLAVE_DE_INIT()                      AT_SLAVE_de_init(AT_SLAVE_INSTANCE)
#define AT_SLAVE_PROCESS()                      AT_SLAVE_process(AT_SLAVE_INSTANCE)
#define AT_SLAVE_REGISTER_COMMAND(c)            AT_SLAVE_register_command(AT_SLAVE_INSTANCE, c)
#define AT_SLAVE_UNREGISTER_COMMAND(c)          AT_SLAVE_unregister_command(AT_SLAVE_INSTANCE, c)
#define AT_SLAVE_DELAY_MILLISECONDS(d)          AT_SLAVE_delay_milliseconds(AT_SLAVE_INSTANCE, d)
#define AT_SLAVE_REPLY_ADD_STRING(s)            AT_SLAVE_reply_add_string(AT_SLAVE_INSTANCE, s)
#define AT_SLAVE_REPLY_ADD_INTEGER(v, f, p)     AT_SLAVE_reply_add_integer(AT_SLAVE_INSTANCE, v, f, p)
#define AT_SLAVE_REPLY_BYTE_ARRAY(d, s, p)      AT_SLAVE_reply_add_byte_array(AT_SLAVE_INSTANCE, d, s, p)
#define AT_SLAVE_REPLY_SEND()                   AT_SLAVE_reply_send(AT_SLAVE_INSTANCE)
#define AT_SLAVE_CHECK_INSTANCE(condition)      { if (instance condition) { status = AT_SLAVE_ERROR_INSTANCE; goto errors; } }
#define AT_SLAVE_EXIT_INSTANCE(condition)       { if (instance condition) { return; } }
#endif
#if (!(defined EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_CR_ENABLE) && !(defined EMBEDDED_UTILS_AT_SLAVE_COMMAND_TRIGGER_LF_ENABLE))
#define AT_SLAVE_DYNAMIC_COMMAND_TRIGGER
#endif
#if (!(defined EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_CR_ENABLE) && !(defined EMBEDDED_UTILS_AT_SLAVE_REPLY_ENDING_LF_ENABLE))
#define AT_SLAVE_DYNAMIC_REPLY_ENDING
#endif

/*!******************************************************************
 * \fn AT_SLAVE_process_callback_t
 * \brief AT command process callback.
 *******************************************************************/
typedef void (*AT_SLAVE_process_callback_t)(AT_SLAVE_INSTANCE_SINGLE);

/*!******************************************************************
 * \fn AT_SLAVE_command_callback_t
 * \brief AT command execution callback.
 *******************************************************************/
typedef AT_SLAVE_status_t (*AT_SLAVE_command_callback_t)(AT_SLAVE_INSTANCE_SINGLE);

/*!******************************************************************
 * \struct AT_SLAVE_configuration_t
 * \brief AT driver configuration structure.
 *******************************************************************/
typedef struct {
    uint8_t terminal_instance;
#ifndef EMBEDDED_UTILS_AT_SLAVE_BAUD_RATE
    uint32_t terminal_baud_rate;
#endif
#ifdef AT_SLAVE_DYNAMIC_COMMAND_TRIGGER
    uint8_t command_trigger_cr_enable;
    uint8_t command_trigger_lf_enable;
#endif
#ifdef AT_SLAVE_DYNAMIC_REPLY_ENDING
    uint8_t reply_ending_cr_enable;
    uint8_t reply_ending_lf_enable;
#endif
    AT_SLAVE_process_callback_t process_callback;
} AT_SLAVE_configuration_t;

/*!******************************************************************
 * \struct AT_SLAVE_command_t
 * \brief AT command structure.
 *******************************************************************/
typedef struct {
    const char_t* syntax;
    const char_t* parameters;
    const char_t* description;
    AT_SLAVE_command_callback_t callback;
} AT_SLAVE_command_t;

/*** AT SLAVE functions ***/

/*!******************************************************************
 * \fn AT_SLAVE_status_t AT_SLAVE_init(AT_SLAVE_INSTANCE_MULTIPLE AT_SLAVE_configuration_t* configuration, PARSER_context_t** parser_context_ptr)
 * \brief Initialize AT command slave.
 * \param[in]   instance: AT instance to use.
 * \param[in]   configuration: Pointer to the AT configuration structure.
 * \param[out]  parser_context_ptr: Pointer which will be set to the internal AT parser.
 * \retval      Function execution status.
 *******************************************************************/
AT_SLAVE_status_t AT_SLAVE_init(AT_SLAVE_INSTANCE_MULTIPLE AT_SLAVE_configuration_t* configuration, PARSER_context_t** parser_context_ptr);

/*!******************************************************************
 * \fn AT_SLAVE_status_t AT_SLAVE_de_init(AT_SLAVE_INSTANCE_SINGLE)
 * \brief Release AT command slave.
 * \param[in]   instance: AT instance to use.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_SLAVE_status_t AT_SLAVE_de_init(AT_SLAVE_INSTANCE_SINGLE);

/*!******************************************************************
 * \fn AT_SLAVE_status_t AT_SLAVE_process(AT_SLAVE_INSTANCE_SINGLE)
 * \brief Process AT command slave.
 * \param[in]   none
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_SLAVE_status_t AT_SLAVE_process(AT_SLAVE_INSTANCE_SINGLE);

/*!******************************************************************
 * \fn AT_SLAVE_status_t AT_SLAVE_register_command(AT_SLAVE_INSTANCE_MULTIPLE const AT_SLAVE_command_t* command)
 * \brief Register an AT command.
 * \param[in]   instance: AT instance to use.
 * \param[in]   command: Pointer to the command to register.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_SLAVE_status_t AT_SLAVE_register_command(AT_SLAVE_INSTANCE_MULTIPLE const AT_SLAVE_command_t* command);

/*!******************************************************************
 * \fn AT_SLAVE_status_t AT_SLAVE_unregister_command(AT_SLAVE_INSTANCE_MULTIPLE const AT_SLAVE_command_t* command)
 * \brief Unregister an AT command.
 * \param[in]   instance: AT instance to use.
 * \param[in]   command: Pointer to the command to unregister.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_SLAVE_status_t AT_SLAVE_unregister_command(AT_SLAVE_INSTANCE_MULTIPLE const AT_SLAVE_command_t* command);

/*!******************************************************************
 * \fn AT_SLAVE_status_t AT_SLAVE_delay_milliseconds(AT_SLAVE_INSTANCE_MULTIPLE uint32_t delay_ms)
 * \brief Delay function.
 * \param[in]   instance: AT instance to use.
 * \param[in]   delay_ms: Delay to wait in ms.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_SLAVE_status_t AT_SLAVE_delay_milliseconds(AT_SLAVE_INSTANCE_MULTIPLE uint32_t delay_ms);

/*!******************************************************************
 * \fn void AT_SLAVE_reply_add_string(AT_SLAVE_INSTANCE_MULTIPLE char_t* str)
 * \brief Add a message to the reply buffer.
 * \param[in]   str: null-terminated string to print.
 * \param[out]  none
 * \retval      none
 *******************************************************************/
void AT_SLAVE_reply_add_string(AT_SLAVE_INSTANCE_MULTIPLE char_t* str);

/*!******************************************************************
 * \fn void AT_SLAVE_reply_add_integer(AT_SLAVE_INSTANCE_MULTIPLE int32_t value, STRING_format_t format, uint8_t print_prefix)
 * \brief Add an integer to the reply buffer.
 * \param[in]   instance: AT instance to use.
 * \param[in]   value: Integer to print.
 * \param[in]   format: Format of the output string.
 * \param[in]   print_prefix: Print the base prefix if non zero.
 * \param[out]  none
 * \retval      none
 *******************************************************************/
void AT_SLAVE_reply_add_integer(AT_SLAVE_INSTANCE_MULTIPLE int32_t value, STRING_format_t format, uint8_t print_prefix);

/*!******************************************************************
 * \fn void AT_SLAVE_reply_add_byte_array(AT_SLAVE_INSTANCE_MULTIPLE uint8_t instance, uint8_t* data, uint32_t data_size_bytes, uint8_t print_prefix)
 * \brief Add a byte array to the reply buffer.
 * \param[in]   instance: AT instance to use.
 * \param[in]   data: Byte array to print.
 * \param[in]   data_size_bytes: Size of the input byte array.
 * \param[in]   print_prefix: Print the base prefix if non zero.
 * \param[out]  none
 * \retval      none
 *******************************************************************/
void AT_SLAVE_reply_add_byte_array(AT_SLAVE_INSTANCE_MULTIPLE uint8_t* data, uint32_t data_size_bytes, uint8_t print_prefix);

/*!******************************************************************
 * \fn void AT_SLAVE_reply_send(AT_SLAVE_INSTANCE_SINGLE)
 * \brief Send the reply buffer.
 * \param[in]   instance: AT instance to use.
 * \param[out]  none
 * \retval      none
 *******************************************************************/
void AT_SLAVE_reply_send(AT_SLAVE_INSTANCE_SINGLE);

/*******************************************************************/
#define AT_SLAVE_exit_error(base) { ERROR_check_exit(at_slave_status, AT_SLAVE_SUCCESS, base) }

/*******************************************************************/
#define AT_SLAVE_stack_error(base) { ERROR_check_stack(at_slave_status, AT_SLAVE_SUCCESS, base) }

/*******************************************************************/
#define AT_SLAVE_stack_exit_error(base, code) { ERROR_check_stack_exit(at_slave_status, AT_SLAVE_SUCCESS, base, code) }

#endif /* EMBEDDED_UTILS_AT_SLAVE_DRIVER_DISABLE */

#endif /* __AT_SLAVE_H__ */
