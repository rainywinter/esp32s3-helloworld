#include "network.h"

static bool is_network_connected = false;


bool network_is_connected(void) {
    return is_network_connected;
}

void network_connected(void) {
    is_network_connected = true;
}

void network_disconnected(void) {
    is_network_connected = false;
}