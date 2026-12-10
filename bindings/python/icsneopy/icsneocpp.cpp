#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>

#include "icsneo/icsneocpp.h"

namespace icsneo {

void init_event(pybind11::module_&);
void init_eventcallback(pybind11::module_&);
void init_eventmanager(pybind11::module_&);
void init_network(pybind11::module_&);
void init_io(pybind11::module_&);
void init_devicetype(pybind11::module_&);
void init_message(pybind11::module_&);
void init_canmessage(pybind11::module_&);
void init_canerrormessage(pybind11::module_&);
void init_iso15765message(pybind11::module_&);
void init_ethernetmessage(pybind11::module_&);
void init_linmessage(pybind11::module_&);
void init_uartmessage(pybind11::module_&);
void init_tc10statusmessage(pybind11::module_&);
void init_gptpstatusmessage(pybind11::module_&);
void init_allmacaddressesmessage(pybind11::module_&);
void init_apperrormessage(pybind11::module_&);
void init_mdiomessage(pybind11::module_&);
void init_spimessage(pybind11::module_&);
void init_ethernetstatusmessage(pybind11::module_&);
void init_macsecconfig(pybind11::module_&);
void init_scriptstatusmessage(pybind11::module_&);
void init_diskdriver(pybind11::module_&);
void init_diskdetails(pybind11::module_&);
void init_deviceextension(pybind11::module_&);
void init_chipid(pybind11::module_&);
void init_versionreport(pybind11::module_&);
void init_device(pybind11::module_&);
void init_command(pybind11::module_&);
void init_main51message(pybind11::module_&);
void init_messagefilter(pybind11::module_&);
void init_main51messagefilter(pybind11::module_&);
void init_messagecallback(pybind11::module_&);
void init_version(pybind11::module_&);
void init_flexray(pybind11::module_& m);
void init_idevicesettings(pybind11::module_&);
void init_ethphymessage(pybind11::module_&);
void init_livedata(pybind11::module_&);
void init_livedatamessage(pybind11::module_&);
#ifdef ICSNEO_ENABLE_BOOTLOADER
void init_bootloader(pybind11::module_&);
#endif

PYBIND11_MODULE(icsneopy, m) {
	pybind11::options options;
	options.disable_enum_members_docstring();
	m.doc() = "libicsneo Python module";

	init_event(m);
	init_eventcallback(m);
	init_eventmanager(m);
	init_version(m);
	init_devicetype(m);
	init_network(m);
	init_io(m);
	init_livedata(m);
	init_message(m);
	init_canmessage(m);
	init_canerrormessage(m);
	init_iso15765message(m);
	init_ethernetmessage(m);
	init_linmessage(m);
	init_uartmessage(m);
	init_tc10statusmessage(m);
	init_gptpstatusmessage(m);
	init_allmacaddressesmessage(m);
	init_apperrormessage(m);
	init_mdiomessage(m);
	init_ethernetstatusmessage(m);
	init_macsecconfig(m);
	init_scriptstatusmessage(m);
	init_spimessage(m);
	init_livedatamessage(m);
	init_command(m);
	init_main51message(m);
	init_messagefilter(m);
	init_main51messagefilter(m);
	init_messagecallback(m);
	init_diskdriver(m);
	init_diskdetails(m);
    init_flexray(m);
	init_ethphymessage(m);
	init_chipid(m);
	init_versionreport(m);
	init_device(m);
    init_deviceextension(m);
	init_idevicesettings(m);
#ifdef ICSNEO_ENABLE_BOOTLOADER
	init_bootloader(m);
#endif

	m.def("find_all_devices", &FindAllDevices);
	m.def("get_supported_devices", &GetSupportedDevices);
	m.def("get_last_error", &GetLastError);
}

} // namespace icsneo 
