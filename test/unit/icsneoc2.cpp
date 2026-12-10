#include <gtest/gtest.h>
#include <icsneo/icsneoc2.h>
#include <icsneo/icsneoc2settings.h>
#include <icsneo/icsneoc2messages.h>
#include "../../api/icsneoc2/icsneoc2_internal.h"
#include <icsneo/device/devicefinder.h>
#include <icsneo/device/devicetype.h>
#include <icsneo/device/chipid.h>
#include <icsneo/communication/message/linmessage.h>
#include <icsneo/communication/message/uartmessage.h>
#include <icsneo/communication/message/canmessage.h>
#include <icsneo/communication/message/canerrormessage.h>
#include <icsneo/communication/message/apperrormessage.h>
#include <icsneo/communication/message/ethernetstatusmessage.h>
#include <icsneo/communication/message/filter/messagefilter.h>


#include <vector>
#include <tuple>

// Forward declare the safe_str_copy function for testing
extern bool safe_str_copy(char* dest, size_t* dest_size, std::string_view src);

TEST(icsneoc2, test_safe_str_copy)
{
	char buffer[10] = {0};
	size_t buffer_size = sizeof(buffer);

	// Test normal copy
	ASSERT_TRUE(safe_str_copy(buffer, &buffer_size, "test"));
	ASSERT_STREQ(buffer, "test");
	ASSERT_EQ(buffer_size, 4);

	// Test copy with string too long - buffer should be null terminated, buffer_size should reflect truncated length
	buffer_size = sizeof(buffer);
	ASSERT_FALSE(safe_str_copy(buffer, &buffer_size, "this is a very long string")) << buffer << ": " << buffer_size;
	ASSERT_EQ(buffer[sizeof(buffer) - 1], '\0');
	ASSERT_STREQ(buffer, "this is a");
	ASSERT_EQ(buffer_size, 9); // truncated to buffer capacity - 1
	ASSERT_EQ(buffer[sizeof(buffer) - 1], '\0');

	// Test null parameters - buffer_size should be unmodified on failure
	buffer_size = sizeof(buffer);
	ASSERT_FALSE(safe_str_copy(NULL, &buffer_size, "test"));
	ASSERT_EQ(buffer_size, sizeof(buffer));
	ASSERT_FALSE(safe_str_copy(buffer, NULL, "test"));
	ASSERT_FALSE(safe_str_copy(NULL, NULL, "test"));

	// Test empty string
	buffer_size = sizeof(buffer);
	memset(buffer, 0xCA, sizeof(buffer));
	ASSERT_TRUE(safe_str_copy(buffer, &buffer_size, ""));
	ASSERT_STREQ(buffer, "");
	ASSERT_EQ(buffer_size, 0);
	// Make sure the rest of the buffer is untouched (should be 0xCA)
	for (size_t i = buffer_size + 1; i < sizeof(buffer) - 1; ++i)
	{
		ASSERT_EQ(buffer[i], '\xCA') << i << ") '" << buffer << "': " << buffer_size;
	}

	// Test string that fits exactly
	buffer_size = sizeof(buffer);
	ASSERT_TRUE(safe_str_copy(buffer, &buffer_size, "123456789"));
	ASSERT_STREQ(buffer, "123456789");
	ASSERT_EQ(buffer_size, 9);
	ASSERT_EQ(buffer[sizeof(buffer) - 1], '\0');

	// Test zero-size buffer - should always fail and write nothing
	char tiny0[1] = {0};
	buffer_size = 0;
	ASSERT_FALSE(safe_str_copy(tiny0, &buffer_size, "test"));
	ASSERT_FALSE(safe_str_copy(tiny0, &buffer_size, ""));

	// Test single-byte buffer (room for null terminator only)
	char tiny1[1];
	buffer_size = sizeof(tiny1);
	memset(tiny1, 0xFF, sizeof(tiny1));
	ASSERT_FALSE(safe_str_copy(tiny1, &buffer_size, "test")); // non-empty: truncates to just '\0'
	ASSERT_EQ(tiny1[0], '\0');

	// Test single-byte buffer with empty string - should succeed and write just the null terminator
	buffer_size = sizeof(tiny1);
	memset(tiny1, 0xFF, sizeof(tiny1));
	ASSERT_TRUE(safe_str_copy(tiny1, &buffer_size, "")); // empty string fits exactly
	ASSERT_EQ(tiny1[0], '\0');
	ASSERT_EQ(buffer_size, 0);
}

TEST(icsneoc2, test_icsneoc2_device_enumerate)
{
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_enumerate(0, NULL));

	icsneoc2_device_info_t* devices = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_device_enumerate(0, &devices));
	icsneoc2_enumeration_free(devices);
}

TEST(icsneoc2, test_icsneoc2_supported_devices_enumerate)
{
	icsneoc2_supported_device_t* supported_devices = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_supported_devices_enumerate(&supported_devices));
	ASSERT_NE(nullptr, supported_devices);
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_supported_device_get(supported_devices, nullptr));

	const auto& expected_devices = icsneo::DeviceFinder::GetSupportedDevices();
	size_t count = 0;
	for(icsneoc2_supported_device_t* cur = supported_devices; cur != nullptr; cur = icsneoc2_supported_devices_next(cur)) {
		ASSERT_LT(count, expected_devices.size());

		icsneoc2_devicetype_t device_type = 0;
		ASSERT_EQ(icsneoc2_error_success, icsneoc2_supported_device_get(cur, &device_type));
		ASSERT_EQ(static_cast<icsneoc2_devicetype_t>(expected_devices[count].getDeviceType()), device_type);

		char name[ICSNEO_DEVICETYPE_LONGEST_NAME] = {0};
		size_t name_len = sizeof(name);
		ASSERT_EQ(icsneoc2_error_success, icsneoc2_device_type_name_get(device_type, name, &name_len));
		ASSERT_STREQ(icsneo::DeviceType::GetGenericProductName(expected_devices[count].getDeviceType()), name);

		count++;
	}

	ASSERT_EQ(expected_devices.size(), count);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_supported_devices_free(supported_devices));
}

TEST(icsneoc2, test_icsneoc2_device_is_valid)
{
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_is_valid(NULL));
}

TEST(icsneoc2, test_icsneoc2_mac_address_get_query_length)
{
	icsneoc2_mac_addr_entry_t mac_address = {};
	size_t value_length = 0;

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_mac_address_get(&mac_address, NULL, &value_length));
	ASSERT_EQ(ICSNEO_MAC_ADDRESS_LEN, value_length);
}

TEST(icsneoc2, test_icsneoc2_mac_address_get_truncated_length)
{
	icsneoc2_mac_addr_entry_t mac_address = {};
	const uint8_t expected[ICSNEO_MAC_ADDRESS_LEN] = {0x00, 0xFC, 0x70, 0x1E, 0x18, 0x70};
	std::copy(std::begin(expected), std::end(expected), mac_address.address);

	uint8_t value[3] = {};
	size_t value_length = sizeof(value);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_mac_address_get(&mac_address, value, &value_length));
	ASSERT_EQ(sizeof(value), value_length);
	ASSERT_EQ(0, memcmp(expected, value, sizeof(value)));
}

