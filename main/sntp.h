#ifndef __SNTP_H__
#define __SNTP_H__

#include <stdint.h>
#include <stdbool.h>


void my_sntp_init(void) ; 

bool sntp_wait_sync(uint32_t timeout_ms) ; 

#endif /* __SNTP_H__ */