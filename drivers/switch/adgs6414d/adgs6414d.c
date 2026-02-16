/***************************************************************************//**
 *   @file   adgs6414d.c
 *   @brief  Implementation of ADGS6414D Driver.
 *   @author Antoniu Miclaus (antoniu.miclaus@analog.com)
********************************************************************************
 * Copyright 2025(c) Analog Devices, Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of Analog Devices, Inc. nor the names of its
 *    contributors may be used to endorse or promote products derived from this
 *    software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY ANALOG DEVICES, INC. "AS IS" AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL ANALOG DEVICES, INC. BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA,
 * OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
 * LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
 * NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*******************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include "adgs6414d.h"
#include "no_os_error.h"
#include "no_os_alloc.h"

/**
 * Compute CRC-8 using polynomial x^8 + x^2 + x + 1 (0x07) with seed 0.
 * @param data - Pointer to data buffer.
 * @param len - Length of data in bytes.
 * @return Computed CRC-8 value.
 */
uint8_t adgs6414d_compute_crc8(uint8_t *data, uint8_t len)
{
	uint8_t crc = 0x00;
	uint8_t i, bit;

	for (i = 0; i < len; i++) {
		crc ^= data[i];
		for (bit = 0; bit < 8; bit++) {
			if (crc & 0x80)
				crc = (crc << 1) ^ ADGS6414D_CRC8_POLYNOMIAL;
			else
				crc <<= 1;
		}
	}

	return crc;
}

/**
 * SPI write operation (standard mode without CRC).
 * @param dev - The device structure.
 * @param reg_addr - Register address.
 * @param data - Data to write.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_spi_write(struct adgs6414d_dev *dev, uint8_t reg_addr,
			uint8_t data)
{
	uint8_t buf[2];

	if (!dev)
		return -EINVAL;

	buf[0] = ADGS6414D_CMD_WRITE | (reg_addr & 0x7F);
	buf[1] = data;

	return no_os_spi_write_and_read(dev->spi_desc, buf, 2);
}

/**
 * SPI write operation with CRC.
 * @param dev - The device structure.
 * @param reg_addr - Register address.
 * @param data - Data to write.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_spi_write_crc(struct adgs6414d_dev *dev, uint8_t reg_addr,
			    uint8_t data)
{
	uint8_t buf[3];

	if (!dev)
		return -EINVAL;

	buf[0] = ADGS6414D_CMD_WRITE | (reg_addr & 0x7F);
	buf[1] = data;
	buf[2] = adgs6414d_compute_crc8(buf, 2);

	return no_os_spi_write_and_read(dev->spi_desc, buf, 3);
}

/**
 * SPI read operation (standard mode without CRC).
 * @param dev - The device structure.
 * @param reg_addr - Register address.
 * @param data - Pointer to store read data.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_spi_read(struct adgs6414d_dev *dev, uint8_t reg_addr,
		       uint8_t *data)
{
	uint8_t buf[2];
	int ret;

	if (!dev || !data)
		return -EINVAL;

	buf[0] = ADGS6414D_CMD_READ | (reg_addr & 0x7F);
	buf[1] = 0x00;

	ret = no_os_spi_write_and_read(dev->spi_desc, buf, 2);
	if (ret)
		return ret;

	*data = buf[1];

	return 0;
}

/**
 * SPI read operation with CRC.
 * @param dev - The device structure.
 * @param reg_addr - Register address.
 * @param data - Pointer to store read data.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_spi_read_crc(struct adgs6414d_dev *dev, uint8_t reg_addr,
			   uint8_t *data)
{
	uint8_t buf[3];
	uint8_t expected_crc;
	int ret;

	if (!dev || !data)
		return -EINVAL;

	buf[0] = ADGS6414D_CMD_READ | (reg_addr & 0x7F);
	buf[1] = 0x00;
	buf[2] = 0x00;

	ret = no_os_spi_write_and_read(dev->spi_desc, buf, 3);
	if (ret)
		return ret;

	expected_crc = adgs6414d_compute_crc8(&buf[1], 1);

	if (buf[2] != expected_crc)
		return -EIO;

	*data = buf[1];

	return 0;
}

/**
 * Update the error configuration register.
 * @param dev - The device structure.
 * @return 0 in case of success, negative error code otherwise.
 */