TEST(icsneoc2, test_icsneoc2_error_invalid_parameters_and_invalid_device)
{
	bool placeholderBool = false;
	uint8_t placeholderInteger8 = 0;
	uint32_t placeholderInteger32 = 0;
	int64_t placeholderInteger64 = 0;
	uint64_t placeholderUnsignedInteger64 = 0;
	size_t placeholderSizeT = 0;
	char placeholderStr[255] = {0};
	icsneoc2_event_t *eventPlaceHolder = nullptr;
	icsneoc2_lin_mode_t placeholderLinMode = 0;
	icsneoc2_ae_link_mode_t placeholderAeLinkMode = 0;
	icsneoc2_eth_phy_link_mode_t placeholderEthPhyLinkMode = 0;
	icsneoc2_eth_phy_link_mode_t* placeholderEthPhyLinkModePtr = nullptr;
	icsneoc2_misc_io_analog_voltage_t placeholderMiscIoAnalogVoltage = 0;
	icsneoc2_linux_configuration_port_t placeholderLinuxConfigPort = 0;

	// All of these don't have a device parameter
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_enumerate(0, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_supported_devices_enumerate(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_supported_devices_free(NULL));
	ASSERT_EQ(nullptr, icsneoc2_supported_devices_next(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_supported_device_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_network_type_name_get(0, NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_event_description_get(eventPlaceHolder, placeholderStr, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_event_get(NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_type_name_get(0, NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_error_code_get(0, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_netid_name_get(0, NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_can_create(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_free(NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_data_get(NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_data_set(NULL, NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_timestamp_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_timestamp_set(NULL, 0));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_netid_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_netid_set(NULL, 0));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_network_type_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_transmit(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_error(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_valid(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_can_error(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_can_error_props_get(NULL, NULL, NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_app_error(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_app_error_props_get(NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_app_error_string_get(NULL, NULL, NULL));

	// LIN message NULL parameter checks
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_lin(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_create(NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_props_get(NULL, NULL, NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_props_set(NULL, NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_wakeup_width_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_wakeup_width_set(NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_err_flags_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_status_flags_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_lin_calc_checksum(NULL));

	// UART message NULL parameter checks
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_uart(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_uart_create(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_uart_props_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_uart_props_set(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_uart_err_flags_get(NULL, NULL));

	// Test utility functions with NULL parameters
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_version_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_serial_num_to_string(0, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_serial_string_to_num(NULL, 0, NULL));

	// Test new enumeration/info accessors with NULL parameters
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_info_serial_get(NULL, placeholderStr, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_info_type_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_info_type_name_get(NULL, placeholderStr, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_info_description_get(NULL, placeholderStr, &placeholderSizeT));

	// Test open/close with NULL parameters
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_create(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_free(NULL));
	
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_open(NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_open_serial(NULL, 0, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_open_first(0, 0, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_close(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_description_get(NULL, placeholderStr, &placeholderSizeT));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_go_online(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_is_online(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_is_online_supported(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_is_valid(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_is_open(NULL, &placeholderBool));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_rtc_get(NULL, (int64_t *)&placeholderUnsignedInteger64));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_rtc_set(NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_serial_get(NULL, placeholderStr, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_product_name_get(NULL, placeholderStr, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_pcb_serial_get(NULL, &placeholderInteger8, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_mac_addresses_enumerate(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_mac_network_id_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_mac_address_get(NULL, &placeholderInteger8, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_mac_addresses_free(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supports_tc10(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_tc10_wake_request(NULL, icsneoc2_netid_dwcan_01));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_tc10_sleep_request(NULL, icsneoc2_netid_dwcan_01));
	{
		icsneoc2_tc10_sleep_status_t sleep_s = icsneoc2_tc10_sleep_status_no_sleep_received;
		icsneoc2_tc10_wake_status_t wake_s = icsneoc2_tc10_wake_status_no_wake_received;
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_tc10_status_get(NULL, icsneoc2_netid_dwcan_01, &sleep_s, &wake_s));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_tc10_status_get(NULL, icsneoc2_netid_dwcan_01, NULL, NULL));
	}
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supports_reboot(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_reboot(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_netid_network_type_get(icsneoc2_netid_dwcan_01, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_timestamp_resolution_get(NULL, &placeholderInteger32));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_digital_io_get(NULL, 0, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_digital_io_set(NULL, 0, 0, false));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_type_get(NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_message_polling_limit_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_message_polling_limit_set(NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_message_get(NULL, NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_message_transmit(NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_apply_defaults(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_apply(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_refresh(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_baudrate_get(NULL, 0, &placeholderInteger64));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_baudrate_set(NULL, 0, placeholderInteger64));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_canfd_baudrate_get(NULL, 0, &placeholderInteger64));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_canfd_baudrate_set(NULL, 0, placeholderInteger64));
	{
		icsneoc2_can_tq_timing_t timing = {};
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_can_tq_timing_get(NULL, 0, &timing));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_can_tq_timing_get(NULL, 0, NULL));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_can_tq_timing_set(NULL, 0, &timing));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_can_tq_timing_set(NULL, 0, NULL));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_canfd_tq_timing_get(NULL, 0, &timing));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_canfd_tq_timing_get(NULL, 0, NULL));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_canfd_tq_timing_set(NULL, 0, &timing));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_canfd_tq_timing_set(NULL, 0, NULL));
	}
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_is_supported(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_can_enable(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_is_enabled(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_set(NULL, 0, false));
	{
		icsneoc2_termination_group_t* placeholderGroups = nullptr;
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_groups_enumerate(NULL, &placeholderGroups, &placeholderSizeT));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_termination_group_networks_get(NULL, NULL, &placeholderSizeT));
		ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_groups_free(NULL));
		ASSERT_EQ(nullptr, icsneoc2_termination_group_next(NULL));
	}
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_commander_resistor_enabled(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_commander_resistor_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_lin_mode_get(NULL, 0, &placeholderLinMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_lin_mode_set(NULL, 0, placeholderLinMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_lin_commander_response_time_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_lin_commander_response_time_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_enable_get(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_enable_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_mode_get(NULL, 0, &placeholderAeLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_mode_set(NULL, 0, placeholderAeLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_speed_get(NULL, 0, &placeholderEthPhyLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_speed_set(NULL, 0, placeholderEthPhyLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_role_for_get(NULL, 0, &placeholderAeLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_role_for_set(NULL, 0, placeholderAeLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_link_mode_for_get(NULL, 0, &placeholderEthPhyLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_link_mode_for_set(NULL, 0, placeholderEthPhyLinkMode));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_enable_for_get(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_phy_enable_for_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_supported_phy_link_modes_for(NULL, 0, &placeholderEthPhyLinkModePtr, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_is_plca_enabled_for(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_plca_enabled_for_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_local_id_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_local_id_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_max_nodes_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_max_nodes_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_tx_opp_timer_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_tx_opp_timer_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_max_burst_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_max_burst_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_burst_timer_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_burst_timer_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_local_id_alternate_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_local_id_alternate_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_is_termination_enabled_for(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_termination_for_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_is_bus_decoding_beacons_enabled_for(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_bus_decoding_beacons_for_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_is_bus_decoding_all_enabled_for(NULL, 0, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_bus_decoding_all_for_set(NULL, 0, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_multi_id_enable_mask_get(NULL, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_multi_id_enable_mask_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_multi_id_get(NULL, 0, 0, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_t1s_multi_id_set(NULL, 0, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_misc_io_analog_output_enabled_set(NULL, 0, placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_misc_io_analog_output_set(NULL, 0, placeholderMiscIoAnalogVoltage));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_linux_boot_enabled_get(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_linux_boot_enabled_set(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_external_wifi_antenna_enabled_get(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_external_wifi_antenna_enabled_set(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_perf_test_enabled_get(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_perf_test_enabled_set(NULL, false));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_linux_configuration_port_get(NULL, &placeholderLinuxConfigPort));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_linux_configuration_port_set(NULL, placeholderLinuxConfigPort));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_disabled_get(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_readonly_get(NULL, &placeholderBool));

	// gPTP settings NULL parameter checks
	icsneoc2_gptp_profile_t placeholderGptpProfile = 0;
	icsneoc2_gptp_role_t placeholderGptpRole = 0;
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_profile_get(NULL, &placeholderGptpProfile));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_profile_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_profile_set(NULL, placeholderGptpProfile));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_role_get(NULL, &placeholderGptpRole));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_role_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_role_set(NULL, placeholderGptpRole));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_enabled_port_get(NULL, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_enabled_port_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_enabled_port_set(NULL, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_clock_syntonization_enabled_get(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_clock_syntonization_enabled_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_gptp_clock_syntonization_enabled_set(NULL, false));

	// Disk formatting functions
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_disk_count_get(NULL, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supports_disk_formatting(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_disk_details_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_format_disk(NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_force_disk_config_update(NULL, NULL));

	// Disk details accessors with NULL details
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_count_get(NULL, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_count_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_layout_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_layout_set(NULL, 0));
	icsneoc2_disk_format_flags_t placeholderFlags = 0;
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_flags_get(NULL, 0, &placeholderFlags));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_flags_get(NULL, 0, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_flags_set(NULL, 0, placeholderFlags));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_flags_set(NULL, 0, 0));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_size_get(NULL, 0, &placeholderUnsignedInteger64, &placeholderUnsignedInteger64));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_size_get(NULL, 0, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_full_format_get(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_full_format_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_disk_details_full_format_set(NULL, false));

	// Supported networks
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supported_rx_networks_get(NULL, NULL, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supported_rx_networks_get(NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supported_tx_networks_get(NULL, NULL, &placeholderSizeT));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supported_tx_networks_get(NULL, NULL, NULL));

	// Script functions
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supports_coremini_script(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_supports_coremini_script(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_start(NULL, icsneoc2_memory_type_sd));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_stop(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_clear(NULL, icsneoc2_memory_type_sd));
	uint8_t placeholderUnsignedInteger8 = 0;
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_prepare_load(NULL, &placeholderUnsignedInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_prepare_load(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_coremini_upload_file(NULL, "test.bin", icsneoc2_memory_type_sd));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_coremini_upload_file(NULL, NULL, icsneoc2_memory_type_sd));
	const uint8_t placeholderData[] = {0};
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_coremini_upload(NULL, placeholderData, sizeof(placeholderData), icsneoc2_memory_type_sd));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_coremini_upload(NULL, NULL, 0, icsneoc2_memory_type_sd));
	icsneoc2_script_status_t* placeholderScriptStatus = NULL;
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_status_get(NULL, &placeholderScriptStatus));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_script_status_get(NULL, NULL));

	// Script status accessors with NULL handle
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_is_coremini_running(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_is_coremini_running(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_is_encrypted(NULL, &placeholderBool));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_sector_overflows_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_sector_overflows_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_remaining_sector_buffers_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_last_sector_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_read_bin_size_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_min_sector_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_max_sector_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_current_sector_get(NULL, &placeholderInteger32));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_coremini_create_time_get(NULL, &placeholderUnsignedInteger64));
	uint16_t placeholderInteger16 = 0;
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_file_checksum_get(NULL, &placeholderInteger16));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_coremini_version_get(NULL, &placeholderInteger16));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_coremini_header_size_get(NULL, &placeholderInteger16));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_diagnostic_error_code_get(NULL, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_diagnostic_error_code_count_get(NULL, &placeholderInteger8));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_script_status_max_coremini_size_kb_get(NULL, &placeholderInteger16));

	// Ethernet message functions
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_create(NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_props_set(NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_props_get(NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_mac_get(NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_ether_type_get(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_t1s_props_set(NULL, NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_t1s_props_get(NULL, NULL, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_ethernet(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_is_ethernet_status(NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_status_props_get(NULL, NULL, NULL, NULL, NULL));
}

TEST(icsneoc2, test_icsneoc2_netid_network_type_get)
{
	icsneoc2_network_type_t type = icsneoc2_network_type_invalid;

	// CAN
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_netid_network_type_get(icsneoc2_netid_dwcan_01, &type));
	ASSERT_EQ(icsneoc2_network_type_can, type);

	// LIN
	type = icsneoc2_network_type_invalid;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_netid_network_type_get(icsneoc2_netid_lin_01, &type));
	ASSERT_EQ(icsneoc2_network_type_lin, type);

	// Ethernet
	type = icsneoc2_network_type_invalid;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_netid_network_type_get(icsneoc2_netid_ethernet_01, &type));
	ASSERT_EQ(icsneoc2_network_type_ethernet, type);

	// Automotive Ethernet
	type = icsneoc2_network_type_invalid;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_netid_network_type_get(icsneoc2_netid_ae_01, &type));
	ASSERT_EQ(icsneoc2_network_type_automotive_ethernet, type);

	// SWCAN
	type = icsneoc2_network_type_invalid;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_netid_network_type_get(icsneoc2_netid_swcan_01, &type));
	ASSERT_EQ(icsneoc2_network_type_swcan, type);

	// LSFTCAN
	type = icsneoc2_network_type_invalid;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_netid_network_type_get(icsneoc2_netid_lsftcan_01, &type));
	ASSERT_EQ(icsneoc2_network_type_lsftcan, type);
}

TEST(icsneoc2, test_icsneoc2_chip_versions_invalid_parameters)
{
	size_t count = 0;
	icsneoc2_chip_versions_t* chip_versions = nullptr;

	// enumerate: NULL device
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_device_chip_versions_enumerate(NULL, &chip_versions, false, &count));

	// props_get: NULL handle
	uint8_t major = 0, minor = 0, maintenance = 0, build = 0;
	char name[32] = {0};
	size_t name_length = sizeof(name);
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_chip_versions_props_get(NULL, name, &name_length, &major, &minor, &maintenance, &build));

	// free: NULL handle
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_chip_versions_free(NULL));

	// next: NULL handle returns NULL
	ASSERT_EQ(nullptr, icsneoc2_chip_versions_next(NULL));
}

TEST(icsneoc2, test_icsneoc2_chip_versions_props_get)
{
	// Build an in-memory list of two chip_versions nodes
	icsneoc2_chip_versions_t second{};
	second.version_report.id = icsneo::ChipID::RADArgos_MCHIP;
	second.version_report.name = "second";
	second.version_report.major = 9;
	second.version_report.minor = 8;
	second.version_report.maintenance = 7;
	second.version_report.build = 6;
	second.next = nullptr;

	icsneoc2_chip_versions_t first{};
	first.version_report.id = icsneo::ChipID::neoVIFIRE_MCHIP;
	first.version_report.name = "first";
	first.version_report.major = 1;
	first.version_report.minor = 2;
	first.version_report.maintenance = 3;
	first.version_report.build = 4;
	first.next = &second;

	// next() walks the list
	ASSERT_EQ(&second, icsneoc2_chip_versions_next(&first));
	ASSERT_EQ(nullptr, icsneoc2_chip_versions_next(&second));

	// props_get: full extraction
	char name[32] = {0};
	size_t name_length = sizeof(name);
	uint8_t major = 0, minor = 0, maintenance = 0, build = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_chip_versions_props_get(&first, name, &name_length, &major, &minor, &maintenance, &build));
	ASSERT_STREQ(name, "first");
	ASSERT_EQ(name_length, 5u);
	ASSERT_EQ(major, 1);
	ASSERT_EQ(minor, 2);
	ASSERT_EQ(maintenance, 3);
	ASSERT_EQ(build, 4);

	// props_get: all output pointers optional (NULL allowed)
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_chip_versions_props_get(&second, NULL, NULL, NULL, NULL, NULL, NULL));

	// props_get: only some output pointers
	major = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_chip_versions_props_get(&second, NULL, NULL, &major, NULL, NULL, NULL));
	ASSERT_EQ(major, 9);

	// props_get: name buffer too small returns string_copy_failed
	char tiny[2] = {0};
	size_t tiny_length = sizeof(tiny);
	ASSERT_EQ(icsneoc2_error_string_copy_failed, icsneoc2_chip_versions_props_get(&first, tiny, &tiny_length, NULL, NULL, NULL, NULL));
}

TEST(icsneoc2, test_icsneoc2_chip_versions_free_list)
{
	// Allocate a two-node list the same way the API does, so free() walks and deletes it.
	auto* head = new icsneoc2_chip_versions_t{};
	head->version_report.name = "a";
	head->next = new icsneoc2_chip_versions_t{};
	head->next->version_report.name = "b";
	head->next->next = nullptr;

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_chip_versions_free(head));
}

TEST(icsneoc2, test_icsneoc2_termination_group_walk_and_networks)
{
	// Build an in-memory list of two termination groups:
	//   group A: { DWCAN_01, DWCAN_02 }
	//   group B: { DWCAN_03 }
	icsneoc2_termination_group_t second{};
	second.netids = { icsneoc2_netid_dwcan_03 };
	second.next = nullptr;

	icsneoc2_termination_group_t first{};
	first.netids = { icsneoc2_netid_dwcan_01, icsneoc2_netid_dwcan_02 };
	first.next = &second;

	// next() walks the list
	ASSERT_EQ(&second, icsneoc2_termination_group_next(&first));
	ASSERT_EQ(nullptr, icsneoc2_termination_group_next(&second));

	// networks_get with NULL buffer reports the required count
	size_t count = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_termination_group_networks_get(&first, NULL, &count));
	ASSERT_EQ(count, 2u);

	// networks_get fills the buffer and updates count
	icsneoc2_netid_t netids[2] = {0, 0};
	count = 2;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_termination_group_networks_get(&first, netids, &count));
	ASSERT_EQ(count, 2u);
	ASSERT_EQ(netids[0], icsneoc2_netid_dwcan_01);
	ASSERT_EQ(netids[1], icsneoc2_netid_dwcan_02);

	// second group has a single network
	count = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_termination_group_networks_get(&second, NULL, &count));
	ASSERT_EQ(count, 1u);

	// a buffer smaller than the group truncates to capacity
	icsneoc2_netid_t one[1] = {0};
	count = 1;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_termination_group_networks_get(&first, one, &count));
	ASSERT_EQ(count, 1u);
	ASSERT_EQ(one[0], icsneoc2_netid_dwcan_01);
}

TEST(icsneoc2, test_icsneoc2_termination_groups_free_list)
{
	// Allocate a two-node list the same way the API does, so free() walks and deletes it.
	auto* head = new icsneoc2_termination_group_t{};
	head->netids = { icsneoc2_netid_dwcan_01 };
	head->next = new icsneoc2_termination_group_t{};
	head->next->netids = { icsneoc2_netid_dwcan_02 };
	head->next->next = nullptr;

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_settings_termination_groups_free(head));

	// Freeing an empty (NULL) list returns invalid_parameters, matching chip_versions_free.
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_settings_termination_groups_free(nullptr));
}

TEST(icsneoc2, test_icsneoc2_open_options_default)
{
	icsneoc2_open_options_t expected = ICSNEOC2_OPEN_OPTIONS_GO_ONLINE | ICSNEOC2_OPEN_OPTIONS_SYNC_RTC | ICSNEOC2_OPEN_OPTIONS_ENABLE_AUTO_UPDATE;
	ASSERT_EQ(icsneoc2_open_options_default, expected);
}

TEST(icsneoc2, test_message_filter_c2_includes_internal_messages)
{
	ASSERT_EQ(static_cast<neomessagetype_t>(icsneo::Message::Type::EthernetStatus), 0x8014);

	auto ethernetStatus = std::make_shared<icsneo::EthernetStatusMessage>(
		icsneo::Network::NetID::ETHERNET_01,
		true,
		icsneo::EthernetStatusMessage::LinkSpeed::LinkSpeed1000,
		true,
		icsneo::EthernetStatusMessage::LinkMode::LinkModeMaster
	);
	auto deviceMessage = std::make_shared<icsneo::RawMessage>(icsneo::Network::NetID::Device);
	auto deviceStatusMessage = std::make_shared<icsneo::RawMessage>(icsneo::Network::NetID::DeviceStatus);
	auto internalStatusMessage = std::make_shared<icsneo::Message>(icsneo::Message::Type::TC10Status);
	auto canMessage = std::make_shared<icsneo::CANMessage>();

	icsneo::MessageFilter defaultFilter;
	ASSERT_FALSE(defaultFilter.match(ethernetStatus));
	ASSERT_FALSE(defaultFilter.match(deviceMessage));
	ASSERT_FALSE(defaultFilter.match(deviceStatusMessage));
	ASSERT_FALSE(defaultFilter.match(internalStatusMessage));
	ASSERT_TRUE(defaultFilter.match(canMessage));

	icsneo::MessageFilter c2Filter;
	c2Filter.includeInternalInAny = true;
	ASSERT_TRUE(c2Filter.match(ethernetStatus));
	ASSERT_TRUE(c2Filter.match(deviceMessage));
	ASSERT_TRUE(c2Filter.match(deviceStatusMessage));
	ASSERT_TRUE(c2Filter.match(internalStatusMessage));
	ASSERT_TRUE(c2Filter.match(canMessage));
}

TEST(icsneoc2, test_icsneoc2_ethernet_status_props_get)
{
	icsneoc2_message_t message;
	message.message = std::make_shared<icsneo::EthernetStatusMessage>(
		icsneo::Network::NetID::ETHERNET_01,
		true,
		icsneo::EthernetStatusMessage::LinkSpeed::LinkSpeed1000,
		false,
		icsneo::EthernetStatusMessage::LinkMode::LinkModeMaster
	);

	bool isEthernetStatus = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_ethernet_status(&message, &isEthernetStatus));
	ASSERT_TRUE(isEthernetStatus);

	bool linkState = false;
	bool duplex = true;
	icsneoc2_link_speed_t linkSpeed = icsneoc2_link_speed_auto;
	icsneoc2_link_mode_t linkMode = icsneoc2_link_mode_auto;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_status_props_get(&message, &linkState, &duplex, &linkSpeed, &linkMode));
	ASSERT_TRUE(linkState);
	ASSERT_FALSE(duplex);
	ASSERT_EQ(linkSpeed, icsneoc2_link_speed_1000mbps);
	ASSERT_EQ(linkMode, icsneoc2_link_mode_master);

	icsneoc2_netid_t netid = icsneoc2_netid_invalid;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_netid_get(&message, &netid));
	ASSERT_EQ(netid, icsneoc2_netid_ethernet_01);

	size_t dataLength = 1;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_get(&message, nullptr, &dataLength));
	ASSERT_EQ(dataLength, 0);

	// A non-Ethernet-status message must be rejected by the props getter and
	// reported as not-an-Ethernet-status by the predicate.
	icsneoc2_message_t can_message;
	can_message.message = std::make_shared<CANMessage>();

	bool isEthernetStatusWrongType = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_ethernet_status(&can_message, &isEthernetStatusWrongType));
	ASSERT_FALSE(isEthernetStatusWrongType);

	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_status_props_get(&can_message, &linkState, &duplex, &linkSpeed, &linkMode));
}

TEST(icsneoc2, test_icsneoc2_message_is_error)
{
	icsneoc2_message_t message;
	message.message = std::make_shared<CANMessage>();

	bool value = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_error(&message, &value));
	ASSERT_FALSE(value);

	auto frame = std::dynamic_pointer_cast<Frame>(message.message);
	ASSERT_NE(frame, nullptr);
	frame->error = true;

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_error(&message, &value));
	ASSERT_TRUE(value);

	icsneoc2_message_t raw_message;
	raw_message.message = std::make_shared<CANErrorMessage>();
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_is_error(&raw_message, &value));
}

TEST(icsneoc2, test_icsneoc2_message_can_props_get_can_tx_flags)
{
	icsneoc2_message_t message;
	auto can_message = std::make_shared<CANMessage>();
	message.message = can_message;

	uint64_t arb_id = 0;
	icsneoc2_message_can_flags_t flags = 0;

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_props_get(&message, &arb_id, &flags));
	ASSERT_EQ(arb_id, 0u);
	ASSERT_EQ(flags, 0u);

	can_message->txAborted = true;
	can_message->txLostArb = true;
	can_message->txError = true;

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_props_get(&message, &arb_id, &flags));
	ASSERT_EQ(flags,
		ICSNEOC2_MESSAGE_CAN_FLAGS_TX_ABORTED |
		ICSNEOC2_MESSAGE_CAN_FLAGS_TX_LOST_ARB |
		ICSNEOC2_MESSAGE_CAN_FLAGS_TX_ERROR);
}

TEST(icsneoc2, test_icsneoc2_message_timestamp_accessors)
{
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&message));

	uint64_t timestamp = 1;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_timestamp_get(message, &timestamp));
	ASSERT_EQ(0u, timestamp);

	const uint64_t expected_timestamp = 1234567890123ULL;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_timestamp_set(message, expected_timestamp));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_timestamp_get(message, &timestamp));
	ASSERT_EQ(expected_timestamp, timestamp);

	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_timestamp_get(message, nullptr));

	icsneoc2_message_free(message);

	icsneoc2_message_t invalid_message;
	ASSERT_EQ(icsneoc2_error_invalid_message, icsneoc2_message_timestamp_set(&invalid_message, expected_timestamp));
	ASSERT_EQ(icsneoc2_error_invalid_message, icsneoc2_message_timestamp_get(&invalid_message, &timestamp));
}

TEST(icsneoc2, test_icsneoc2_message_can_error_props_get_invalid_type_for_can_message)
{
	icsneoc2_message_t message;
	message.message = std::make_shared<CANMessage>();

	uint8_t tx_err_count = 0;
	uint8_t rx_err_count = 0;
	icsneoc2_can_error_code_t error_code = icsneoc2_can_error_code_no_error;
	icsneoc2_can_error_code_t data_error_code = icsneoc2_can_error_code_no_error;
	icsneoc2_message_can_error_flags_t flags = 0;

	ASSERT_EQ(icsneoc2_error_invalid_type,
		icsneoc2_message_can_error_props_get(&message, &tx_err_count, &rx_err_count, &error_code, &data_error_code, &flags));
}

TEST(icsneoc2, test_icsneoc2_message_app_error_props_get_invalid_type_for_can_message)
{
	icsneoc2_message_t message;
	message.message = std::make_shared<CANMessage>();

	bool is_app_error = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_app_error(&message, &is_app_error));
	ASSERT_FALSE(is_app_error);

	icsneoc2_app_error_type_t error_type = icsneoc2_app_error_type_no_error;
	icsneoc2_netid_t error_netid = 0;
	ASSERT_EQ(icsneoc2_error_invalid_type,
		icsneoc2_message_app_error_props_get(&message, &error_type, &error_netid));
}

TEST(icsneoc2, test_icsneoc2_message_app_error_props_get)
{
	auto app_err = std::make_shared<icsneo::AppErrorMessage>();
	app_err->errorType = icsneoc2_app_error_type_pc_buff_overflow;
	app_err->errorNetID = icsneo::Network::NetID::DWCAN_01;

	icsneoc2_message_t message;
	message.message = app_err;

	bool is_app_error = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_app_error(&message, &is_app_error));
	ASSERT_TRUE(is_app_error);

	icsneoc2_app_error_type_t error_type = icsneoc2_app_error_type_no_error;
	icsneoc2_netid_t error_netid = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_app_error_props_get(&message, &error_type, &error_netid));
	ASSERT_EQ(error_type, icsneoc2_app_error_type_pc_buff_overflow);
	ASSERT_EQ(error_netid, static_cast<icsneoc2_netid_t>(icsneo::Network::NetID::DWCAN_01));

	// NULL out-params are ignored
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_app_error_props_get(&message, NULL, NULL));

	// String getter returns the human-readable description
	char buf[128] = {0};
	size_t buf_len = sizeof(buf);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_app_error_string_get(&message, buf, &buf_len));
	ASSERT_STREQ(buf, "PC buffer overflow");
	ASSERT_EQ(buf_len, sizeof("PC buffer overflow") - 1);
}

TEST(icsneoc2, test_icsneoc2_free_null)
{
	// Free functions should be safe to call with NULL
	icsneoc2_disk_details_free(NULL);
	icsneoc2_script_status_free(NULL);
}

TEST(icsneoc2, test_icsneoc2_format_disk_error_code)
{
	// Verify the new error code exists and has a valid string
	char error_str[64] = {0};
	size_t error_str_len = sizeof(error_str);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_format_disk_failed, error_str, &error_str_len));
	ASSERT_GT(error_str_len, 0u);
	ASSERT_STREQ(error_str, "Disk format failed");
}

TEST(icsneoc2, test_icsneoc2_force_disk_config_update_error_code)
{
	// Verify the new error code exists and has a valid string
	char error_str[64] = {0};
	size_t error_str_len = sizeof(error_str);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_force_disk_config_update_failed, error_str, &error_str_len));
	ASSERT_GT(error_str_len, 0u);
	ASSERT_STREQ(error_str, "Force disk config update failed");
}

TEST(icsneoc2, test_icsneoc2_script_error_codes)
{
	// Verify script error codes exist and have distinct string representations
	char buf[256];
	size_t len;

	len = sizeof(buf);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_script_start_failed, buf, &len));
	ASSERT_GT(len, 0u);

	len = sizeof(buf);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_script_stop_failed, buf, &len));
	ASSERT_GT(len, 0u);

	len = sizeof(buf);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_script_clear_failed, buf, &len));
	ASSERT_GT(len, 0u);

	len = sizeof(buf);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_script_upload_failed, buf, &len));
	ASSERT_GT(len, 0u);

	len = sizeof(buf);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_error_code_get(icsneoc2_error_script_load_prepare_failed, buf, &len));
	ASSERT_GT(len, 0u);
}

