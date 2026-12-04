/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>

#include <pbl/drivers/uart/idf.h>

#include <idf_host.h>
#include <idf_host_lines.h>
#include <pbl_arch_idf.h>

static void prv_rx_isr(void *arg) {
  const struct pbl_uart *uart = arg;
  uint8_t buf[32];
  size_t n;

  while ((n = pbl_uart_idf__bottom_read(buf, sizeof(buf))) > 0U) {
    for (size_t i = 0U; i < n; i++) {
      (void)pbl_uart_receive(uart, buf[i]);
    }
  }
}

static int prv_early_init(const struct pbl_uart *uart) {
  return 0;
}

static int prv_init(const struct pbl_uart *uart) {
  pbl_idf_irq_connect(IDF_LINE_CONSOLE_RX, prv_rx_isr, (void *)uart);
  pbl_uart_idf__bottom_start();

  return 0;
}

static int prv_configure(const struct pbl_uart *uart, const struct pbl_uart_config *cfg) {
  if (cfg->parity != PBL_UART_PARITY_NONE || cfg->flow_ctrl != PBL_UART_FLOW_CTRL_NONE) {
    return -ENOTSUP;
  }

  return 0;
}

static void prv_poll_out(const struct pbl_uart *uart, uint8_t c) {
  idf_host_console_write((const char *)&c, 1U);
}

static int prv_rx_enable(const struct pbl_uart *uart) {
  return 0;
}

static void prv_rx_disable(const struct pbl_uart *uart) {
}

static const struct pbl_uart_ops s_ops = {
  .early_init = prv_early_init,
  .init = prv_init,
  .configure = prv_configure,
  .poll_out = prv_poll_out,
  .rx_enable = prv_rx_enable,
  .rx_disable = prv_rx_disable,
};

PBL_UART_STATE_DEFINE(pbl_uart_idf_console);
const struct pbl_uart pbl_uart_idf_console =
    PBL_UART_INIT(pbl_uart_idf_console, "console", nullptr, &s_ops, 115200);
PBL_DEVICE_REGISTER(pbl_uart_idf_console, &pbl_uart_idf_console.dev);
