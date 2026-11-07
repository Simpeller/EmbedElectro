#ifndef SWEAC_TURBIDITY_UART_H
#define SWEAC_TURBIDITY_UART_H
#include "sweac_turbidity.h"

/* Nonblocking, single-owner USART3 half-duplex transport. Hardware callbacks
 * must be nonblocking; no Modbus register writes or actuator controls exist.
 * A false hardware callback is a hard bus fault, not permission to retry TX.
 * Call poll continuously (preferably <1 ms apart at 9600 baud); UART errors
 * and scheduler stalls invalidate the current sample. */
typedef struct {
    bool (*rx_byte)(void *ctx, uint8_t *byte); /* true iff one byte read */
    bool (*tx_ready)(void *ctx);
    bool (*tx_byte)(void *ctx, uint8_t byte);
    bool (*tx_complete)(void *ctx); /* UART TC, never TXE */
    bool (*fault)(void *ctx);       /* FE/NE/ORE/PE; clears hardware flags */
    void (*de)(void *ctx, bool high); /* active-high DE, /RE shared */
    void *ctx;
} sweac_turbidity_uart_io;
typedef struct {
    sweac_turbidity sensor;
    sweac_turbidity_uart_io io;
    uint8_t request[8];
    uint8_t tx_next;
    uint32_t next_request_ms, last_poll_ms;
    bool transmitting, started;
} sweac_turbidity_uart;
/* Returns false on missing callbacks. Init keeps transmitter in listen mode. */
bool sweac_turbidity_uart_init(sweac_turbidity_uart *port,
                               sweac_turbidity_uart_io io, uint8_t slave,
                               uint32_t now_ms);
/* Pure scheduling limit: at most 8 RX reads and 1 TX write per call. */
void sweac_turbidity_uart_poll(sweac_turbidity_uart *port, uint32_t now_ms);
#endif