TEST(icsneoc2, test_lin_message_create_and_props)
{
	// Create a LIN message with ID 0x15
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg, 0x15));
	ASSERT_NE(msg, nullptr);

	// Verify it reports as LIN
	bool is_lin = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_lin(msg, &is_lin));
	ASSERT_TRUE(is_lin);

	// Verify it does NOT report as CAN
	bool is_can = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_can(msg, &is_can));
	ASSERT_FALSE(is_can);

	// CAN props should fail on a LIN message
	uint64_t arb_id = 0;
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_can_props_get(msg, &arb_id, NULL));

	// Read back default props
	uint8_t id = 0xFF, protected_id = 0, checksum = 0xFF;
	icsneoc2_lin_msg_type_t msg_type = 0xFF;
	bool enhanced = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, &id, &protected_id, &checksum, &msg_type, &enhanced));
	ASSERT_EQ(id, 0x15);
	ASSERT_NE(protected_id, 0); // Should have parity bits
	ASSERT_EQ(checksum, 0);
	ASSERT_EQ(msg_type, icsneoc2_lin_msg_type_not_set);
	ASSERT_FALSE(enhanced);

	// ID should be masked to 6 bits
	icsneoc2_message_t* msg_masked = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg_masked, 0xFF));
	uint8_t masked_id = 0xFF;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg_masked, &masked_id, NULL, NULL, NULL, NULL));
	ASSERT_EQ(masked_id, 0x3F); // 0xFF & 0x3F
	icsneoc2_message_free(msg_masked);

	icsneoc2_message_free(msg);
}