static int adgs6414d_update_err_config(struct adgs6414d_dev *dev)
{
	if (dev->crc_en)
		return adgs6414d_spi_write_crc(dev, ADGS6414D_REG_ERR_CONFIG,
					       dev->err_config);
	else
		return adgs6414d_spi_write(dev, ADGS6414D_REG_ERR_CONFIG,
					   dev->err_config);
}

/**
 * Enable or disable CRC error detection.
 * @param dev - The device structure.
 * @param enable - true to enable, false to disable.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_crc_enable(struct adgs6414d_dev *dev, bool enable)
{
	int ret;

	if (!dev)
		return -EINVAL;

	if (enable)
		dev->err_config |= ADGS6414D_ERR_CFG_CRC_EN;
	else
		dev->err_config &= ~ADGS6414D_ERR_CFG_CRC_EN;

	ret = adgs6414d_update_err_config(dev);
	if (ret)
		return ret;

	dev->crc_en = enable;

	return 0;
}

/**
 * Read the error flags register.
 * @param dev - The device structure.
 * @param flags - Pointer to store error flags.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_get_err_flags(struct adgs6414d_dev *dev, uint8_t *flags)
{
	if (!dev || !flags)
		return -EINVAL;

	if (dev->crc_en)
		return adgs6414d_spi_read_crc(dev, ADGS6414D_REG_ERR_FLAGS, flags);
	else
		return adgs6414d_spi_read(dev, ADGS6414D_REG_ERR_FLAGS, flags);
}

/**
 * Clear the error flags register.
 * Sends special command 0x6CA9 to clear all error flags.
 * @param dev - The device structure.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_clear_err_flags(struct adgs6414d_dev *dev)
{
	uint8_t buf_crc[3];
	uint8_t buf[2];

	if (!dev)
		return -EINVAL;

	if (dev->crc_en) {
		buf_crc[0] = ADGS6414D_ERR_CLR_CMD_MSB;
		buf_crc[1] = ADGS6414D_ERR_CLR_CMD_LSB;
		buf_crc[2] = adgs6414d_compute_crc8(buf_crc, 2);
		return no_os_spi_write_and_read(dev->spi_desc, buf_crc, 3);
	}

	buf[0] = ADGS6414D_ERR_CLR_CMD_MSB;
	buf[1] = ADGS6414D_ERR_CLR_CMD_LSB;
	return no_os_spi_write_and_read(dev->spi_desc, buf, 2);
}

/**
 * Perform software reset.
 * @param dev - The device structure.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_soft_reset(struct adgs6414d_dev *dev)
{
	int ret;

	if (!dev)
		return -EINVAL;

	if (dev->crc_en) {
		ret = adgs6414d_spi_write_crc(dev, ADGS6414D_REG_SOFT_RESETB,
					      ADGS6414D_SOFT_RESET_VAL1);
		if (ret)
			return ret;

		ret = adgs6414d_spi_write_crc(dev, ADGS6414D_REG_SOFT_RESETB,
					      ADGS6414D_SOFT_RESET_VAL2);
		if (ret)
			return ret;
	} else {
		ret = adgs6414d_spi_write(dev, ADGS6414D_REG_SOFT_RESETB,
					  ADGS6414D_SOFT_RESET_VAL1);
		if (ret)
			return ret;

		ret = adgs6414d_spi_write(dev, ADGS6414D_REG_SOFT_RESETB,
					  ADGS6414D_SOFT_RESET_VAL2);
		if (ret)
			return ret;
	}

	dev->switch_state = 0x00;
	dev->crc_en = false;
	dev->err_config = ADGS6414D_ERR_CFG_DEFAULT;

	return 0;
}

/**
 * Set switch state for a specific channel.
 * @param dev - The device structure.
 * @param channel - Switch channel (0-7).
 * @param state - Switch state (true = closed, false = open).
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_set_switch(struct adgs6414d_dev *dev, uint8_t channel, bool state)
{
	int ret;
	uint8_t new_state;

	if (!dev)
		return -EINVAL;

	if (channel >= ADGS6414D_NUM_SWITCHES)
		return -EINVAL;

	if (state)
		new_state = dev->switch_state | (1 << channel);
	else
		new_state = dev->switch_state & ~(1 << channel);

	if (dev->crc_en)
		ret = adgs6414d_spi_write_crc(dev, ADGS6414D_REG_SW_DATA, new_state);
	else
		ret = adgs6414d_spi_write(dev, ADGS6414D_REG_SW_DATA, new_state);

	if (ret)
		return ret;

	dev->switch_state = new_state;

	return 0;
}

/**
 * Get switch state for a specific channel.
 * @param dev - The device structure.
 * @param channel - Switch channel (0-7).
 * @param state - Pointer to store the switch state.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_get_switch(struct adgs6414d_dev *dev, uint8_t channel,
			 bool *state)
{
	if (!dev || !state)
		return -EINVAL;

	if (channel >= ADGS6414D_NUM_SWITCHES)
		return -EINVAL;

	*state = (dev->switch_state & (1 << channel)) ? true : false;

	return 0;
}

/**
 * Set multiple switches at once using bitmask.
 * @param dev - The device structure.
 * @param mask - Bitmask for switch states (bit 0 = SW1, bit 7 = SW8).
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_set_switches(struct adgs6414d_dev *dev, uint8_t mask)
{
	int ret;

	if (!dev)
		return -EINVAL;

	if (dev->crc_en)
		ret = adgs6414d_spi_write_crc(dev, ADGS6414D_REG_SW_DATA, mask);
	else
		ret = adgs6414d_spi_write(dev, ADGS6414D_REG_SW_DATA, mask);

	if (ret)
		return ret;

	dev->switch_state = mask;

	return 0;
}

/**
 * Get all switch states as bitmask.
 * @param dev - The device structure.
 * @param mask - Pointer to store the switch states bitmask.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_get_switches(struct adgs6414d_dev *dev, uint8_t *mask)
{
	if (!dev || !mask)
		return -EINVAL;


	return adgs6414d_spi_read(dev, ADGS6414D_REG_SW_DATA, mask);
}

/**
 * Initialize the device.
 * @param device - The device structure.
 * @param init_param - The structure that contains the device initial
 *                     parameters.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_init(struct adgs6414d_dev **device,
		   struct adgs6414d_init_param *init_param)
{
	struct adgs6414d_dev *dev;
	int ret;

	if (!device || !init_param)
		return -EINVAL;

	dev = (struct adgs6414d_dev *)no_os_malloc(sizeof(*dev));
	if (!dev)
		return -ENOMEM;

	ret = no_os_spi_init(&dev->spi_desc, init_param->spi_init);
	if (ret)
		goto error_spi;

	dev->crc_en = false;
	dev->err_config = ADGS6414D_ERR_CFG_DEFAULT;
	dev->switch_state = init_param->initial_state;

	if (init_param->sclk_err_en)
		dev->err_config |= ADGS6414D_ERR_CFG_SCLK_EN;
	else
		dev->err_config &= ~ADGS6414D_ERR_CFG_SCLK_EN;

	if (init_param->rw_err_en)
		dev->err_config |= ADGS6414D_ERR_CFG_RW_EN;
	else
		dev->err_config &= ~ADGS6414D_ERR_CFG_RW_EN;

	ret = adgs6414d_update_err_config(dev);
	if (ret)
		goto error_config;

	if (init_param->crc_en) {
		ret = adgs6414d_crc_enable(dev, true);
		if (ret)
			goto error_config;
	}

	ret = adgs6414d_clear_err_flags(dev);
	if (ret)
		goto error_config;

	ret = adgs6414d_set_switches(dev, init_param->initial_state);
	if (ret)
		goto error_config;

	*device = dev;

	return 0;

error_config:
	no_os_spi_remove(dev->spi_desc);
error_spi:
	no_os_free(dev);

	return ret;
}

/**
 * Free the resources allocated by adgs6414d_init().
 * @param dev - The device structure.
 * @return 0 in case of success, negative error code otherwise.
 */
int adgs6414d_remove(struct adgs6414d_dev *dev)
{
	if (!dev)
		return -EINVAL;

	no_os_spi_remove(dev->spi_desc);
	no_os_free(dev);

	return 0;
}
