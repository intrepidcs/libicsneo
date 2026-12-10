#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>

#include "icsneo/communication/message/uartmessage.h"

namespace icsneo {

void init_uartmessage(pybind11::module_& m) {
	pybind11::classh<UARTMessage, Frame>(m, "UARTMessage")
		.def(pybind11::init())
		.def_readwrite("breakBefore", &UARTMessage::breakBefore)
		.def_readwrite("parityError", &UARTMessage::parityError)
		.def_readwrite("framingError", &UARTMessage::framingError)
		.def_readwrite("rxDropped", &UARTMessage::rxDropped)
		.def_readwrite("txAborted", &UARTMessage::txAborted);
}

} // namespace icsneo