TEST(icsneoc2, test_lin_message_props_set)
{
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg, 0x00));

	// Set individual properties using NULL to skip others
	uint8_t new_id = 0x2A;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_set(msg, &new_id, NULL, NULL, NULL));

	uint8_t read_id = 0, read_pid = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, &read_id, &read_pid, NULL, NULL, NULL));
	ASSERT_EQ(read_id, 0x2A);
	ASSERT_NE(read_pid, 0x2A); // Protected ID should differ (has parity bits)

	// Set checksum
	uint8_t new_checksum = 0xAB;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_set(msg, NULL, &new_checksum, NULL, NULL));
	uint8_t read_checksum = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, NULL, NULL, &read_checksum, NULL, NULL));
	ASSERT_EQ(read_checksum, 0xAB);

	// Set msg type
	icsneoc2_lin_msg_type_t new_type = icsneoc2_lin_msg_type_commander_msg;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_set(msg, NULL, NULL, &new_type, NULL));
	icsneoc2_lin_msg_type_t read_type = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, NULL, NULL, NULL, &read_type, NULL));
	ASSERT_EQ(read_type, icsneoc2_lin_msg_type_commander_msg);

	// Set enhanced checksum
	bool new_enhanced = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_set(msg, NULL, NULL, NULL, &new_enhanced));
	bool read_enhanced = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, NULL, NULL, NULL, NULL, &read_enhanced));
	ASSERT_TRUE(read_enhanced);

	// LIN props set on a CAN message should fail
	icsneoc2_message_t* can_msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&can_msg));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_props_set(can_msg, &new_id, NULL, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_props_get(can_msg, &read_id, NULL, NULL, NULL, NULL));
	icsneoc2_message_free(can_msg);

	icsneoc2_message_free(msg);
}

