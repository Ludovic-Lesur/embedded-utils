/*
 * at_master.h
 *
 *  Created on: 17 dec. 2026
 *      Author: Ludo
 */

#ifndef __AT_MASTER_H__
#define __AT_MASTER_H__

#ifndef EMBEDDED_UTILS_DISABLE_FLAGS_FILE
#include "embedded_utils_flags.h"
#endif
#include "error.h"
#include "terminal.h"
#include "types.h"

/*** AT MASTER structures ***/

/*!******************************************************************
 * \enum AT_MASTER_status_t
 * \brief UNA driver error codes.
 *******************************************************************/
typedef enum {
    // Driver errors.
    AT_MASTER_SUCCESS = 0,
    AT_MASTER_ERROR_INSTANCE,
    AT_MASTER_ERROR_NULL_PARAMETER,
    AT_MASTER_ERROR_REPLY_TYPE,
    // Low level drivers errors.
    AT_MASTER_ERROR_BASE_TERMINAL = ERROR_BASE_STEP,
    // Last base value.
    AT_MASTER_ERROR_BASE_LAST = (AT_MASTER_ERROR_BASE_TERMINAL + TERMINAL_ERROR_BASE_LAST),
} AT_MASTER_status_t;

#if (!(defined EMBEDDED_UTILS_AT_MASTER_DRIVER_DISABLE) && (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER > 0))

/*** AT MASTER macros ***/

#if (EMBEDDED_UTILS_AT_MASTER_INSTANCES_NUMBER == 1)
#define AT_MASTER_INSTANCE_SINGLE
#define AT_MASTER_INSTANCE_MULTIPLE
#define AT_MASTER_INIT(c)                       AT_MASTER_init(c)
#define AT_MASTER_DE_INIT()                     AT_MASTER_de_init()
#define AT_MASTER_SEND_COMMAND(c, d, s, r)      AT_MASTER_send_command(c, d, s, r)
#define AT_MASTER_SET_DESTINATION_ADDRESS(a)    AT_MASTER_set_destination_address(a)
#define AT_MASTER_DELAY_MILLISECONDS(d)         AT_MASTER_delay_milliseconds(d)
#define AT_MASTER_CHECK_INSTANCE(condition)
#define AT_MASTER_EXIT_INSTANCE(condition)
#else
#define AT_MASTER_INSTANCE_SINGLE               uint8_t instance
#define AT_MASTER_INSTANCE_MULTIPLE             uint8_t instance,
#define AT_MASTER_INIT(c)                       AT_MASTER_init(AT_MASTER_INSTANCE, c)
#define AT_MASTER_DE_INIT()                     AT_MASTER_de_init(AT_MASTER_INSTANCE)
#define AT_MASTER_SEND_COMMAND(c, d, s, r)      AT_MASTER_send_command(AT_MASTER_INSTANCE, c, d, s, r)
#define AT_MASTER_SET_DESTINATION_ADDRESS(a)    AT_MASTER_set_destination_address(AT_MASTER_INSTANCE, a)
#define AT_MASTER_DELAY_MILLISECONDS(d)         AT_MASTER_delay_milliseconds(AT_MASTER_INSTANCE, d)
#define AT_MASTER_CHECK_INSTANCE(condition)     { if (instance condition) { status = AT_MASTER_ERROR_INSTANCE; goto errors; } }
#define AT_MASTER_EXIT_INSTANCE(condition)      { if (instance condition) { return; } }
#endif
#if (!(defined EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_CR_ENABLE) && !(defined EMBEDDED_UTILS_AT_MASTER_COMMAND_ENDING_LF_ENABLE))
#define AT_MASTER_DYNAMIC_COMMAND_ENDING
#endif
#if (!(defined EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_CR_ENABLE) && !(defined EMBEDDED_UTILS_AT_MASTER_REPLY_TRIGGER_LF_ENABLE))
#define AT_MASTER_DYNAMIC_REPLY_TRIGGER
#endif

/*!******************************************************************
 * \fn AT_MASTER_configuration_t
 * \brief AT MASTER configuration structure.
 *******************************************************************/
typedef struct {
    uint8_t terminal_instance;
#ifndef EMBEDDED_UTILS_AT_MASTER_BAUD_RATE
    uint32_t terminal_baud_rate;
#endif
#ifdef AT_MASTER_DYNAMIC_COMMAND_ENDING
    uint8_t command_ending_cr_enable;
    uint8_t command_ending_lf_enable;
#endif
#ifdef AT_MASTER_DYNAMIC_REPLY_TRIGGER
    uint8_t reply_trigger_cr_enable;
    uint8_t reply_trigger_lf_enable;
#endif
} AT_MASTER_configuration_t;

/*!******************************************************************
 * \struct AT_MASTER_command_t
 * \brief AT command structure.
 *******************************************************************/
typedef struct {
    char_t* syntax;
    uint32_t reply_timeout_ms;
    uint32_t sequence_timeout_ms;
} AT_MASTER_command_t;

