#ifndef __NETWORK_H__
#define __NETWORK_H__

#include "esp_err.h"

bool network_is_connected(void);

void network_connected(void);
void network_disconnected(void);


#endif /* __NETWORK_H__ */