TEST(icsneoc2, test_lin_message_wakeup_width)
{
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg, 0x00));

	uint16_t width_us = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_wakeup_width_get(msg, &width_us));
	ASSERT_EQ(width_us, 300);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_wakeup_width_set(msg, 2500));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_wakeup_width_get(msg, &width_us));
	ASSERT_EQ(width_us, 2500);

	icsneoc2_message_t* can_msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&can_msg));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_wakeup_width_set(can_msg, 300));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_wakeup_width_get(can_msg, &width_us));
	icsneoc2_message_free(can_msg);

	icsneoc2_message_free(msg);
}

TEST(icsneoc2, test_lin_message_data_and_netid)
{
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg, 0x10));

	// Set data
	uint8_t data[] = {0x01, 0x02, 0x03, 0x04};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_set(msg, data, sizeof(data)));

	// Read data back
	uint8_t read_data[8] = {0};
	size_t read_len = sizeof(read_data);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_get(msg, read_data, &read_len));
	ASSERT_EQ(read_len, sizeof(data));
	ASSERT_EQ(memcmp(data, read_data, sizeof(data)), 0);

	// Set and verify netid
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_netid_set(msg, icsneoc2_netid_lin_01));
	icsneoc2_netid_t netid = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_netid_get(msg, &netid));
	ASSERT_EQ(netid, icsneoc2_netid_lin_01);

	// Verify is_frame and is_raw
	bool is_frame = false, is_raw = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_frame(msg, &is_frame));
	ASSERT_TRUE(is_frame);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_raw(msg, &is_raw));
	ASSERT_TRUE(is_raw);

	icsneoc2_message_free(msg);
}