/*!******************************************************************
 * \enum AT_MASTER_data_type_t
 * \brief AT read data type.
 *******************************************************************/
typedef enum {
    AT_MASTER_DATA_TYPE_OK = 0,
    AT_MASTER_DATA_TYPE_VALUE,
    AT_MASTER_DATA_TYPE_BYTE_ARRAY,
    AT_MASTER_DATA_TYPE_LAST
} AT_MASTER_data_type_t;

/*!******************************************************************
 * \struct AT_MASTER_data_t
 * \brief AT read data structure.
 *******************************************************************/
typedef struct {
    AT_MASTER_data_type_t type;
    // Fields for value type.
    STRING_format_t format;
    int32_t* value;
    // Fields for byte array type.
    uint32_t maximum_size;
    uint8_t exact_size;
    uint8_t* byte_array;
    uint32_t* extracted_size;
} AT_MASTER_data_t;

/*!******************************************************************
 * \union AT_MASTER_reply_status_t
 * \brief AT reply status.
 *******************************************************************/
typedef union {
    uint8_t all;
    struct {
        unsigned unused :3;
        unsigned sequence_timeout :1;
        unsigned reply_timeout :1;
        unsigned parser_error :1;
        unsigned error_received :1;
    } __attribute__((scalar_storage_order("big-endian"))) __attribute__((packed));
} AT_MASTER_reply_status_t;

/*** AT MASTER functions ***/

/*!******************************************************************
 * \fn AT_MASTER_status_t AT_MASTER_init(AT_MASTER_INSTANCE_MULTIPLE AT_MASTER_configuration_t* configuration)
 * \brief Initialize AT command master.
 * \param[in]   instance: AT instance to use.
 * \param[in]   configuration: Pointer to the configuration structure.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_MASTER_status_t AT_MASTER_init(AT_MASTER_INSTANCE_MULTIPLE AT_MASTER_configuration_t* configuration);

/*!******************************************************************
 * \fn AT_MASTER_status_t AT_MASTER_de_init(AT_MASTER_INSTANCE_SINGLE)
 * \brief Release AT command master.
 * \param[in]   instance: AT instance to use.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_MASTER_status_t AT_MASTER_de_init(AT_MASTER_INSTANCE_SINGLE);

/*!******************************************************************
 * \fn AT_MASTER_status_t AT_MASTER_send_command(AT_MASTER_INSTANCE_MULTIPLE const AT_MASTER_command_t* command, AT_MASTER_data_t* data, uint8_t data_size, AT_MASTER_reply_status_t* reply_status)
 * \brief Send a command over AT master interface.
 * \param[in]   instance: AT instance to use.
 * \param[in]   command: Pointer to the command parameters.
 * \param[in]   data_size: Number of expected comma-separated data to receive.
 * \param[out]  data: Pointer to the received data.
 * \param[out]  reply_status: Pointer to the transfer status.
 * \retval      Function execution status.
 *******************************************************************/
AT_MASTER_status_t AT_MASTER_send_command(AT_MASTER_INSTANCE_MULTIPLE AT_MASTER_command_t* command, AT_MASTER_data_t* data, uint8_t data_size, AT_MASTER_reply_status_t* reply_status);

#ifdef EMBEDDED_UTILS_TERMINAL_MODE_BUS
/*!******************************************************************
 * \fn AT_MASTER_status_t AT_MASTER_set_destination_address(AT_MASTER_INSTANCE_MULTIPLE uint8_t destination_address)
 * \brief Set destination address.
 * \param[in]   instance: AT instance to use.
 * \param[in]   destination_address: Address to use when sending a command
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_MASTER_status_t AT_MASTER_set_destination_address(AT_MASTER_INSTANCE_MULTIPLE uint8_t destination_address);
#endif

/*!******************************************************************
 * \fn AT_MASTER_status_t AT_MASTER_delay_milliseconds(AT_MASTER_INSTANCE_MULTIPLE uint32_t delay_ms)
 * \brief Delay function.
 * \param[in]   instance: AT instance to use.
 * \param[in]   delay_ms: Delay to wait in ms.
 * \param[out]  none
 * \retval      Function execution status.
 *******************************************************************/
AT_MASTER_status_t AT_MASTER_delay_milliseconds(AT_MASTER_INSTANCE_MULTIPLE uint32_t delay_ms);

/*******************************************************************/
#define AT_MASTER_exit_error(base) { ERROR_check_exit(at_master_status, AT_MASTER_SUCCESS, base) }

/*******************************************************************/
#define AT_MASTER_stack_error(base) { ERROR_check_stack(at_master_status, AT_MASTER_SUCCESS, base) }

/*******************************************************************/
#define AT_MASTER_stack_exit_error(base, code) { ERROR_check_stack_exit(at_master_status, AT_MASTER_SUCCESS, base, code) }

#endif /* EMBEDDED_UTILS_AT_MASTER_DRIVER_DISABLE */

#endif /* __AT_MASTER_H__ */
