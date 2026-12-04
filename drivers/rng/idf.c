/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/drivers/rng/driver.h>
#include <pbl/drivers/rng/idf.h>

static int prv_read_word(const struct pbl_rng *rng, uint32_t *word) {
  *word = pbl_rng_idf__bottom_read();

  return 0;
}

static const struct pbl_rng_ops s_ops = {
  .read_word = prv_read_word,
};

PBL_RNG_STATE_DEFINE(pbl_rng_idf);
const struct pbl_rng pbl_rng_idf = PBL_RNG_INIT(pbl_rng_idf, "rng", nullptr, &s_ops);
PBL_DEVICE_REGISTER(pbl_rng_idf, &pbl_rng_idf.dev);