TEST(icsneoc2, test_lin_message_flags)
{
	// Create a LIN message and verify default flags are clear
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg, 0x01));

	icsneoc2_lin_err_flags_t err_flags = 0xFFFFFFFF;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_err_flags_get(msg, &err_flags));
	ASSERT_EQ(err_flags, 0u);

	icsneoc2_lin_status_flags_t status_flags = 0xFFFFFFFF;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_status_flags_get(msg, &status_flags));
	ASSERT_EQ(status_flags, 0u);

	// Error/status flags on CAN message should fail
	icsneoc2_message_t* can_msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&can_msg));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_err_flags_get(can_msg, &err_flags));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_status_flags_get(can_msg, &status_flags));
	icsneoc2_message_free(can_msg);

	icsneoc2_message_free(msg);
}

TEST(icsneoc2, test_lin_message_calc_checksum)
{
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_create(&msg, 0x01));

	// Set some data and calculate checksum (classic)
	uint8_t data[] = {0x01, 0x02, 0x03};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_set(msg, data, sizeof(data)));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_calc_checksum(msg));

	uint8_t checksum = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, NULL, NULL, &checksum, NULL, NULL));
	ASSERT_NE(checksum, 0); // Checksum should be non-zero for this data

	// Now set enhanced checksum and recalculate — should give a different value
	uint8_t classic_checksum = checksum;
	bool enhanced = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_set(msg, NULL, NULL, NULL, &enhanced));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_calc_checksum(msg));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_lin_props_get(msg, NULL, NULL, &checksum, NULL, NULL));
	ASSERT_NE(checksum, classic_checksum); // Enhanced and classic should differ

	// calc_checksum on a CAN message should fail
	icsneoc2_message_t* can_msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&can_msg));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_lin_calc_checksum(can_msg));
	icsneoc2_message_free(can_msg);

	icsneoc2_message_free(msg);
}

