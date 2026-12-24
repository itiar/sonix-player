#ifndef BTENDPOINTS_H
#define BTENDPOINTS_H

#include <stdbool.h>

// The list of audio endpoints bluetoothd remembers for each device.
//
// bluez 5.54 writes the endpoints a device offered into its cache file, loads
// them again at the next connection and only ever adds to them. Endpoint
// numbers are the device's to change, though: a computer with two systems has
// one address and a different set in each, and a phone renumbers its own. The
// old numbers are then picked first and refused ("Bad Acceptor SEID"), so a
// call from here to that device can never stream. Forgetting the device does
// not help: bluez keeps this part of the file.
//
// With nothing remembered bluez asks the device instead.

// Drops what is remembered for `mac`, and nothing else: the pairing and its key
// are in another file. bluez reads the list as the audio connection comes up,
// so this counts from the next one. Returns whether there was anything to drop.
bool btendpoints_clear(const char *mac);

#endif
