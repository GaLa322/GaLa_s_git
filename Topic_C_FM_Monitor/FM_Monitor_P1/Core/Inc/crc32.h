#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

/* CRC-32/ISO-HDLC (reflected 0xEDB88320), initial 0xFFFFFFFF, final xor. */
uint32_t Crc32_Calc(const void *data, uint32_t length);

#endif /* CRC32_H */