// A UART message longer than a CAN FD frame
static constexpr size_t UARTTestDataLength = 1500;

TEST(icsneoc2, test_uart_message_create_and_props)
{
	icsneoc2_message_t* msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_create(&msg));
	ASSERT_NE(msg, nullptr);

	bool is_uart = false, is_frame = false, is_can = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_uart(msg, &is_uart));
	ASSERT_TRUE(is_uart);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_frame(msg, &is_frame));
	ASSERT_TRUE(is_frame);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_can(msg, &is_can));
	ASSERT_FALSE(is_can);

	bool break_before = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_props_get(msg, &break_before));
	ASSERT_FALSE(break_before);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_props_set(msg, true));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_props_get(msg, &break_before));
	ASSERT_TRUE(break_before);

	uint8_t data[UARTTestDataLength];
	for(size_t i = 0; i < sizeof(data); i++) {
		data[i] = static_cast<uint8_t>(i);
	}
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_set(msg, data, sizeof(data)));
	uint8_t read_data[UARTTestDataLength] = {0};
	size_t read_len = sizeof(read_data);
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_get(msg, read_data, &read_len));
	ASSERT_EQ(read_len, sizeof(data));
	ASSERT_EQ(memcmp(data, read_data, sizeof(data)), 0);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_netid_set(msg, icsneoc2_netid_uart_02));
	icsneoc2_netid_t netid = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_netid_get(msg, &netid));
	ASSERT_EQ(netid, icsneoc2_netid_uart_02);
	icsneoc2_network_type_t network_type = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_network_type_get(msg, &network_type));
	ASSERT_EQ(network_type, icsneoc2_network_type_uart);

	icsneoc2_message_free(msg);
}

TEST(icsneoc2, test_uart_message_err_flags)
{
	icsneoc2_message_t message;
	auto uart = std::make_shared<UARTMessage>();
	message.message = uart;

	icsneoc2_uart_err_flags_t err_flags = 0xFFFFFFFF;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_err_flags_get(&message, &err_flags));
	ASSERT_EQ(err_flags, 0u);

	uart->parityError = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_err_flags_get(&message, &err_flags));
	ASSERT_EQ(err_flags, static_cast<icsneoc2_uart_err_flags_t>(ICSNEOC2_UART_ERR_PARITY));

	uart->parityError = false;
	uart->framingError = true;
	uart->rxDropped = true;
	uart->txAborted = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_uart_err_flags_get(&message, &err_flags));
	ASSERT_EQ(err_flags, static_cast<icsneoc2_uart_err_flags_t>(ICSNEOC2_UART_ERR_FRAMING | ICSNEOC2_UART_ERR_RX_DROPPED | ICSNEOC2_UART_ERR_TX_ABORTED));

	// UART calls on a CAN message should fail
	icsneoc2_message_t* can_msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&can_msg));
	bool value = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_uart(can_msg, &value));
	ASSERT_FALSE(value);
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_uart_props_get(can_msg, &value));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_uart_props_set(can_msg, true));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_uart_err_flags_get(can_msg, &err_flags));
	icsneoc2_message_free(can_msg);
}

TEST(icsneoc2, test_icsneoc2_eth_create)
{
	// NULL parameter should fail
	ASSERT_EQ(icsneoc2_error_invalid_parameters, icsneoc2_message_eth_create(NULL));

	// Create an Ethernet message
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_create(&message));
	ASSERT_NE(message, nullptr);

	// Verify it is an Ethernet message
	bool is_ethernet = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_ethernet(message, &is_ethernet));
	ASSERT_TRUE(is_ethernet);

	// Verify it is NOT a CAN message
	bool is_can = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_can(message, &is_can));
	ASSERT_FALSE(is_can);

	// Verify it is a frame and raw message
	bool is_frame = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_frame(message, &is_frame));
	ASSERT_TRUE(is_frame);

	bool is_raw = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_raw(message, &is_raw));
	ASSERT_TRUE(is_raw);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(message));
}

TEST(icsneoc2, test_icsneoc2_eth_props_roundtrip)
{
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_create(&message));

	// Set several flags
	icsneoc2_message_eth_flags_t flags_in =
		ICSNEOC2_MESSAGE_ETH_FLAGS_NO_PADDING |
		ICSNEOC2_MESSAGE_ETH_FLAGS_FCS_VERIFIED |
		ICSNEOC2_MESSAGE_ETH_FLAGS_TX_ABORTED;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_set(message, &flags_in, NULL, NULL));

	// Get them back
	icsneoc2_message_eth_flags_t flags_out = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_get(message, &flags_out, NULL, NULL));
	ASSERT_EQ(flags_in, flags_out);

	// Clear all flags
	icsneoc2_message_eth_flags_t flags_zero = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_set(message, &flags_zero, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_get(message, &flags_out, NULL, NULL));
	ASSERT_EQ(0u, flags_out);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(message));
}

TEST(icsneoc2, test_icsneoc2_eth_mac_and_ethertype)
{
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_create(&message));

	// Set frame data: dst MAC + src MAC + EtherType
	uint8_t frame_data[] = {
		0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, /* Destination MAC */
		0x11, 0x22, 0x33, 0x44, 0x55, 0x66, /* Source MAC */
		0x08, 0x00,                           /* EtherType (IPv4) */
		0x01, 0x02, 0x03, 0x04               /* Payload */
	};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_set(message, frame_data, sizeof(frame_data)));

	// Get MAC addresses
	uint8_t dst_mac[6] = {0};
	uint8_t src_mac[6] = {0};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_mac_get(message, dst_mac, src_mac));
	ASSERT_EQ(0, memcmp(dst_mac, frame_data, 6));
	ASSERT_EQ(0, memcmp(src_mac, frame_data + 6, 6));

	// Get just one MAC at a time (NULL-safe)
	uint8_t dst_only[6] = {0};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_mac_get(message, dst_only, NULL));
	ASSERT_EQ(0, memcmp(dst_only, frame_data, 6));

	uint8_t src_only[6] = {0};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_mac_get(message, NULL, src_only));
	ASSERT_EQ(0, memcmp(src_only, frame_data + 6, 6));

	// Get EtherType
	uint16_t ether_type = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_ether_type_get(message, &ether_type));
	ASSERT_EQ(0x0800, ether_type);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(message));
}

TEST(icsneoc2, test_icsneoc2_eth_mac_too_short)
{
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_create(&message));

	// Set data too short for MAC extraction (< 14 bytes)
	uint8_t short_data[] = {0x01, 0x02, 0x03};
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_data_set(message, short_data, sizeof(short_data)));

	uint8_t dst_mac[6] = {0};
	ASSERT_EQ(icsneoc2_error_invalid_data, icsneoc2_message_eth_mac_get(message, dst_mac, NULL));

	uint8_t src_mac[6] = {0};
	ASSERT_EQ(icsneoc2_error_invalid_data, icsneoc2_message_eth_mac_get(message, NULL, src_mac));

	uint16_t ether_type = 0;
	ASSERT_EQ(icsneoc2_error_invalid_data, icsneoc2_message_eth_ether_type_get(message, &ether_type));

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(message));
}

TEST(icsneoc2, test_icsneoc2_eth_t1s_props_roundtrip)
{
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_create(&message));

	// Set T1S properties
	icsneoc2_message_eth_t1s_flags_t flags_in =
		ICSNEOC2_MESSAGE_ETH_T1S_FLAGS_IS_T1S_SYMBOL |
		ICSNEOC2_MESSAGE_ETH_T1S_FLAGS_TX_COLLISION;
	uint8_t node_id = 42;
	uint8_t burst_count = 7;
	uint8_t symbol_type = 3;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_t1s_props_set(message, &flags_in, &node_id, &burst_count, &symbol_type));

	// Get them back
	icsneoc2_message_eth_t1s_flags_t flags_out = 0;
	uint8_t node_id_out = 0, burst_count_out = 0, symbol_type_out = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_t1s_props_get(message, &flags_out, &node_id_out, &burst_count_out, &symbol_type_out));
	ASSERT_EQ(flags_in, flags_out);
	ASSERT_EQ(42, node_id_out);
	ASSERT_EQ(7, burst_count_out);
	ASSERT_EQ(3, symbol_type_out);

	// Set just one at a time (NULL-safe)
	uint8_t new_node_id = 99;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_t1s_props_set(message, NULL, &new_node_id, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_t1s_props_get(message, &flags_out, &node_id_out, &burst_count_out, &symbol_type_out));
	ASSERT_EQ(flags_in, flags_out);
	ASSERT_EQ(99, node_id_out);
	ASSERT_EQ(7, burst_count_out); // Unchanged
	ASSERT_EQ(3, symbol_type_out); // Unchanged

	// Passing all NULL parameters clears the optional T1S state.
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_t1s_props_set(message, NULL, NULL, NULL, NULL));
	flags_out = 0xFF;
	node_id_out = 0xFF;
	burst_count_out = 0xFF;
	symbol_type_out = 0xFF;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_t1s_props_get(message, &flags_out, &node_id_out, &burst_count_out, &symbol_type_out));
	ASSERT_EQ(0, flags_out);
	ASSERT_EQ(0, node_id_out);
	ASSERT_EQ(0, burst_count_out);
	ASSERT_EQ(0, symbol_type_out);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(message));
}

TEST(icsneoc2, test_icsneoc2_eth_fcs_roundtrip)
{
	icsneoc2_message_t* message = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_create(&message));

	// Initially, FCS should not be set
	bool has_fcs = true;
	uint32_t fcs = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_get(message, NULL, &has_fcs, &fcs));
	ASSERT_FALSE(has_fcs);

	// Set an FCS value via eth_props_set
	uint32_t fcs_value = 0xDEADBEEF;
	has_fcs = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_set(message, NULL, &has_fcs, &fcs_value));

	// Get it back
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_get(message, NULL, &has_fcs, &fcs));
	ASSERT_TRUE(has_fcs);
	ASSERT_EQ(0xDEADBEEF, fcs);

	// Clear FCS
	has_fcs = false;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_set(message, NULL, &has_fcs, NULL));
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_eth_props_get(message, NULL, &has_fcs, &fcs));
	ASSERT_FALSE(has_fcs);

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(message));
}

TEST(icsneoc2, test_icsneoc2_eth_invalid_type)
{
	// Create a CAN message and try to use Ethernet functions on it
	icsneoc2_message_t* can_msg = nullptr;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_can_create(&can_msg));

	bool is_ethernet = true;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_is_ethernet(can_msg, &is_ethernet));
	ASSERT_FALSE(is_ethernet);

	icsneoc2_message_eth_flags_t flags = 0;
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_props_get(can_msg, &flags, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_props_set(can_msg, &flags, NULL, NULL));

	uint8_t mac[6] = {0};
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_mac_get(can_msg, mac, NULL));

	uint16_t ether_type = 0;
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_ether_type_get(can_msg, &ether_type));

	uint8_t val = 0;
	icsneoc2_message_eth_t1s_flags_t t1s_flags = 0;
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_t1s_props_get(can_msg, &t1s_flags, &val, NULL, NULL));
	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_t1s_props_set(can_msg, &t1s_flags, &val, NULL, NULL));

	ASSERT_EQ(icsneoc2_error_invalid_type, icsneoc2_message_eth_props_set(can_msg, NULL, NULL, NULL));

	ASSERT_EQ(icsneoc2_error_success, icsneoc2_message_free(can_msg));
}

TEST(icsneoc2, test_mac_network_id_get)
{
	icsneoc2_mac_addr_entry_t entry {};
	icsneoc2_netid_t network_id = 0;

	entry.network_id = icsneoc2_netid_ethernet_01;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_mac_network_id_get(&entry, &network_id));
	ASSERT_EQ(icsneoc2_netid_ethernet_01, network_id);

	entry.network_id = 43;
	network_id = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_mac_network_id_get(&entry, &network_id));
	ASSERT_EQ(icsneoc2_netid_invalid, network_id);

	entry.network_id = icsneoc2_netid_invalid;
	network_id = 0;
	ASSERT_EQ(icsneoc2_error_success, icsneoc2_mac_network_id_get(&entry, &network_id));
	ASSERT_EQ(icsneoc2_netid_invalid, network_id);

	ASSERT_EQ(icsneoc2_error_invalid_parameters,
		icsneoc2_mac_network_id_get(nullptr, &network_id));
	ASSERT_EQ(icsneoc2_error_invalid_parameters,
		icsneoc2_mac_network_id_get(&entry, nullptr));
}

TEST(icsneoc2, test_enum_maxsize)
{
	// maxsize is derived from the last enum value, so only device types added after obd2_sim change it.
	ASSERT_EQ(icsneoc2_devicetype_maxsize, 0x80000001);
	ASSERT_EQ(icsneoc2_network_type_maxsize, 16);
	ASSERT_EQ(icsneoc2_tc10_wake_status_maxsize, 2);
	ASSERT_EQ(icsneoc2_tc10_sleep_status_maxsize, 4);
	ASSERT_EQ(icsneoc2_netid_maxsize, 575);
	ASSERT_EQ(icsneoc2_chip_id_maxsize, 139);
	ASSERT_EQ(icsneoc2_can_error_code_maxsize, 8);
}

