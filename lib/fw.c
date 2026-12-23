/*
 * Microsemi Switchtec(tm) PCIe Management Library
 * Copyright (c) 2017, Microsemi Corporation
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 *
 */

/**
 * @file
 * @brief Switchtec core library functions for firmware operations
 */

#define SWITCHTEC_LIB_CORE

#include "switchtec_priv.h"
#include "switchtec/switchtec.h"
#include "switchtec/errors.h"
#include "switchtec/endian.h"
#include "switchtec/utils.h"
#include "switchtec/mfg.h"
#include "switchtec/flash.h"

#include <unistd.h>
#include <sys/time.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>

#define FW_DL_MAX_RETRIES    5
#define FW_DL_RETRY_DELAY_US 100000
#define FW_DL_MRPC_TIMEOUT_MS 120000

/**
 * @defgroup Firmware Firmware Management
 * @brief Retrieve firmware information and update or retrieve images
 *
 * switchtec_fw_write_fd() may be used to update a Switchtec firmware
 * image. switchtec_fw_read_fd() can retrieve a firmware image into a
 * local file. switchtec_fw_img_info() and switchtec_fw_cfg_info() may
 * be used to query information about the currently programmed images.
 * @{
 */

struct switchtec_fw_footer_gen3 {
	char magic[4];
	uint32_t image_len;
	uint32_t load_addr;
	uint32_t version;
	uint32_t rsvd;
	uint32_t header_crc;
	uint32_t image_crc;
};

enum switchtec_fw_part_type_gen4 {
	SWITCHTEC_FW_IMG_TYPE_MAP_GEN4 = 0x0,
	SWITCHTEC_FW_IMG_TYPE_KEYMAN_GEN4 = 0x1,
	SWITCHTEC_FW_IMG_TYPE_BL2_GEN4 = 0x2,
	SWITCHTEC_FW_IMG_TYPE_CFG_GEN4 = 0x3,
	SWITCHTEC_FW_IMG_TYPE_IMG_GEN4 = 0x4,
	SWITCHTEC_FW_IMG_TYPE_NVLOG_GEN4 = 0x5,
	SWITCHTEC_FW_IMG_TYPE_SEEPROM_GEN4 = 0xFE,
	SWITCHTEC_FW_IMG_TYPE_UNKNOWN_GEN4,
};

enum switchtec_fw_part_type_gen5 {
	SWITCHTEC_FW_IMG_TYPE_MAP_GEN5 = 0x0,
	SWITCHTEC_FW_IMG_TYPE_KEYMAN_GEN5 = 0x1,
	SWITCHTEC_FW_IMG_TYPE_RIOT_GEN5 = 0x2,
	SWITCHTEC_FW_IMG_TYPE_BL2_GEN5 = 0x3,
	SWITCHTEC_FW_IMG_TYPE_CFG_GEN5 = 0x4,
	SWITCHTEC_FW_IMG_TYPE_IMG_GEN5 = 0x5,
	SWITCHTEC_FW_IMG_TYPE_NVLOG_GEN5 = 0x6,
	SWITCHTEC_FW_IMG_TYPE_SEEPROM_GEN5 = 0xFE,
	SWITCHTEC_FW_IMG_TYPE_UNKNOWN_GEN5,
};

enum switchtec_fw_part_type_gen6 {
	SWITCHTEC_FW_IMG_TYPE_MAP_GEN6 = 0x0,
	SWITCHTEC_FW_IMG_TYPE_KEYMAN_GEN6 = 0x1,
	SWITCHTEC_FW_IMG_TYPE_BL2_GEN6 = 0x2,
	SWITCHTEC_FW_IMG_TYPE_CFG_GEN6 = 0x3,
	SWITCHTEC_FW_IMG_TYPE_IMG_GEN6 = 0x4,
	SWITCHTEC_FW_IMG_TYPE_NVLOG_GEN6 = 0x5,
	SWITCHTEC_FW_IMG_TYPE_CERT_GEN6 = 0x6,
	SWITCHTEC_FW_IMG_TYPE_DBG_GEN6 = 0x7,
	SWITCHTEC_FW_IMG_TYPE_SEEPROM_GEN6 = 0xFE,
	SWITCHTEC_FW_IMG_TYPE_UNKNOWN_GEN6,
};

struct switchtec_fw_metadata_gen4 {
	char magic[4];
	char sub_magic[4];
	uint32_t hdr_version;
	uint32_t secure_version;
	uint32_t header_len;
	uint32_t metadata_len;
	uint32_t image_len;
	uint32_t type;
	uint8_t fw_id;
	uint8_t rsvd[3];
	uint32_t version;
	uint32_t sequence;
	uint32_t reserved1;
	uint8_t date_str[8];
	uint8_t time_str[8];
	uint8_t img_str[16];
	uint8_t rsvd1[4];
	uint32_t image_crc;
	uint8_t public_key_modulus[512];
	uint8_t public_key_exponent[4];
	uint8_t uart_port;
	uint8_t uart_rate;
	uint8_t bist_enable;
	uint8_t bist_gpio_pin_cfg;
	uint8_t bist_gpio_level_cfg;
	uint8_t rsvd2[3];
	uint32_t xml_version;
	uint32_t relocatable_img_len;
	uint32_t link_addr;
	uint32_t header_crc;
};

struct switchtec_fw_metadata_gen5 {
	char magic[4];
	char sub_magic[4];
	uint32_t hdr_version;
	uint32_t secure_version;
	uint32_t header_len;
	uint32_t metadata_len;
	uint32_t image_len;
	uint32_t type;
	uint8_t fw_id;
	uint8_t rsvd[3];
	uint32_t version;
	uint32_t sequence;
	uint32_t reserved1;
	uint8_t date_str[8];
	uint8_t time_str[8];
	uint8_t img_str[16];
	uint8_t rsvd1[4];
	uint32_t image_crc;
	uint8_t public_key_modulus[512];
	uint8_t public_key_exponent[4];
	uint8_t uart_port;
	uint8_t uart_rate;
	uint8_t bist_enable;
	uint8_t bist_gpio_pin_cfg;
	uint8_t bist_gpio_level_cfg;
	uint8_t rollback_enable;
	uint8_t rsvd2[2];
	uint32_t xml_version;
	uint32_t relocatable_img_len;
	uint32_t link_addr;
	uint32_t header_crc;
};

struct switchtec_fw_metadata_gen6 {
	char magic[4];
	char sub_magic[4];
	uint32_t hdr_version;
	uint32_t secure_version;
	uint32_t header_len;
	uint32_t metadata_len;
	uint32_t image_len;
	uint32_t type;
	uint8_t fw_id;
	uint8_t rsvd[3];
	uint32_t version;
	uint32_t sequence;
	uint32_t reserved1;
	uint8_t date_str[8];
	uint8_t time_str[8];
	uint8_t img_str[16];
	uint8_t rsvd1[4];
	uint32_t image_crc;
	uint8_t public_key_modulus[512];
	uint8_t public_key_exponent[4];
	uint8_t uart_port;
	uint8_t uart_rate;
	uint8_t bist_enable;
	uint8_t bist_gpio_pin_cfg;
	uint8_t bist_gpio_level_cfg;
	uint8_t rollback_enable;
	uint8_t rsvd2[2];
	uint32_t xml_version;
	uint32_t relocatable_img_len;
	uint32_t link_addr;
	uint32_t header_crc;
};

struct switchtec_fw_image_header_gen3 {
	char magic[4];
	uint32_t image_len;
	uint32_t type;
	uint32_t load_addr;
	uint32_t version;
	uint32_t rsvd[9];
	uint32_t header_crc;
	uint32_t image_crc;
};

typedef enum {
	MRPC_FW_IMG_GET_CMD_START = 0,
	MRPC_FW_IMG_GET_CMD_NEXT = 1,

	MRPC_FW_IMG_GET_CMD_MAX
} mrpc_fw_img_get_cmd_e;

struct cmd_fwget {
	uint8_t subcmd;
	uint8_t fw_type;
	uint8_t fw_slot;
	uint8_t f_from_start;
};

static uint32_t get_fw_tx_id(struct switchtec_dev *dev)
{
	if (switchtec_is_gen6(dev))
		return MRPC_FW_TX_GEN6;
	if (switchtec_is_gen5(dev))
		return MRPC_FW_TX_GEN5;

	return MRPC_FW_TX;
}

static int switchtec_fw_dlstatus(struct switchtec_dev *dev,
				 enum switchtec_fw_dlstatus *status,
				 enum mrpc_bg_status *bgstatus)
{
	uint32_t cmd = MRPC_FWDNLD;
	uint32_t subcmd = MRPC_FWDNLD_GET_STATUS;
	struct {
		uint8_t dlstatus;
		uint8_t bgstatus;
		uint16_t reserved;
	} result;
	int ret;

	if (switchtec_boot_phase(dev) != SWITCHTEC_BOOT_PHASE_FW)
		cmd = get_fw_tx_id(dev);

	ret = switchtec_cmd(dev, cmd, &subcmd, sizeof(subcmd),
			    &result, sizeof(result));

	if (ret)
		return ret;

	if (status != NULL)
		*status = result.dlstatus;

	if (bgstatus != NULL)
		*bgstatus = result.bgstatus;

	return 0;
}

static int switchtec_fw_wait(struct switchtec_dev *dev,
			     enum switchtec_fw_dlstatus *status)
{
	enum mrpc_bg_status bgstatus;
	int ret;
	int retries;

	do {
		usleep(5000);

		retries = FW_DL_MAX_RETRIES;
		do {
			ret = switchtec_fw_dlstatus(dev, status, &bgstatus);
			if (ret == 0)
				break;
			usleep(FW_DL_RETRY_DELAY_US *
			       (FW_DL_MAX_RETRIES - retries + 1));
		} while (--retries > 0);

		if (ret < 0)
			return ret;

		if (bgstatus == MRPC_BG_STAT_OFFSET)
			return SWITCHTEC_DLSTAT_ERROR_OFFSET;

		if (bgstatus == MRPC_BG_STAT_ERROR) {
			if (*status != SWITCHTEC_DLSTAT_INPROGRESS &&
			    *status != SWITCHTEC_DLSTAT_COMPLETES &&
			    *status != SWITCHTEC_DLSTAT_SUCCESS_FIRM_ACT &&
			    *status != SWITCHTEC_DLSTAT_SUCCESS_DATA_ACT)
				return *status;
			else
				return SWITCHTEC_DLSTAT_ERROR_PROGRAM;
		}

	} while (bgstatus == MRPC_BG_STAT_INPROGRESS);

	return 0;
}

static int fw_gasop_cmd(struct switchtec_dev *dev, uint32_t cmd,
			const void *payload, size_t payload_len,
			void *resp, size_t resp_len)
{
	struct mrpc_regs __gas *mrpc = &dev->gas_map->mrpc;
	struct timeval tv;
	long long start, now;
	int status;
	int ret;
	__memcpy_to_gas(dev, &mrpc->input_data, payload, payload_len);
	asm volatile("sfence" ::: "memory");
	__gas_write32(dev, cmd, &mrpc->cmd);
	asm volatile("sfence" ::: "memory");

	gettimeofday(&tv, NULL);
	start = tv.tv_sec * 1000 + tv.tv_usec / 1000;

	/* Poll until command completes (status == DONE or ERROR) */
	while (1) {
		usleep(2000);

		status = __gas_read32(dev, &mrpc->status);

		/* 0xffffffff = EP temporarily unresponsive (flash busy) */
		if (status == (int)0xffffffff)
			goto check_timeout;

		if (status == SWITCHTEC_MRPC_STATUS_INPROGRESS)
			goto check_timeout;

		/* Any other value (DONE, ERROR, INTERRUPTED) = complete */
		break;

check_timeout:
		gettimeofday(&tv, NULL);
		now = tv.tv_sec * 1000 + tv.tv_usec / 1000;
		if (now - start >= FW_DL_MRPC_TIMEOUT_MS) {
			errno = ETIMEDOUT;
			return -errno;
		}
	}

	if (status == SWITCHTEC_MRPC_STATUS_INTERRUPTED) {
		errno = ENXIO;
		return -errno;
	}

	if (status == SWITCHTEC_MRPC_STATUS_ERROR) {
		errno = __gas_read32(dev, &mrpc->ret_value);
		return errno;
	}

	if (status != SWITCHTEC_MRPC_STATUS_DONE) {
		errno = ENXIO;
		return -errno;
	}

	ret = __gas_read32(dev, &mrpc->ret_value);
	if (ret)
		errno = ret;

	if (resp)
		__memcpy_from_gas(dev, resp, &mrpc->output_data, resp_len);

	return ret;
}

static int fw_dlstatus_gas(struct switchtec_dev *dev, uint32_t cmd_id,
			   enum switchtec_fw_dlstatus *status,
			   enum mrpc_bg_status *bgstatus)
{
	uint32_t subcmd = MRPC_FWDNLD_GET_STATUS;
	struct {
		uint8_t dlstatus;
		uint8_t bgstatus;
		uint16_t reserved;
	} result;
	int ret;

	ret = fw_gasop_cmd(dev, cmd_id, &subcmd, sizeof(subcmd),
			   &result, sizeof(result));
	if (ret)
		return ret;

	if (status != NULL)
		*status = result.dlstatus;
	if (bgstatus != NULL)
		*bgstatus = result.bgstatus;

	return 0;
}

static int fw_wait_gas(struct switchtec_dev *dev, uint32_t cmd_id,
		       enum switchtec_fw_dlstatus *status)
{
	enum mrpc_bg_status bgstatus;
	int ret;

	do {
		usleep(5000);

		ret = fw_dlstatus_gas(dev, cmd_id, status, &bgstatus);
		if (ret < 0)
			return ret;

		if (bgstatus == MRPC_BG_STAT_OFFSET)
			return SWITCHTEC_DLSTAT_ERROR_OFFSET;

		if (bgstatus == MRPC_BG_STAT_ERROR) {
			if (*status != SWITCHTEC_DLSTAT_INPROGRESS &&
			    *status != SWITCHTEC_DLSTAT_COMPLETES &&
			    *status != SWITCHTEC_DLSTAT_SUCCESS_FIRM_ACT &&
			    *status != SWITCHTEC_DLSTAT_SUCCESS_DATA_ACT)
				return *status;
			else
				return SWITCHTEC_DLSTAT_ERROR_PROGRAM;
		}

	} while (bgstatus == MRPC_BG_STAT_INPROGRESS);

	return 0;
}

static int set_redundant(struct switchtec_dev *dev, int type, int set)
{
	int ret;
	char *part_types[] = {
		"KEYMAN",
		"RIOT",
		"BL2",
		"CFG",
		"MAIN-FW"
	};

	struct {
		uint8_t subcmd;
		uint8_t part_type;
		uint8_t redundant_val;
		uint8_t reserved;
	} cmd;

	cmd.subcmd = MRPC_FWDNLD_SET_RDNDNT;
	cmd.redundant_val = set;
	if (switchtec_is_gen6(dev) && type != 1)
		cmd.part_type = type - 1;
	else
		cmd.part_type = type;

	printf("%s redundant flag \t(%s)\n", set ? "Checking" : "Un-checking",
	       part_types[type-1]);
	ret = switchtec_cmd(dev, MRPC_FWDNLD, &cmd, sizeof(cmd), NULL, 0);
	if (ret) {
		fprintf(stderr, "Error: setting redudant flag \t(%s)\n",
			part_types[type-1]);
		return 1;
	}
	else {
		printf("Success: set redundant flag \t(%s)\n",
		       part_types[type-1]);
	}
	return 0;
}

/**
 * @brief Set the redundant image flag for the specified image types
 * @param[in] dev        Switchtec device handle
 * @param[in] toggle_arr Pointer to the array of togglable image types
 * @return 0 on success, error code on failure
 */
int switchtec_fw_set_redundant_flag (struct switchtec_dev *dev, int keyman,
				     int riot, int bl2, int cfg, int fw,
				     int set)
{
	int ret = 0;
	if (keyman)
		ret += set_redundant(dev, SWITCHTEC_PART_TYPE_KEYMAN, set);
	if (riot)
		ret += set_redundant(dev, SWITCHTEC_PART_TYPE_RC, set);
	if (bl2)
		ret += set_redundant(dev, SWITCHTEC_PART_TYPE_BL2, set);
	if (cfg)
		ret += set_redundant(dev, SWITCHTEC_PART_TYPE_CFG, set);
	if (fw)
		ret += set_redundant(dev, SWITCHTEC_PART_TYPE_FW, set);

	return ret;
}

/**
 * @brief Download fwimg file from device
 * @brief Write a firmware file to the switchtec device
 * @param[in] dev		Switchtec device handle
 * @param[in] fd		File descriptor for the image file to write
 * @param[in] fw_type		Firmware type to download
 * @param[in] fw_slot		Firmware slot to download
 * @param[in] progress_callback If not NULL, this function will be called to
 * 	indicate the progress.
 * @return 0 on success, error code on failure
 *
 * The fw_img_get command will download the firmware image corresponding to fw type and slot
 * from the device to the file descriptor provided.
 */
int switchtec_fw_img_get(struct switchtec_dev *dev, int fd,
			 enum switchtec_fw_type_gen6 fw_type, int fw_slot,
			 size_t image_len,
			 void (*progress_callback)(int cur, int tot))
{
	struct cmd_fwget cmd = {0};

	struct fw_img_get_resp_t {
		uint8_t status;
		uint8_t fw_type;
		uint8_t fw_slot;
		uint8_t reserved;
		uint32_t total_len;
		uint32_t offset;
		uint32_t chunk_len;
		uint32_t *data;
	};

	uint8_t resp[MRPC_MAX_DATA_LEN] = {};
	struct fw_img_get_resp_t *fw_img_get_resp = (struct fw_img_get_resp_t *)resp;
	size_t total_written = 0;
	size_t target_len;
	int ret;

	/* erase existing file */
	if (ftruncate(fd, 0) == -1) {
		perror("ftruncate");
		return 1;
	}

	cmd.subcmd = 0;
	cmd.fw_type = fw_type;
	cmd.fw_slot = fw_slot;
	cmd.f_from_start = MRPC_FW_IMG_GET_CMD_START;

	ret = switchtec_cmd(dev, MRPC_FW_IMG_GET, &cmd, sizeof(cmd),
		resp, sizeof(resp));

	if (ret) {
		printf("Error during FW image get\n");
		return ret;
	}

	target_len = image_len ? image_len : fw_img_get_resp->total_len;

	size_t to_write = fw_img_get_resp->chunk_len;
	if (to_write > target_len)
		to_write = target_len;

	size_t written = write(fd, (void *)(&fw_img_get_resp->data), to_write);
	if (written != to_write) {
		perror("Error writing to file");
		return 1;
	}
	total_written += written;

	if (progress_callback)
		progress_callback(total_written, target_len);

	while (total_written < target_len) {
		cmd.subcmd = 0;
		cmd.fw_type = fw_type;
		cmd.fw_slot = fw_slot;
		cmd.f_from_start = MRPC_FW_IMG_GET_CMD_NEXT;

		ret = switchtec_cmd(dev, MRPC_FW_IMG_GET, &cmd, sizeof(cmd),
			resp, sizeof(resp));

		if (ret) {
			printf("Error during FW image get\n");
			return ret;
		}

		to_write = fw_img_get_resp->chunk_len;
		if (total_written + to_write > target_len)
			to_write = target_len - total_written;

		written = write(fd, (void *)(&fw_img_get_resp->data),
				to_write);
		if (written != to_write) {
			perror("Error writing to file");
			return 1;
		}
		total_written += written;

		if (progress_callback)
			progress_callback(total_written, target_len);
	}

	return 0;
}

static int switchtec_cmd_nopoll(struct switchtec_dev *dev, uint32_t cmd_id,
				const void *payload, size_t payload_len)
{
	struct mrpc_regs __gas *mrpc = &dev->gas_map->mrpc;

	__memcpy_to_gas(dev, &mrpc->input_data, payload, payload_len);
	__gas_write32_no_retry(dev, cmd_id, &mrpc->cmd);
	return 0;
}

/**
 * @brief Toggle the active firmware partition for the main or configuration
 *	images.
 * @param[in] dev        Switchtec device handle
 * @param[in] toggle_bl2 Set to 1 to toggle the BL2 FW image
 * @param[in] toggle_key Set to 1 to toggle the key manifest FW image
 * @param[in] toggle_fw  Set to 1 to toggle the main FW image
 * @param[in] toggle_cfg Set to 1 to toggle the config FW image
 * @return 0 on success, error code on failure
 */
int switchtec_fw_toggle_active_partition(struct switchtec_dev *dev,
					 int toggle_bl2, int toggle_key,
					 int toggle_fw, int toggle_cfg,
					 int toggle_riotcore)
{
	uint32_t cmd_id;
	size_t cmd_size;
	int ret;
	struct {
		uint8_t subcmd;
		uint8_t toggle_fw;
		uint8_t toggle_cfg;
		uint8_t toggle_bl2;
		uint8_t toggle_key;
		uint8_t toggle_riotcore;
		uint16_t reserved;
	} cmd;

	if (switchtec_boot_phase(dev) == SWITCHTEC_BOOT_PHASE_BL2) {
		cmd_size = sizeof(cmd);
		cmd_id = get_fw_tx_id(dev);
		memset(&cmd, 0, sizeof(cmd));
		cmd.subcmd = MRPC_FW_TX_TOGGLE;

		if (toggle_fw || toggle_cfg) {
			cmd.toggle_fw = !!toggle_fw;
			cmd.toggle_cfg = !!toggle_cfg;
			ret = switchtec_cmd_nopoll(dev, cmd_id, &cmd,
						   cmd_size);
			if (ret)
				return ret;
			cmd.toggle_fw = 0;
			cmd.toggle_cfg = 0;
			/*
			 * Main firmware parition needs time to toggle due to the CRC 
			 * validation in firmware, give at least 5 seconds before 
			 * the next operation to avoid hanging issues.
			 */
			if (toggle_fw)
				usleep(5000000);
		}

		if (toggle_bl2) {
			cmd.toggle_bl2 = 1;
			switchtec_cmd_nopoll(dev, cmd_id, &cmd, cmd_size);
		}

		return 0;
	}

	cmd_id = MRPC_FWDNLD;
	cmd.subcmd = MRPC_FWDNLD_TOGGLE;
	cmd.toggle_bl2 = !!toggle_bl2;
	cmd.toggle_key = !!toggle_key;
	cmd.toggle_fw = !!toggle_fw;
	cmd.toggle_cfg = !!toggle_cfg;
	if (switchtec_is_gen5(dev))
		cmd.toggle_riotcore = !!toggle_riotcore;
	cmd_size = sizeof(cmd);

	return switchtec_cmd(dev, cmd_id, &cmd, cmd_size,
			     NULL, 0);
}

/**
 * @brief Erase both Debug Token partition copies (Gen6 only).
 *
 * Issues MRPC_FWDNLD with sub_cmd MRPC_FWDNLD_TOKEN_PART_ERASE, which
 * triggers the firmware's mrpc_fwdnld_sub_cmd_token_part_erase() handler
 * and erases both Debug Token partition slots.
 *
 * @param[in] dev Switchtec device handle
 *
 * @return 0 on success, error code on failure
 */
int switchtec_fw_debug_token_part_erase(struct switchtec_dev *dev)
{
	uint8_t subcmd = MRPC_FWDNLD_TOKEN_PART_ERASE;

	return switchtec_cmd(dev, MRPC_FWDNLD, &subcmd, sizeof(subcmd),
			     NULL, 0);
}

struct cmd_fwdl {
	struct cmd_fwdl_hdr {
		uint8_t subcmd;
		uint8_t dont_activate;
		uint8_t reserved[2];
		uint32_t offset;
		uint32_t img_length;
		uint32_t blk_length;
	} hdr;
	uint8_t data[MRPC_MAX_DATA_LEN - sizeof(struct cmd_fwdl_hdr)];
};

struct fw_gas_irq_state {
	uint32_t mrpc_comp_hdr;
	uint32_t mrpc_comp_async_hdr;
};

static void fw_gas_mask_irq(struct switchtec_dev *dev,
			    struct fw_gas_irq_state *save)
{
	struct part_cfg_regs __gas *pcfg =
		&dev->gas_map->part_cfg[dev->partition];
	uint32_t hdr;

	hdr = __gas_read32(dev, &pcfg->mrpc_comp_hdr);
	save->mrpc_comp_hdr = hdr;
	hdr &= ~SWITCHTEC_EVENT_EN_IRQ;
	__gas_write32(dev, hdr, &pcfg->mrpc_comp_hdr);

	hdr = __gas_read32(dev, &pcfg->mrpc_comp_async_hdr);
	save->mrpc_comp_async_hdr = hdr;
	hdr &= ~SWITCHTEC_EVENT_EN_IRQ;
	__gas_write32(dev, hdr, &pcfg->mrpc_comp_async_hdr);
}

static void fw_gas_restore_irq(struct switchtec_dev *dev,
			       const struct fw_gas_irq_state *save)
{
	struct part_cfg_regs __gas *pcfg =
		&dev->gas_map->part_cfg[dev->partition];

	__gas_write32(dev, save->mrpc_comp_hdr, &pcfg->mrpc_comp_hdr);
	__gas_write32(dev, save->mrpc_comp_async_hdr,
		      &pcfg->mrpc_comp_async_hdr);
}

/**
 * @brief Write a firmware file to the switchtec device
 * @param[in] dev		Switchtec device handle
 * @param[in] img_fd		File descriptor for the image file to write
 * @param[in] force		If 1, ignore if another download command is
 *			        already in progress.
 * @param[in] dont_activate	If 1, the new image will not be activated
 * @param[in] progress_callback If not NULL, this function will be called to
 * 	indicate the progress.
 * @return 0 on success, error code on failure
 */
int switchtec_fw_write_fd(struct switchtec_dev *dev, int img_fd,
			  int dont_activate, int force,
			  void (*progress_callback)(int cur, int tot))
{
	enum switchtec_fw_dlstatus status;
	enum mrpc_bg_status bgstatus;
	ssize_t image_size, offset = 0;
	int ret;
	int use_gas = 0;
	struct fw_gas_irq_state irq_save = {};
	struct cmd_fwdl cmd = {};
	uint32_t cmd_id = MRPC_FWDNLD;
	gasptr_t gas_map;

	if (switchtec_boot_phase(dev) != SWITCHTEC_BOOT_PHASE_FW)
		cmd_id = get_fw_tx_id(dev);

	image_size = lseek(img_fd, 0, SEEK_END);
	if (image_size < 0)
		return -errno;
	lseek(img_fd, 0, SEEK_SET);

	switchtec_fw_dlstatus(dev, &status, &bgstatus);

	if (!force && status == SWITCHTEC_DLSTAT_INPROGRESS) {
		errno = EBUSY;
		return -EBUSY;
	}

	if (bgstatus == MRPC_BG_STAT_INPROGRESS) {
		errno = EBUSY;
		return -EBUSY;
	}

	gas_map = switchtec_gas_map(dev, 1, NULL);
	if (gas_map != SWITCHTEC_MAP_FAILED) {
		use_gas = 1;
		fw_gas_mask_irq(dev, &irq_save);
	}

	if (switchtec_boot_phase(dev) == SWITCHTEC_BOOT_PHASE_BL2)
		cmd.hdr.subcmd = MRPC_FW_TX_FLASH;
	else
		cmd.hdr.subcmd = MRPC_FWDNLD_DOWNLOAD;

	cmd.hdr.dont_activate = !!dont_activate;
	cmd.hdr.img_length = htole32(image_size);

	while (offset < image_size) {
		ssize_t blklen = read(img_fd, &cmd.data,
				      sizeof(cmd.data));

		if (blklen == -EAGAIN || blklen == -EWOULDBLOCK)
			continue;

		if (blklen < 0) {
			ret = -errno;
			goto out;
		}

		if (blklen == 0)
			break;

		cmd.hdr.offset = htole32(offset);
		cmd.hdr.blk_length = htole32(blklen);

		if (use_gas) {
			ret = fw_gasop_cmd(dev, cmd_id, &cmd, sizeof(cmd),
					   NULL, 0);
		} else {
			ret = switchtec_cmd(dev, cmd_id, &cmd, sizeof(cmd),
					    NULL, 0);
		}

		if (ret)
			goto out;

		if (use_gas)
			ret = fw_wait_gas(dev, cmd_id, &status);
		else
			ret = switchtec_fw_wait(dev, &status);

		if (ret != 0)
			goto out;

		offset += le32toh(cmd.hdr.blk_length);

		if (progress_callback)
			progress_callback(offset, image_size);
	}

	if (status == SWITCHTEC_DLSTAT_COMPLETES ||
	    status == SWITCHTEC_DLSTAT_SUCCESS_FIRM_ACT ||
	    status == SWITCHTEC_DLSTAT_SUCCESS_DATA_ACT) {
		ret = 0;
		goto out;
	}

	ret = status ? status : SWITCHTEC_DLSTAT_HARDWARE_ERR;

out:
	if (use_gas) {
		fw_gas_restore_irq(dev, &irq_save);
		switchtec_gas_unmap(dev, gas_map);
	}
	return ret;
}

/**
 * @brief Extract generation information from FW version number
 * @param[in] version		Firmware version number
 * @return Generation information contained in the FW version number
 */
enum switchtec_gen switchtec_fw_version_to_gen(unsigned int version)
{
	uint8_t major = (version >> 24) & 0xff;

	switch (major) {
	case 1:
	case 2:	return SWITCHTEC_GEN3;
	case 3:
	case 4:
	case 5: return SWITCHTEC_GEN4;
	case 6:
	case 7:
	case 8: return SWITCHTEC_GEN5;
	case 9:
	case 10:
	case 11: return SWITCHTEC_GEN6;
	default: return SWITCHTEC_GEN_UNKNOWN;
	}
}

/**
 * @brief Write a firmware file to the switchtec device
 * @param[in] dev		Switchtec device handle
 * @param[in] fimg		FILE pointer for the image file to write
 * @param[in] dont_activate	If 1, the new image will not be activated
 * @param[in] force		If 1, ignore if another download command is
 *			        already in progress.
 * @param[in] progress_callback If not NULL, this function will be called to
 * 	indicate the progress.
 * @return 0 on success, error code on failure
 */
int switchtec_fw_write_file(struct switchtec_dev *dev, FILE *fimg,
			    int dont_activate, int force,
			    void (*progress_callback)(int cur, int tot))
{
	enum switchtec_fw_dlstatus status;
	enum mrpc_bg_status bgstatus;
	ssize_t image_size, offset = 0;
	int ret;
	int use_gas = 0;
	struct fw_gas_irq_state irq_save = {};
	struct cmd_fwdl cmd = {};
	uint32_t cmd_id = MRPC_FWDNLD;
	gasptr_t gas_map;

	if (switchtec_boot_phase(dev) != SWITCHTEC_BOOT_PHASE_FW)
		cmd_id = get_fw_tx_id(dev);

	ret = fseek(fimg, 0, SEEK_END);
	if (ret)
		return -errno;
	image_size = ftell(fimg);
	if (image_size < 0)
		return -errno;
	ret = fseek(fimg, 0, SEEK_SET);
	if (ret)
		return -errno;

	switchtec_fw_dlstatus(dev, &status, &bgstatus);

	if (!force && status == SWITCHTEC_DLSTAT_INPROGRESS) {
		errno = EBUSY;
		return -EBUSY;
	}

	if (bgstatus == MRPC_BG_STAT_INPROGRESS) {
		errno = EBUSY;
		return -EBUSY;
	}

	gas_map = switchtec_gas_map(dev, 1, NULL);
	if (gas_map != SWITCHTEC_MAP_FAILED) {
		use_gas = 1;
		fw_gas_mask_irq(dev, &irq_save);
	}

	if (switchtec_boot_phase(dev) == SWITCHTEC_BOOT_PHASE_BL2)
		cmd.hdr.subcmd = MRPC_FW_TX_FLASH;
	else
		cmd.hdr.subcmd = MRPC_FWDNLD_DOWNLOAD;

	cmd.hdr.dont_activate = !!dont_activate;
	cmd.hdr.img_length = htole32(image_size);

	while (offset < image_size) {
		ssize_t blklen = fread(&cmd.data, 1, sizeof(cmd.data), fimg);

		if (blklen == 0) {
			ret = ferror(fimg);
			if (ret)
				goto out;
			break;
		}

		cmd.hdr.offset = htole32(offset);
		cmd.hdr.blk_length = htole32(blklen);

		if (use_gas) {
			ret = fw_gasop_cmd(dev, cmd_id, &cmd, sizeof(cmd),
					   NULL, 0);
		} else {
			ret = switchtec_cmd(dev, cmd_id, &cmd, sizeof(cmd),
					    NULL, 0);
		}

		if (ret)
			goto out;

		if (use_gas)
			ret = fw_wait_gas(dev, cmd_id, &status);
		else
			ret = switchtec_fw_wait(dev, &status);

		if (ret != 0)
			goto out;

		offset += le32toh(cmd.hdr.blk_length);

		if (progress_callback)
			progress_callback(offset, image_size);
	}

	if (status == SWITCHTEC_DLSTAT_COMPLETES ||
	    status == SWITCHTEC_DLSTAT_SUCCESS_FIRM_ACT ||
	    status == SWITCHTEC_DLSTAT_SUCCESS_DATA_ACT) {
		ret = 0;
		goto out;
	}

	ret = status ? status : SWITCHTEC_DLSTAT_HARDWARE_ERR;

out:
	if (use_gas) {
		fw_gas_restore_irq(dev, &irq_save);
		switchtec_gas_unmap(dev, gas_map);
	}
	return ret;
}

/**
 * @brief Print an error string to stdout
 * @param[in] s		String that will be prefixed to the error message
 * @param[in] ret 	The value returned by the firmware function
 *
 * This can be called after Switchtec firmware function returned an error
 * to find out what caused the problem.
 */
void switchtec_fw_perror(const char *s, int ret)
{
	const char *msg;

	if (ret <= 0) {
		perror(s);
		return;
	}

	switch (ret) {
	case SWITCHTEC_DLSTAT_HEADER_INCORRECT:
		msg = "Header incorrect";  break;
	case SWITCHTEC_DLSTAT_OFFSET_INCORRECT:
		msg = "Offset incorrect";  break;
	case SWITCHTEC_DLSTAT_CRC_INCORRECT:
		msg = "CRC incorrect";  break;
	case SWITCHTEC_DLSTAT_LENGTH_INCORRECT:
		msg = "Length incorrect";  break;
	case SWITCHTEC_DLSTAT_HARDWARE_ERR:
		msg = "Hardware Error";  break;
	case SWITCHTEC_DLSTAT_PACKAGE_TOO_SMALL:
		msg = "Package length less than 32 bytes";  break;
	case SWITCHTEC_DLSTAT_SIG_MEM_ALLOC:
		msg = "Signature memory allocation failed";  break;
	case SWITCHTEC_DLSTAT_SEEPROM:
		msg = "SEEPROM download failed";  break;
	case SWITCHTEC_DLSTAT_READONLY_PARTITION:
		msg = "Programming a read-only partition";  break;
	case SWITCHTEC_DLSTAT_DOWNLOAD_TIMEOUT:
		msg = "Download Timeout";  break;
	case SWITCHTEC_DLSTAT_SEEPROM_TWI_NOT_ENABLED:
		msg = "SEEPROM or related TWI bus isn't enabled";  break;
	case SWITCHTEC_DLSTAT_PROGRAM_RUNNING:
		msg = "Programming a running partition";  break;
	case SWITCHTEC_DLSTAT_NOT_ALLOWED:
		msg = "Programming not allowed over this interface";  break;
	case SWITCHTEC_DLSTAT_XML_MISMATCH_ACT:
		msg = "Activation failed due to XML version mismatch";  break;
	case SWITCHTEC_DLSTAT_UNKNOWN_ACT:
		msg = "Activation failed due to unknown error";  break;
	case SWITCHTEC_DLSTAT_ERROR_OFFSET:
		msg = "Data offset error during programming";  break;
	case SWITCHTEC_DLSTAT_ERROR_PROGRAM:
		msg = "Failed to program to flash";  break;

	case SWITCHTEC_DLSTAT_NO_FILE:
		msg = "No Image Transferred"; break;
	default:
		if (errno & SWITCHTEC_ERRNO_MRPC_FLAG_BIT) {
			switchtec_perror(s);
			return;
		}
		fprintf(stderr, "%s: Unknown Error (0x%x)\n", s, ret);
		return;
	}

	fprintf(stderr, "%s: %s\n", s, msg);
}

static enum switchtec_fw_type
switchtec_fw_id_to_type_gen3(const struct switchtec_fw_image_info *info)
{
	switch ((unsigned long)info->part_id) {
	case SWITCHTEC_FW_PART_ID_G3_BOOT: return SWITCHTEC_FW_TYPE_BOOT;
	case SWITCHTEC_FW_PART_ID_G3_MAP0: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G3_MAP1: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G3_IMG0: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G3_IMG1: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G3_DAT0: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G3_DAT1: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G3_NVLOG: return SWITCHTEC_FW_TYPE_NVLOG;
	case SWITCHTEC_FW_PART_ID_G3_SEEPROM: return SWITCHTEC_FW_TYPE_SEEPROM;

	//Legacy
	case 0xa8000000: return SWITCHTEC_FW_TYPE_BOOT;
	case 0xa8020000: return SWITCHTEC_FW_TYPE_MAP;
	case 0xa8060000: return SWITCHTEC_FW_TYPE_IMG;
	case 0xa8210000: return SWITCHTEC_FW_TYPE_CFG;

	default: return SWITCHTEC_FW_TYPE_UNKNOWN;
	}
}

static enum switchtec_fw_type
switchtec_fw_id_to_type_gen4(const struct switchtec_fw_image_info *info)
{
	switch (info->part_id) {
	case SWITCHTEC_FW_PART_ID_G4_MAP0: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G4_MAP1: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G4_KEY0: return SWITCHTEC_FW_TYPE_KEY;
	case SWITCHTEC_FW_PART_ID_G4_KEY1: return SWITCHTEC_FW_TYPE_KEY;
	case SWITCHTEC_FW_PART_ID_G4_BL20: return SWITCHTEC_FW_TYPE_BL2;
	case SWITCHTEC_FW_PART_ID_G4_BL21: return SWITCHTEC_FW_TYPE_BL2;
	case SWITCHTEC_FW_PART_ID_G4_CFG0: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G4_CFG1: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G4_IMG0: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G4_IMG1: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G4_NVLOG: return SWITCHTEC_FW_TYPE_NVLOG;
	case SWITCHTEC_FW_PART_ID_G4_SEEPROM: return SWITCHTEC_FW_TYPE_SEEPROM;
	default: return SWITCHTEC_FW_TYPE_UNKNOWN;
	}
}

static enum switchtec_fw_type
switchtec_fw_id_to_type_gen5(const struct switchtec_fw_image_info *info)
{
	switch (info->part_id) {
	case SWITCHTEC_FW_PART_ID_G5_MAP0: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G5_MAP1: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G5_KEY0: return SWITCHTEC_FW_TYPE_KEY;
	case SWITCHTEC_FW_PART_ID_G5_KEY1: return SWITCHTEC_FW_TYPE_KEY;
	case SWITCHTEC_FW_PART_ID_G5_RIOT0: return SWITCHTEC_FW_TYPE_RIOT;
	case SWITCHTEC_FW_PART_ID_G5_RIOT1: return SWITCHTEC_FW_TYPE_RIOT;
	case SWITCHTEC_FW_PART_ID_G5_BL20: return SWITCHTEC_FW_TYPE_BL2;
	case SWITCHTEC_FW_PART_ID_G5_BL21: return SWITCHTEC_FW_TYPE_BL2;
	case SWITCHTEC_FW_PART_ID_G5_CFG0: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G5_CFG1: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G5_IMG0: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G5_IMG1: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G5_NVLOG: return SWITCHTEC_FW_TYPE_NVLOG;
	case SWITCHTEC_FW_PART_ID_G5_SEEPROM: return SWITCHTEC_FW_TYPE_SEEPROM;
	default: return SWITCHTEC_FW_TYPE_UNKNOWN;
	}
}

static enum switchtec_fw_type
switchtec_fw_id_to_type_gen6(const struct switchtec_fw_image_info *info)
{
	switch (info->part_id) {
	case SWITCHTEC_FW_PART_ID_G6_MAP0: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G6_MAP1: return SWITCHTEC_FW_TYPE_MAP;
	case SWITCHTEC_FW_PART_ID_G6_KEY0: return SWITCHTEC_FW_TYPE_KEY;
	case SWITCHTEC_FW_PART_ID_G6_KEY1: return SWITCHTEC_FW_TYPE_KEY;
	case SWITCHTEC_FW_PART_ID_G6_BL20: return SWITCHTEC_FW_TYPE_BL2;
	case SWITCHTEC_FW_PART_ID_G6_BL21: return SWITCHTEC_FW_TYPE_BL2;
	case SWITCHTEC_FW_PART_ID_G6_CFG0: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G6_CFG1: return SWITCHTEC_FW_TYPE_CFG;
	case SWITCHTEC_FW_PART_ID_G6_IMG0: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G6_IMG1: return SWITCHTEC_FW_TYPE_IMG;
	case SWITCHTEC_FW_PART_ID_G6_NVLOG: return SWITCHTEC_FW_TYPE_NVLOG;
	case SWITCHTEC_FW_PART_ID_G6_CERT0: return SWITCHTEC_FW_TYPE_CERT;
	case SWITCHTEC_FW_PART_ID_G6_CERT1: return SWITCHTEC_FW_TYPE_CERT;
	case SWITCHTEC_FW_PART_ID_G6_DBG0: return SWITCHTEC_FW_TYPE_DBG;
	case SWITCHTEC_FW_PART_ID_G6_DBG1: return SWITCHTEC_FW_TYPE_DBG;
	case SWITCHTEC_FW_PART_ID_G6_SEEPROM: return SWITCHTEC_FW_TYPE_SEEPROM;
	default: return SWITCHTEC_FW_TYPE_UNKNOWN;
	}
}

static enum switchtec_fw_type
switchtec_fw_id_to_type(const struct switchtec_fw_image_info *info)
{
	switch (info->gen) {
	case SWITCHTEC_GEN3: return switchtec_fw_id_to_type_gen3(info);
	case SWITCHTEC_GEN4: return switchtec_fw_id_to_type_gen4(info);
	case SWITCHTEC_GEN5: return switchtec_fw_id_to_type_gen5(info);
	case SWITCHTEC_GEN6: return switchtec_fw_id_to_type_gen6(info);
	default: return SWITCHTEC_FW_TYPE_UNKNOWN;
	}
}

static int switchtec_fw_file_info_gen3(int fd,
				       struct switchtec_fw_image_info *info)
{
	struct switchtec_fw_image_header_gen3 hdr = {};
	int ret;

	ret = read(fd, &hdr, sizeof(hdr));
	lseek(fd, 0, SEEK_SET);

	if (ret != sizeof(hdr))
		goto invalid_file;

	if (strcmp(hdr.magic, "PMC") != 0)
		goto invalid_file;

	if (info == NULL)
		return 0;

	info->gen = SWITCHTEC_GEN3;
	info->part_id = hdr.type;
	info->image_crc = le32toh(hdr.image_crc);
	version_to_string(hdr.version, info->version, sizeof(info->version));
	info->image_len = le32toh(hdr.image_len);

	info->type = switchtec_fw_id_to_type(info);

	info->secure_version = 0;
	info->signed_image = 0;

	return 0;

invalid_file:
	errno = ENOEXEC;
	return -errno;
}

static enum switchtec_fw_image_part_id_gen4 hdr_type2_id_gen4(uint32_t type)
{
	switch (type) {
	case SWITCHTEC_FW_IMG_TYPE_MAP_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_MAP0;

	case SWITCHTEC_FW_IMG_TYPE_KEYMAN_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_KEY0;

	case SWITCHTEC_FW_IMG_TYPE_BL2_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_BL20;

	case SWITCHTEC_FW_IMG_TYPE_CFG_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_CFG0;

	case SWITCHTEC_FW_IMG_TYPE_IMG_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_IMG0;

	case SWITCHTEC_FW_IMG_TYPE_NVLOG_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_NVLOG;

	case SWITCHTEC_FW_IMG_TYPE_SEEPROM_GEN4:
		return SWITCHTEC_FW_PART_ID_G4_SEEPROM;

	default:
		return -1;
	}
}

static enum switchtec_fw_image_part_id_gen5 hdr_type2_id_gen5(uint32_t type)
{
	switch (type) {
	case SWITCHTEC_FW_IMG_TYPE_MAP_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_MAP0;

	case SWITCHTEC_FW_IMG_TYPE_KEYMAN_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_KEY0;

	case SWITCHTEC_FW_IMG_TYPE_RIOT_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_RIOT0;

	case SWITCHTEC_FW_IMG_TYPE_BL2_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_BL20;

	case SWITCHTEC_FW_IMG_TYPE_CFG_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_CFG0;

	case SWITCHTEC_FW_IMG_TYPE_IMG_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_IMG0;

	case SWITCHTEC_FW_IMG_TYPE_NVLOG_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_NVLOG;

	case SWITCHTEC_FW_IMG_TYPE_SEEPROM_GEN5:
		return SWITCHTEC_FW_PART_ID_G5_SEEPROM;

	default:
		return -1;
	}
}

static enum switchtec_fw_image_part_id_gen6 hdr_type2_id_gen6(uint32_t type)
{
	switch (type) {
	case SWITCHTEC_FW_IMG_TYPE_MAP_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_MAP0;

	case SWITCHTEC_FW_IMG_TYPE_KEYMAN_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_KEY0;

	case SWITCHTEC_FW_IMG_TYPE_BL2_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_BL20;

	case SWITCHTEC_FW_IMG_TYPE_CFG_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_CFG0;

	case SWITCHTEC_FW_IMG_TYPE_IMG_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_IMG0;

	case SWITCHTEC_FW_IMG_TYPE_NVLOG_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_NVLOG;

	case SWITCHTEC_FW_IMG_TYPE_CERT_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_CERT0;

	case SWITCHTEC_FW_IMG_TYPE_DBG_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_DBG0;

	case SWITCHTEC_FW_IMG_TYPE_SEEPROM_GEN6:
		return SWITCHTEC_FW_PART_ID_G6_SEEPROM;

	default:
		return -1;
	}
}

static int switchtec_fw_file_info_gen456(int fd,
					struct switchtec_fw_image_info *info)
{
	int ret;
	struct switchtec_fw_metadata_gen4 hdr = {};
	uint8_t exp_zero[4] = {};
	uint32_t version;
	int part_id;

	ret = read(fd, &hdr, sizeof(hdr));
	lseek(fd, 0, SEEK_SET);

	if (ret != sizeof(hdr))
		goto invalid_file;

	if (strncmp(hdr.magic, "MSCC", sizeof(hdr.magic)))
		goto invalid_file;

	if (strncmp(hdr.sub_magic, "_MD ", sizeof(hdr.sub_magic)))
		goto invalid_file;

	if (!info)
		return 0;

	version = le32toh(hdr.version);
	if (switchtec_fw_version_to_gen(version) == SWITCHTEC_GEN6)
		part_id = hdr_type2_id_gen6(le32toh(hdr.type));
	else if (hdr.fw_id)
		part_id = hdr_type2_id_gen5(le32toh(hdr.type));
	else
		part_id = hdr_type2_id_gen4(le32toh(hdr.type));

	if (part_id < 0)
		goto invalid_file;

	info->part_id = part_id;

	info->image_crc = le32toh(hdr.image_crc);
	version = le32toh(hdr.version);
	version_to_string(version, info->version, sizeof(info->version));
	info->image_len = le32toh(hdr.image_len);
	info->gen = switchtec_fw_version_to_gen(version);

	info->type = switchtec_fw_id_to_type(info);

	info->secure_version = le32toh(hdr.secure_version);
	info->signed_image = !!memcmp(hdr.public_key_exponent, exp_zero, 4);

	return 0;

invalid_file:
	errno = ENOEXEC;
	return -errno;
}

/**
 * @brief Retrieve information about a firmware image file
 * @param[in]  fd	File descriptor for the image file to inspect
 * @param[out] info	Structure populated with information about the file
 * @return 0 on success, error code on failure
 */
int switchtec_fw_file_info(int fd, struct switchtec_fw_image_info *info)
{
	char magic[4];
	int ret;

	if (info)
		memset(info, 0, sizeof(*info));

	ret = read(fd, &magic, sizeof(magic));
	lseek(fd, 0, SEEK_SET);

	if (ret != sizeof(magic)) {
		errno = ENOEXEC;
		return -1;
	}

	if (!strncmp(magic, "PMC", sizeof(magic))) {
		return switchtec_fw_file_info_gen3(fd, info);
	} else if (!strncmp(magic, "MSCC", sizeof(magic))) {
		return switchtec_fw_file_info_gen456(fd, info);
	} else if (!strncmp(magic, "DCBI", sizeof(magic))) {
		return 1;
	} else {
		errno = ENOEXEC;
		return -1;
	}

	return 0;
}

/**
 * @brief Check if the secure version of an image file is newer
 * 	  than that of the image on device.
 * @param[in]  dev	Switchtec device handle
 * @param[in]  img_fd	Image file descriptor
 * @return 1 if image file secure version > device secure version
 * 	   0 if image file secure version <= device secure version, or error
 */
int switchtec_fw_file_secure_version_newer(struct switchtec_dev *dev,
					   int img_fd)
{
	int ret;
	struct switchtec_fw_image_info info;
	struct switchtec_sn_ver_info sn_info = {};

	if (switchtec_is_gen3(dev))
		return 0;

	ret = switchtec_fw_file_info(img_fd, &info);
	if (ret)
		return 0;

	if (!info.signed_image)
		return 0;

	ret = switchtec_sn_ver_get(dev, &sn_info);
	if (ret) {
		sn_info.ver_bl2 = 0xffffffff;
		sn_info.ver_main = 0xffffffff;
		sn_info.ver_km = 0xffffffff;
	}

	switch (info.type) {
	case SWITCHTEC_FW_TYPE_BL2:
		if (info.secure_version > sn_info.ver_bl2)
			return 1;

		break;
	case SWITCHTEC_FW_TYPE_IMG:
		if (info.secure_version > sn_info.ver_main)
			return 1;

		break;
	case SWITCHTEC_FW_TYPE_KEY:
		if (info.secure_version > sn_info.ver_km)
			return 1;

		break;
	default:
		break;
	}

	return 0;
}

/**
 * @brief Return a string describing the type of a firmware image
 * @param[out] info Information structure to return the type string for
 * @return Type string
 */
const char *switchtec_fw_image_type(const struct switchtec_fw_image_info *info)
{
	switch (info->type) {
	case SWITCHTEC_FW_TYPE_BOOT:	return "BOOT";
	case SWITCHTEC_FW_TYPE_MAP:	return "MAP";
	case SWITCHTEC_FW_TYPE_IMG:	return "IMG";
	case SWITCHTEC_FW_TYPE_CFG:	return "CFG";
	case SWITCHTEC_FW_TYPE_KEY:	return "KEY";
	case SWITCHTEC_FW_TYPE_RIOT:	return "RIOT";
	case SWITCHTEC_FW_TYPE_BL2:	return "BL2";
	case SWITCHTEC_FW_TYPE_NVLOG:	return "NVLOG";
	case SWITCHTEC_FW_TYPE_SEEPROM:	return "SEEPROM";
	case SWITCHTEC_FW_TYPE_CERT:	return "CERT";
	case SWITCHTEC_FW_TYPE_DBG:	return "DBG";
	default:			return "UNKNOWN";
	}
}

static int switchtec_fw_map_get_active(struct switchtec_dev *dev,
				       struct switchtec_fw_image_info *info)
{
	uint32_t map0_update_index;
	uint32_t map1_update_index;
	int ret;

	ret = switchtec_fw_read(dev, SWITCHTEC_FLASH_MAP0_PART_START,
				sizeof(uint32_t), &map0_update_index);
	if (ret < 0)
		return ret;

	ret = switchtec_fw_read(dev, SWITCHTEC_FLASH_MAP1_PART_START,
				sizeof(uint32_t), &map1_update_index);
	if (ret < 0)
		return ret;

	info->active = 0;
	if (map0_update_index > map1_update_index) {
		if (info->part_addr == SWITCHTEC_FLASH_MAP0_PART_START)
			info->active = 1;
	} else {
		if (info->part_addr == SWITCHTEC_FLASH_MAP1_PART_START)
			info->active = 1;
	}

	return 0;
}

static int switchtec_fw_info_metadata_gen3(struct switchtec_dev *dev,
					   struct switchtec_fw_image_info *inf)
{
	struct switchtec_fw_footer_gen3 *metadata;
	unsigned long addr;
	int ret = 0;

	if (inf->part_id == SWITCHTEC_FW_PART_ID_G3_NVLOG)
		return 1;

	metadata = malloc(sizeof(*metadata));
	if (!metadata)
		return -1;

	addr = inf->part_addr + inf->part_len - sizeof(*metadata);

	ret = switchtec_fw_read(dev, addr, sizeof(*metadata), metadata);
	if (ret < 0)
		goto err_out;

	if (strncmp(metadata->magic, "PMC", sizeof(metadata->magic)))
		goto err_out;

	version_to_string(metadata->version, inf->version,
			  sizeof(inf->version));
	inf->part_body_offset = 0;
	inf->image_crc = metadata->image_crc;
	inf->image_len = metadata->image_len;
	inf->metadata = metadata;

	return 0;

err_out:
	free(metadata);
	return 1;
}

static int switchtec_fw_part_info_gen3(struct switchtec_dev *dev,
				       struct switchtec_fw_image_info *inf)
{
	int ret = 0;

	inf->read_only = switchtec_fw_is_boot_ro(dev);

	switch (inf->part_id) {
		case SWITCHTEC_FW_PART_ID_G3_BOOT:
			inf->part_addr = SWITCHTEC_FLASH_BOOT_PART_START;
			inf->part_len = SWITCHTEC_FLASH_PART_LEN;
			inf->active = true;
			break;
		case SWITCHTEC_FW_PART_ID_G3_MAP0:
			inf->part_addr = SWITCHTEC_FLASH_MAP0_PART_START;
			inf->part_len = SWITCHTEC_FLASH_PART_LEN;
			ret = switchtec_fw_map_get_active(dev, inf);
			break;
		case SWITCHTEC_FW_PART_ID_G3_MAP1:
			inf->part_addr = SWITCHTEC_FLASH_MAP1_PART_START;
			inf->part_len = SWITCHTEC_FLASH_PART_LEN;
			ret = switchtec_fw_map_get_active(dev, inf);
			break;
		default:
			ret = switchtec_flash_part(dev, inf, inf->part_id);
			inf->read_only = false;
	}

	if (ret)
		return ret;

	inf->valid = true;

	if (inf->part_id == SWITCHTEC_FW_PART_ID_G3_NVLOG)
		return 1;

	return switchtec_fw_info_metadata_gen3(dev, inf);
}

static int switchtec_fw_info_metadata_gen4(struct switchtec_dev *dev,
					   struct switchtec_fw_image_info *inf)
{
	struct switchtec_fw_metadata_gen4 *metadata;
	struct {
		uint8_t subcmd;
		uint8_t part_id;
	} subcmd = {
		.subcmd = MRPC_PART_INFO_GET_METADATA,
		.part_id = inf->part_id,
	};
	int ret;

	if (inf->part_id == SWITCHTEC_FW_PART_ID_G4_NVLOG)
		return 1;
	if (inf->part_id == SWITCHTEC_FW_PART_ID_G4_SEEPROM)
		subcmd.subcmd = MRPC_PART_INFO_GET_SEEPROM;

	metadata = malloc(sizeof(*metadata));
	if (!metadata)
		return -1;

	ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd, sizeof(subcmd),
			    metadata, sizeof(*metadata));
	if (ret)
		goto err_out;

	if (strncmp(metadata->magic, "MSCC", sizeof(metadata->magic)))
		goto err_out;

	if (strncmp(metadata->sub_magic, "_MD ", sizeof(metadata->sub_magic)))
		goto err_out;

	version_to_string(le32toh(metadata->version), inf->version,
			  sizeof(inf->version));
	inf->part_body_offset = le32toh(metadata->header_len);
	inf->image_crc = le32toh(metadata->image_crc);
	inf->image_len = le32toh(metadata->image_len);
	inf->metadata = metadata;

	return 0;

err_out:
	free(metadata);
	return -1;
}

static int switchtec_fw_info_metadata_gen5(struct switchtec_dev *dev,
					   struct switchtec_fw_image_info *inf)
{
	struct switchtec_fw_metadata_gen5 *metadata;
	struct {
		uint8_t subcmd;
		uint8_t part_id;
	} subcmd = {
		.subcmd = MRPC_PART_INFO_GET_METADATA_GEN5,
		.part_id = inf->part_id,
	};
	int ret;

	if (inf->part_id == SWITCHTEC_FW_PART_ID_G5_NVLOG)
		return 1;
	if (inf->part_id == SWITCHTEC_FW_PART_ID_G5_SEEPROM)
		subcmd.subcmd = MRPC_PART_INFO_GET_SEEPROM;

	metadata = malloc(sizeof(*metadata));
	if (!metadata)
		return -1;

	ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd, sizeof(subcmd),
			    metadata, sizeof(*metadata));
	if (ret)
		goto err_out;

	if (strncmp(metadata->magic, "MSCC", sizeof(metadata->magic)))
		goto err_out;

	if (strncmp(metadata->sub_magic, "_MD ", sizeof(metadata->sub_magic)))
		goto err_out;

	version_to_string(le32toh(metadata->version), inf->version,
			  sizeof(inf->version));
	inf->part_body_offset = le32toh(metadata->header_len);
	inf->image_crc = le32toh(metadata->image_crc);
	inf->image_len = le32toh(metadata->image_len);
	inf->metadata = metadata;

	return 0;

err_out:
	free(metadata);
	return -1;
}

static int switchtec_fw_info_metadata_gen6(struct switchtec_dev *dev,
					   struct switchtec_fw_image_info *inf)
{
	struct switchtec_fw_metadata_gen6 *metadata;
	struct {
		uint8_t subcmd;
		uint8_t part_id;
	} subcmd = {
		.subcmd = MRPC_PART_INFO_GET_METADATA_GEN6,
		.part_id = inf->part_id,
	};
	int ret;

	if (inf->part_id == SWITCHTEC_FW_PART_ID_G6_NVLOG)
		return 1;
	if (inf->part_id == SWITCHTEC_FW_PART_ID_G6_SEEPROM)
		subcmd.subcmd = MRPC_PART_INFO_GET_SEEPROM_GEN6;

	metadata = malloc(sizeof(*metadata));
	if (!metadata)
		return -1;

	ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd, sizeof(subcmd),
			    metadata, sizeof(*metadata));
	if (ret)
		goto err_out;

	version_to_string(le32toh(metadata->version), inf->version,
			  sizeof(inf->version));
	inf->part_body_offset = le32toh(metadata->header_len);
	inf->image_crc = le32toh(metadata->image_crc);
	inf->image_len = le32toh(metadata->image_len);
	inf->metadata = metadata;

	return 0;

err_out:
	free(metadata);
	return -1;
}

struct switchtec_flash_info_gen4 {
	uint32_t firmware_version;
	uint32_t flash_size;
	uint16_t device_id;
	uint8_t ecc_enable;
	uint8_t rsvd1;
	uint8_t running_bl2_flag;
	uint8_t running_cfg_flag;
	uint8_t running_img_flag;
	uint8_t running_key_flag;
	uint32_t rsvd2[12];
	struct switchtec_flash_part_info_gen4  {
		uint32_t image_crc;
		uint32_t image_len;
		uint16_t image_version;
		uint8_t valid;
		uint8_t active;
		uint32_t part_start;
		uint32_t part_end;
		uint32_t part_offset;
		uint32_t part_size_dw;
		uint8_t read_only;
		uint8_t is_using;
		uint8_t rsvd[2];
	} map0, map1, keyman0, keyman1, bl20, bl21, cfg0, cfg1,
	  img0, img1, nvlog, vendor[8];
};

struct switchtec_flash_info_gen5 {
	uint32_t firmware_version;
	uint32_t flash_size;
	uint16_t device_id;
	uint8_t ecc_enable;
	uint8_t rsvd1;
	uint8_t running_riot_flag;
	uint8_t running_bl2_flag;
	uint8_t running_cfg_flag;
	uint8_t running_img_flag;
	uint8_t running_key_flag;
	uint8_t rsvd2[3];
	uint8_t key_redundant_flag;
	uint8_t riot_redundant_flag;
	uint8_t bl2_redundant_flag;
	uint8_t cfg_redundant_flag;
	uint8_t img_redundant_flag;
	uint8_t rsvd3[3];
	uint32_t rsvd4[9];
	struct switchtec_flash_part_info_gen4 map0, map1, keyman0, keyman1,
					      riot0, riot1, bl20, bl21,
					      cfg0, cfg1, img0, img1, nvlog,
					      vendor[8];
};

struct switchtec_flash_info_gen6 {
	uint32_t firmware_version;
	uint32_t flash_size;
	uint16_t device_id;
	uint8_t ecc_enable;
	uint8_t rsvd1;
	uint8_t running_bl2_flag;
	uint8_t running_cfg_flag;
	uint8_t running_img_flag;
	uint8_t running_key_flag;
	uint8_t rsvd2[4];
	uint8_t key_redundant_flag;
	uint8_t bl2_redundant_flag;
	uint8_t cfg_redundant_flag;
	uint8_t img_redundant_flag;
	uint8_t rsvd3[2];
	uint32_t rsvd4[9];
	struct switchtec_flash_part_info_gen4 map0, map1, keyman0, keyman1, bl20,
						bl21, cfg0, cfg1, img0, img1,
						nvlog, cert0, cert1, dbg0, dbg1, vendor[8];
};

static int switchtec_fw_part_info_gen4(struct switchtec_dev *dev,
				       struct switchtec_fw_image_info *inf,
				       struct switchtec_flash_info_gen4 *all)
{
	struct switchtec_flash_part_info_gen4 *part_info;
	int ret;

	switch (inf->part_id) {
	case SWITCHTEC_FW_PART_ID_G4_MAP0:
		part_info = &all->map0;
		break;
	case SWITCHTEC_FW_PART_ID_G4_MAP1:
		part_info = &all->map1;
		break;
	case SWITCHTEC_FW_PART_ID_G4_KEY0:
		part_info = &all->keyman0;
		break;
	case SWITCHTEC_FW_PART_ID_G4_KEY1:
		part_info = &all->keyman1;
		break;
	case SWITCHTEC_FW_PART_ID_G4_BL20:
		part_info = &all->bl20;
		break;
	case SWITCHTEC_FW_PART_ID_G4_BL21:
		part_info = &all->bl21;
		break;
	case SWITCHTEC_FW_PART_ID_G4_IMG0:
		part_info = &all->img0;
		break;
	case SWITCHTEC_FW_PART_ID_G4_IMG1:
		part_info = &all->img1;
		break;
	case SWITCHTEC_FW_PART_ID_G4_CFG0:
		part_info = &all->cfg0;
		break;
	case SWITCHTEC_FW_PART_ID_G4_CFG1:
		part_info = &all->cfg1;
		break;
	case SWITCHTEC_FW_PART_ID_G4_NVLOG:
		part_info = &all->nvlog;
		break;
	case SWITCHTEC_FW_PART_ID_G4_SEEPROM:
		if (switchtec_gen(dev) < SWITCHTEC_GEN5)
			return 0;

		inf->active = true;
		/* length is not applicable for SEEPROM image */
		inf->part_len = 0xffffffff;

		ret = switchtec_fw_info_metadata_gen4(dev, inf);
		if (!ret) {
			inf->running = true;
			inf->valid = true;
		}

		return 0;
	default:
		errno = EINVAL;
		return -1;
	}

	inf->part_addr = le32toh(part_info->part_start);
	inf->part_len = le32toh(part_info->part_size_dw) * 4;
	inf->active = part_info->active;
	inf->running = part_info->is_using;
	inf->read_only = part_info->read_only;
	inf->valid = part_info->valid;
	if (!inf->valid)
		return 0;

	return switchtec_fw_info_metadata_gen4(dev, inf);
}

static int switchtec_fw_part_info_gen5(struct switchtec_dev *dev,
				       struct switchtec_fw_image_info *inf,
				       struct switchtec_flash_info_gen5 *all)
{
	struct switchtec_flash_part_info_gen4 *part_info;
	int ret;

	switch (inf->part_id) {
	case SWITCHTEC_FW_PART_ID_G5_MAP0:
		part_info = &all->map0;
		break;
	case SWITCHTEC_FW_PART_ID_G5_MAP1:
		part_info = &all->map1;
		break;
	case SWITCHTEC_FW_PART_ID_G5_RIOT0:
		inf->redundant = all->riot_redundant_flag;
		part_info = &all->riot0;
		break;
	case SWITCHTEC_FW_PART_ID_G5_RIOT1:
		inf->redundant = all->riot_redundant_flag;
		part_info = &all->riot1;
		break;
	case SWITCHTEC_FW_PART_ID_G5_KEY0:
		inf->redundant = all->key_redundant_flag;
		part_info = &all->keyman0;
		break;
	case SWITCHTEC_FW_PART_ID_G5_KEY1:
		inf->redundant = all->key_redundant_flag;
		part_info = &all->keyman1;
		break;
	case SWITCHTEC_FW_PART_ID_G5_BL20:
		inf->redundant = all->bl2_redundant_flag;
		part_info = &all->bl20;
		break;
	case SWITCHTEC_FW_PART_ID_G5_BL21:
		inf->redundant = all->bl2_redundant_flag;
		part_info = &all->bl21;
		break;
	case SWITCHTEC_FW_PART_ID_G5_IMG0:
		inf->redundant = all->img_redundant_flag;
		part_info = &all->img0;
		break;
	case SWITCHTEC_FW_PART_ID_G5_IMG1:
		inf->redundant = all->img_redundant_flag;
		part_info = &all->img1;
		break;
	case SWITCHTEC_FW_PART_ID_G5_CFG0:
		inf->redundant = all->cfg_redundant_flag;
		part_info = &all->cfg0;
		break;
	case SWITCHTEC_FW_PART_ID_G5_CFG1:
		inf->redundant = all->cfg_redundant_flag;
		part_info = &all->cfg1;
		break;
	case SWITCHTEC_FW_PART_ID_G5_NVLOG:
		part_info = &all->nvlog;
		break;
	case SWITCHTEC_FW_PART_ID_G5_SEEPROM:
		inf->active = true;
		/* length is not applicable for SEEPROM image */
		inf->part_len = 0xffffffff;

		ret = switchtec_fw_info_metadata_gen5(dev, inf);
		if (!ret) {
			inf->running = true;
			inf->valid = true;
		}

		return 0;
	default:
		errno = EINVAL;
		return -1;
	}

	inf->part_addr = le32toh(part_info->part_start);
	inf->part_len = le32toh(part_info->part_size_dw) * 4;
	inf->active = part_info->active;
	inf->running = part_info->is_using;
	inf->read_only = part_info->read_only;
	inf->valid = part_info->valid;
	if (!inf->valid)
		return 0;

	return switchtec_fw_info_metadata_gen5(dev, inf);
}

static int switchtec_fw_part_info_gen6(struct switchtec_dev *dev,
				       struct switchtec_fw_image_info *inf,
				       struct switchtec_flash_info_gen6 *all)
{
	struct switchtec_flash_part_info_gen4 *part_info;
	int ret;

	switch (inf->part_id) {
	case SWITCHTEC_FW_PART_ID_G6_MAP0:
		part_info = &all->map0;
		break;
	case SWITCHTEC_FW_PART_ID_G6_MAP1:
		part_info = &all->map1;
		break;
	case SWITCHTEC_FW_PART_ID_G6_KEY0:
		inf->redundant = all->key_redundant_flag;
		part_info = &all->keyman0;
		break;
	case SWITCHTEC_FW_PART_ID_G6_KEY1:
		inf->redundant = all->key_redundant_flag;
		part_info = &all->keyman1;
		break;
	case SWITCHTEC_FW_PART_ID_G6_BL20:
		inf->redundant = all->bl2_redundant_flag;
		part_info = &all->bl20;
		break;
	case SWITCHTEC_FW_PART_ID_G6_BL21:
		inf->redundant = all->bl2_redundant_flag;
		part_info = &all->bl21;
		break;
	case SWITCHTEC_FW_PART_ID_G6_IMG0:
		inf->redundant = all->img_redundant_flag;
		part_info = &all->img0;
		break;
	case SWITCHTEC_FW_PART_ID_G6_IMG1:
		inf->redundant = all->img_redundant_flag;
		part_info = &all->img1;
		break;
	case SWITCHTEC_FW_PART_ID_G6_CFG0:
		inf->redundant = all->cfg_redundant_flag;
		part_info = &all->cfg0;
		break;
	case SWITCHTEC_FW_PART_ID_G6_CFG1:
		inf->redundant = all->cfg_redundant_flag;
		part_info = &all->cfg1;
		break;
	case SWITCHTEC_FW_PART_ID_G6_NVLOG:
		part_info = &all->nvlog;
		break;
	case SWITCHTEC_FW_PART_ID_G6_CERT0:
		part_info = &all->cert0;
		break;
	case SWITCHTEC_FW_PART_ID_G6_CERT1:
		part_info = &all->cert1;
		break;
	case SWITCHTEC_FW_PART_ID_G6_DBG0:
		part_info = &all->dbg0;
		break;
	case SWITCHTEC_FW_PART_ID_G6_DBG1:
		part_info = &all->dbg1;
		break;
	case SWITCHTEC_FW_PART_ID_G6_SEEPROM:
		inf->active = true;
		/* length is not applicable for SEEPROM image */
		inf->part_len = 0xffffffff;

		ret = switchtec_fw_info_metadata_gen6(dev, inf);
		if (!ret) {
			inf->running = true;
			inf->valid = true;
		}

		return 0;
	default:
		errno = EINVAL;
		return -1;
	}

	inf->part_addr = le32toh(part_info->part_start);
	inf->part_len = le32toh(part_info->part_size_dw) * 4;
	inf->active = part_info->active;
	inf->running = part_info->is_using;
	inf->read_only = part_info->read_only;
	inf->valid = part_info->valid;
	if (!inf->valid)
		return 0;

	return switchtec_fw_info_metadata_gen6(dev, inf);
}

/**
 * @brief Return firmware information structures for a number of firmware
 *	partitions.
 * @param[in]  dev	Switchtec device handle
 * @param[in]  nr_info 	Number of partitions to retrieve the info for
 * @param[out] info	Pointer to a list of info structs of at least
 *	\p nr_info entries
 * @return number of part info on success, negative on failure
 */
static int switchtec_fw_part_info(struct switchtec_dev *dev, int nr_info,
				  struct switchtec_fw_image_info *info)
{
	int ret;
	int i;
	uint8_t subcmd = MRPC_PART_INFO_GET_ALL_INFO;
	struct switchtec_flash_info_gen4 all_info_gen4;
	struct switchtec_flash_info_gen5 all_info_gen5;
	struct switchtec_flash_info_gen6 all_info_gen6;

	if (info == NULL || nr_info == 0)
		return -EINVAL;

	if (dev->gen == SWITCHTEC_GEN4) {
		ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd,
				    sizeof(subcmd), &all_info_gen4,
				    sizeof(all_info_gen4));
		if (ret)
			return ret;
		all_info_gen4.firmware_version =
			le32toh(all_info_gen4.firmware_version);
		all_info_gen4.flash_size = le32toh(all_info_gen4.flash_size);
		all_info_gen4.device_id = le16toh(all_info_gen4.device_id);
	} else if (dev->gen == SWITCHTEC_GEN5) {
		subcmd = MRPC_PART_INFO_GET_ALL_INFO_GEN5;
		ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd,
				    sizeof(subcmd), &all_info_gen5,
				    sizeof(all_info_gen5));
		if (ret)
			return ret;
		all_info_gen5.firmware_version =
			le32toh(all_info_gen5.firmware_version);
		all_info_gen5.flash_size = le32toh(all_info_gen5.flash_size);
		all_info_gen5.device_id = le16toh(all_info_gen5.device_id);
	} else if (dev->gen == SWITCHTEC_GEN6) {
		subcmd = MRPC_PART_INFO_GET_ALL_INFO_GEN6;
		ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd,
				    sizeof(subcmd), &all_info_gen6,
				    sizeof(all_info_gen6));
		if (ret)
			return ret;
		all_info_gen6.firmware_version =
			le32toh(all_info_gen6.firmware_version);
		all_info_gen6.flash_size = le32toh(all_info_gen6.flash_size);
		all_info_gen6.device_id = le16toh(all_info_gen6.device_id);
	}

	for (i = 0; i < nr_info; i++) {
		struct switchtec_fw_image_info *inf = &info[i];
		ret = 0;

		inf->gen = dev->gen;
		inf->type = switchtec_fw_id_to_type(inf);
		inf->active = false;
		inf->running = false;
		inf->valid = false;

		switch (info->gen) {
		case SWITCHTEC_GEN3:
			ret = switchtec_fw_part_info_gen3(dev, inf);
			break;
		case SWITCHTEC_GEN4:
			ret = switchtec_fw_part_info_gen4(dev, inf,
							  &all_info_gen4);
			break;
		case SWITCHTEC_GEN5:
			ret = switchtec_fw_part_info_gen5(dev, inf,
							  &all_info_gen5);
			break;
		case SWITCHTEC_GEN6:
			ret = switchtec_fw_part_info_gen6(dev, inf,
							  &all_info_gen6);
			break;
		default:
			errno = EINVAL;
			return -1;
		}

		if (ret < 0)
			return ret;

		if (ret) {
			inf->version[0] = 0;
			inf->image_crc = 0xFFFFFFFF;
			inf->metadata = NULL;
		}
	}

	return nr_info;
}

/**
 * @brief Return the firmware image information using supported metadata MRPC commands
 * for the gen6 BL2 phase.
 * @param[in]  dev	Switchtec device handle
 * @return pointer to switchtec_fw_image_info struct on success, NULL on failure
 */
struct switchtec_fw_image_info *switchtec_fw_part_data_bl2(struct switchtec_dev *dev)
{
	struct switchtec_fw_image_info *inf;
	struct switchtec_fw_image_info *head;
	int ret;

	struct switchtec_fw_metadata_gen6 *metadata;

	struct {
		uint8_t subcmd;
		uint8_t part_id;
	} subcmd = {
		.subcmd = MRPC_PART_INFO_GET_METADATA_GEN6,
	};
	inf = malloc(sizeof(*inf));
	if (!inf)
		return NULL;
	memset(inf, 0, sizeof(*inf));
	head = inf;

	for (int i = 0; i <= 9; i++) {
		metadata = malloc(sizeof(*metadata));
		if (!metadata)
			goto err_free_list;
		subcmd.part_id = i;
		ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd, sizeof(subcmd),
				metadata, sizeof(*metadata));
		if (ret) {
			free(metadata);
			goto err_free_list;
		}
		version_to_string(le32toh(metadata->version), inf->version,
				sizeof(inf->version));
		inf->metadata = metadata;
		inf->next = malloc(sizeof(*inf));
		if (!inf->next)
			goto err_free_list;
		memset(inf->next, 0, sizeof(*inf));
		inf = inf->next;
	}
	return head;

err_free_list:
	switchtec_fw_image_info_free(head);
	return NULL;
}

int switchtec_get_device_id_bl2(struct switchtec_dev *dev,
			        unsigned short *device_id)
{
	int ret;
	uint8_t subcmd = MRPC_PART_INFO_GET_ALL_INFO;
	struct switchtec_flash_info_gen4 all_info;
	struct switchtec_flash_info_gen5 all_info_gen5;
	struct switchtec_flash_info_gen6 all_info_gen6;

	if (dev->gen != SWITCHTEC_GEN_UNKNOWN)
		return -EINVAL;

	ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd,
			    sizeof(subcmd), &all_info,
			    sizeof(all_info));
	if (!ret) {
		*device_id = le16toh(all_info.device_id);
	} else if (ret == ERR_SUBCMD_INVALID) {
		subcmd = MRPC_PART_INFO_GET_ALL_INFO_GEN5;
		ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd,
				    sizeof(subcmd), &all_info_gen5,
				    sizeof(all_info_gen5));
		if (!ret)
			*device_id = le16toh(all_info_gen5.device_id);
	}

	if (ret == ERR_SUBCMD_INVALID) {
		subcmd = MRPC_PART_INFO_GET_ALL_INFO_GEN6;
		ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd,
				    sizeof(subcmd), &all_info_gen6,
				    sizeof(all_info_gen6));
		if (!ret)
			*device_id = le16toh(all_info_gen6.device_id);
	}

	return ret;
}

uint32_t switchtec_spi_flash_get_size(struct switchtec_dev *dev)
{
	struct switchtec_flash_info_gen6 info;
	uint8_t subcmd = MRPC_PART_INFO_GET_ALL_INFO_GEN6;
	uint32_t size;
	int ret;

	if (!switchtec_is_gen6(dev))
		return SWITCHTEC_SPI_FLASH_SIZE;

	/* Only the fields up to and including flash_size are needed */
	ret = switchtec_cmd(dev, MRPC_PART_INFO, &subcmd, sizeof(subcmd),
			    &info, sizeof(info.firmware_version) +
			    sizeof(info.flash_size));
	if (ret)
		return SWITCHTEC_SPI_FLASH_SIZE;

	size = le32toh(info.flash_size);
	if (!size)
		return SWITCHTEC_SPI_FLASH_SIZE;

	return size;
}

static long multicfg_subcmd(struct switchtec_dev *dev, uint32_t subcmd,
			    uint8_t index)
{
	int ret;
	uint32_t result;

	subcmd |= index << 8;
	subcmd = htole32(subcmd);

	ret = switchtec_cmd(dev, MRPC_MULTI_CFG, &subcmd, sizeof(subcmd),
			    &result, sizeof(result));
	if (ret)
		return -1;

	return result;
}

static int get_multicfg(struct switchtec_dev *dev,
			struct switchtec_fw_image_info *info,
			int *nr_mult)
{
	int ret;
	int i;

	ret = multicfg_subcmd(dev, MRPC_MULTI_CFG_SUPPORTED, 0);
	if (ret < 0)
		return ret;

	if (!ret) {
		*nr_mult = 0;
		return 0;
	}

	ret = multicfg_subcmd(dev, MRPC_MULTI_CFG_COUNT, 0);
	if (ret < 0)
		return ret;

	if (*nr_mult > ret)
		*nr_mult = ret;

	for (i = 0; i < *nr_mult; i++) {
		info[i].part_addr = multicfg_subcmd(dev,
						    MRPC_MULTI_CFG_START_ADDR,
						    i);
		info[i].part_len = multicfg_subcmd(dev,
						   MRPC_MULTI_CFG_LENGTH, i);
		strcpy(info[i].version, "");
		info[i].image_crc = 0;
		info[i].active = 0;
	}

	ret = multicfg_subcmd(dev, MRPC_MULTI_CFG_ACTIVE, 0);
	if (ret < 0)
		return ret;

	if (ret < *nr_mult)
		info[ret].active = 1;

	return 0;
}

static const enum switchtec_fw_image_part_id_gen3
switchtec_fw_partitions_gen3[] = {
	SWITCHTEC_FW_PART_ID_G3_BOOT,
	SWITCHTEC_FW_PART_ID_G3_MAP0,
	SWITCHTEC_FW_PART_ID_G3_MAP1,
	SWITCHTEC_FW_PART_ID_G3_IMG0,
	SWITCHTEC_FW_PART_ID_G3_DAT0,
	SWITCHTEC_FW_PART_ID_G3_DAT1,
	SWITCHTEC_FW_PART_ID_G3_NVLOG,
	SWITCHTEC_FW_PART_ID_G3_IMG1,
};

static const enum switchtec_fw_image_part_id_gen4
switchtec_fw_partitions_gen4[] = {
	SWITCHTEC_FW_PART_ID_G4_MAP0,
	SWITCHTEC_FW_PART_ID_G4_MAP1,
	SWITCHTEC_FW_PART_ID_G4_KEY0,
	SWITCHTEC_FW_PART_ID_G4_KEY1,
	SWITCHTEC_FW_PART_ID_G4_BL20,
	SWITCHTEC_FW_PART_ID_G4_BL21,
	SWITCHTEC_FW_PART_ID_G4_CFG0,
	SWITCHTEC_FW_PART_ID_G4_CFG1,
	SWITCHTEC_FW_PART_ID_G4_IMG0,
	SWITCHTEC_FW_PART_ID_G4_IMG1,
	SWITCHTEC_FW_PART_ID_G4_NVLOG,
	SWITCHTEC_FW_PART_ID_G4_SEEPROM,
};

static const enum switchtec_fw_image_part_id_gen5
switchtec_fw_partitions_gen5[] = {
	SWITCHTEC_FW_PART_ID_G5_MAP0,
	SWITCHTEC_FW_PART_ID_G5_MAP1,
	SWITCHTEC_FW_PART_ID_G5_KEY0,
	SWITCHTEC_FW_PART_ID_G5_KEY1,
	SWITCHTEC_FW_PART_ID_G5_RIOT0,
	SWITCHTEC_FW_PART_ID_G5_RIOT1,
	SWITCHTEC_FW_PART_ID_G5_BL20,
	SWITCHTEC_FW_PART_ID_G5_BL21,
	SWITCHTEC_FW_PART_ID_G5_CFG0,
	SWITCHTEC_FW_PART_ID_G5_CFG1,
	SWITCHTEC_FW_PART_ID_G5_IMG0,
	SWITCHTEC_FW_PART_ID_G5_IMG1,
	SWITCHTEC_FW_PART_ID_G5_NVLOG,
	SWITCHTEC_FW_PART_ID_G5_SEEPROM,
};

static const enum switchtec_fw_image_part_id_gen6
switchtec_fw_partitions_gen6[] = {
	SWITCHTEC_FW_PART_ID_G6_MAP0,
	SWITCHTEC_FW_PART_ID_G6_MAP1,
	SWITCHTEC_FW_PART_ID_G6_KEY0,
	SWITCHTEC_FW_PART_ID_G6_KEY1,
	SWITCHTEC_FW_PART_ID_G6_BL20,
	SWITCHTEC_FW_PART_ID_G6_BL21,
	SWITCHTEC_FW_PART_ID_G6_CFG0,
	SWITCHTEC_FW_PART_ID_G6_CFG1,
	SWITCHTEC_FW_PART_ID_G6_IMG0,
	SWITCHTEC_FW_PART_ID_G6_IMG1,
	SWITCHTEC_FW_PART_ID_G6_NVLOG,
	SWITCHTEC_FW_PART_ID_G6_CERT0,
	SWITCHTEC_FW_PART_ID_G6_CERT1,
	SWITCHTEC_FW_PART_ID_G6_DBG0,
	SWITCHTEC_FW_PART_ID_G6_DBG1,
	SWITCHTEC_FW_PART_ID_G6_SEEPROM,
};

static struct switchtec_fw_part_type *
switchtec_fw_type_ptr(struct switchtec_fw_part_summary *summary,
		      struct switchtec_fw_image_info *info)
{
	switch (info->type) {
	case SWITCHTEC_FW_TYPE_BOOT:	return &summary->boot;
	case SWITCHTEC_FW_TYPE_MAP:	return &summary->map;
	case SWITCHTEC_FW_TYPE_IMG:	return &summary->img;
	case SWITCHTEC_FW_TYPE_CFG:	return &summary->cfg;
	case SWITCHTEC_FW_TYPE_NVLOG:	return &summary->nvlog;
	case SWITCHTEC_FW_TYPE_SEEPROM: return &summary->seeprom;
	case SWITCHTEC_FW_TYPE_KEY:	return &summary->key;
	case SWITCHTEC_FW_TYPE_BL2:	return &summary->bl2;
	case SWITCHTEC_FW_TYPE_RIOT:	return &summary->riot;
	case SWITCHTEC_FW_TYPE_CERT:	return &summary->cert;
	case SWITCHTEC_FW_TYPE_DBG:	return &summary->dbg;
	default:			return NULL;
	}
}

/**
 * @brief Return firmware summary information structure for the flash
 *	partitfons in the device
 * @param[in]  dev	Switchtec device handle
 *	\p nr_info entries
 * @return pointer to the structure on success, NULL on error. Free the
 *	the structure with \ref switchtec_fw_part_summary_free.
 */
int switchtec_sms_fmc_version_get(struct switchtec_dev *dev, uint32_t *info)
{
	uint32_t cmd = htole32(MRPC_PART_INFO_GET_SMS_FMC_VERSION_GEN6);
	int ret;

	if (!dev || !info) {
		errno = EINVAL;
		return -1;
	}

	ret = switchtec_cmd(dev, MRPC_PART_INFO, &cmd, sizeof(cmd),
			    info, sizeof(*info));
	if (ret)
		return ret;

	*info = le32toh(*info);

	return 0;
}

struct switchtec_fw_part_summary *
switchtec_fw_part_summary(struct switchtec_dev *dev)
{
	struct switchtec_fw_part_summary *summary;
	struct switchtec_fw_image_info **infp;
	struct switchtec_fw_part_type *type;
	int nr_info, nr_mcfg = 16;
	size_t st_sz;
	int ret, i;

	switch (dev->gen) {
	case SWITCHTEC_GEN3:
		nr_info = ARRAY_SIZE(switchtec_fw_partitions_gen3);
		break;
	case SWITCHTEC_GEN4:
		nr_info = ARRAY_SIZE(switchtec_fw_partitions_gen4);
		break;
	case SWITCHTEC_GEN5:
		nr_info = ARRAY_SIZE(switchtec_fw_partitions_gen5);
		break;
	case SWITCHTEC_GEN6:
		nr_info = ARRAY_SIZE(switchtec_fw_partitions_gen6);
		break;
	default:
		errno = EINVAL;
		return NULL;
	}

	st_sz = sizeof(*summary) + sizeof(*summary->all) * (nr_info + nr_mcfg);

	summary = malloc(st_sz);
	if (!summary)
		return NULL;

	memset(summary, 0, st_sz);
	summary->nr_info = nr_info;

	switch (dev->gen) {
	case SWITCHTEC_GEN3:
		for (i = 0; i < nr_info; i++)
			summary->all[i].part_id =
				switchtec_fw_partitions_gen3[i];
		break;
	case SWITCHTEC_GEN4:
		for (i = 0; i < nr_info; i++)
			summary->all[i].part_id =
				switchtec_fw_partitions_gen4[i];
		break;
	case SWITCHTEC_GEN5:
		for (i = 0; i < nr_info; i++)
			summary->all[i].part_id =
				switchtec_fw_partitions_gen5[i];
		break;
	case SWITCHTEC_GEN6:
		for (i = 0; i < nr_info; i++)
			summary->all[i].part_id =
				switchtec_fw_partitions_gen6[i];
		break;
	default:
		errno = EINVAL;
		free(summary);
		return NULL;
	}

	ret = switchtec_fw_part_info(dev, nr_info, summary->all);
	if (ret != nr_info) {
		free(summary);
		return NULL;
	}

	ret = get_multicfg(dev, &summary->all[nr_info], &nr_mcfg);
	if (ret) {
		nr_mcfg = 0;
		errno = 0;
	}

	for (i = 0; i < nr_info; i++) {
		type = switchtec_fw_type_ptr(summary, &summary->all[i]);
		if (type == NULL) {
			free(summary);
			return NULL;
		}
		if (summary->all[i].active)
			type->active = &summary->all[i];
		else
			type->inactive = &summary->all[i];
	}

	infp = &summary->mult_cfg;
	for (; i < nr_info + nr_mcfg; i++) {
		*infp = &summary->all[i];
		infp = &summary->all[i].next;
	}

	return summary;
}

/**
 * @brief Free a firmware part summary data structure
 * @param[in]  summary	The data structure to free.
 */
void switchtec_fw_part_summary_free(struct switchtec_fw_part_summary *summary)
{
	int i;

	for (i = 0; i < summary->nr_info; i++)
		free(summary->all[i].metadata);

	free(summary);
}

/**
 * @brief Free a firmware image info data structure
 * @param[in]  inf	The data structure to free.
 */
void switchtec_fw_image_info_free(struct switchtec_fw_image_info *inf)
{
	struct switchtec_fw_image_info *tmp;
	while (1) {
		if (inf->metadata)
			free(inf->metadata);

		if (inf->next) {
			tmp = inf;
			inf = inf->next;
			free(tmp);
		} else {
			return;
		}
	}
}

/**
 * @brief Read a Switchtec device's flash data
 * @param[in]  dev	Switchtec device handle
 * @param[in]  addr	Address to read from
 * @param[in]  len	Number of bytes to read
 * @param[out] buf	Destination buffer to read the data to
 * @return 0 on success, error code on failure
 */
int switchtec_fw_read(struct switchtec_dev *dev, unsigned long addr,
		      size_t len, void *buf)
{
	int ret;
	struct {
		uint32_t addr;
		uint32_t length;
	} cmd;
	unsigned char *cbuf = buf;
	size_t read = 0;

	while (len) {
		size_t chunk_len = len;
		if (chunk_len > MRPC_MAX_DATA_LEN-8)
			chunk_len = MRPC_MAX_DATA_LEN-8;

		cmd.addr = htole32(addr);
		cmd.length = htole32(chunk_len);

		ret = switchtec_cmd(dev, MRPC_RD_FLASH, &cmd, sizeof(cmd),
				    cbuf, chunk_len);
		if (ret)
			return -1;

		addr += chunk_len;
		len -= chunk_len;
		read += chunk_len;
		cbuf += chunk_len;
	}

	return read;
}

/**
 * @brief Read a Switchtec device's flash data into a file
 * @param[in] dev	Switchtec device handle
 * @param[in] fd	File descriptor of the file to save the firmware
 *	data to
 * @param[in] addr	Address to read from
 * @param[in] len	Number of bytes to read
 * @param[in] progress_callback This function is called periodically to
 *	indicate the progress of the read. May be NULL.
 * @return 0 on success, error code on failure
 */
int switchtec_fw_read_fd(struct switchtec_dev *dev, int fd,
			 unsigned long addr, size_t len,
			 void (*progress_callback)(int cur, int tot))
{
	int ret;
	unsigned char buf[(MRPC_MAX_DATA_LEN-8)*4];
	size_t read = 0;
	size_t total_len = len;
	size_t total_wrote;
	ssize_t wrote;

	while (len) {
		size_t chunk_len = len;
		if (chunk_len > sizeof(buf))
			chunk_len = sizeof(buf);

		ret = switchtec_fw_read(dev, addr, chunk_len, buf);
		if (ret < 0)
			return ret;

		total_wrote = 0;
		while (total_wrote < ret) {
			wrote = write(fd, &buf[total_wrote],
				      ret - total_wrote);
			if (wrote < 0)
				return -1;
			total_wrote += wrote;
		}

		read += ret;
		addr += ret;
		len -= ret;

		if (progress_callback)
			progress_callback(read, total_len);
	}

	return read;
}

/**
 * @brief Read a Switchtec device's flash image body into a file
 * @param[in]  dev     Switchtec device handle
 * @param[in]  fd      File descriptor for image file to write
 * @param[in]  info    Partition information structure
 * @param[in]  progress_callback This function is called periodically to
 *     indicate the progress of the read. May be NULL.
 * @return number of bytes written on success, error code on failure
 */
int switchtec_fw_body_read_fd(struct switchtec_dev *dev, int fd,
			      struct switchtec_fw_image_info *info,
			      void (*progress_callback)(int cur, int tot))
{
	return switchtec_fw_read_fd(dev, fd,
				    info->part_addr + info->part_body_offset,
				    info->image_len, progress_callback);
}

static int switchtec_fw_img_write_hdr_gen3(int fd,
		struct switchtec_fw_image_info *info)
{
	struct switchtec_fw_footer_gen3 *ftr = info->metadata;
	struct switchtec_fw_image_header_gen3 hdr = {};

	memcpy(hdr.magic, ftr->magic, sizeof(hdr.magic));
	hdr.image_len = ftr->image_len;
	hdr.type = info->part_id;
	hdr.load_addr = ftr->load_addr;
	hdr.version = ftr->version;
	hdr.header_crc = ftr->header_crc;
	hdr.image_crc = ftr->image_crc;

	if (hdr.type == SWITCHTEC_FW_PART_ID_G3_MAP1)
		hdr.type = SWITCHTEC_FW_PART_ID_G3_MAP0;
	else if (hdr.type == SWITCHTEC_FW_PART_ID_G3_IMG1)
		hdr.type = SWITCHTEC_FW_PART_ID_G3_IMG0;
	else if (hdr.type == SWITCHTEC_FW_PART_ID_G3_DAT1)
		hdr.type = SWITCHTEC_FW_PART_ID_G3_DAT0;

	return write(fd, &hdr, sizeof(hdr));
}

static int switchtec_fw_img_write_hdr_gen4(int fd,
		struct switchtec_fw_image_info *info)
{
	int ret;
	struct switchtec_fw_metadata_gen4 *hdr = info->metadata;

	ret = write(fd, hdr, sizeof(*hdr));
	if (ret < 0)
		return ret;

	return lseek(fd, info->part_body_offset, SEEK_SET);
}

/**
 * @brief Write the header for a Switchtec firmware image file
 * @param[in]  fd	File descriptor for image file to write
 * @param[in]  info	Partition information structure
 * @return number of bytes written on success, error code on failure
 *
 * The offset of image body in the image file is greater than or equal to
 * the image header length. This function also repositions the read/write
 * file offset of fd to the offset of image body in the image file if
 * needed. This will facilitate the switchtec_fw_read_fd() function which
 * is usually called following this function to complete a firmware image
 * read.
 */
int switchtec_fw_img_write_hdr(int fd, struct switchtec_fw_image_info *info)
{
	switch (info->gen) {
	case SWITCHTEC_GEN3: return switchtec_fw_img_write_hdr_gen3(fd, info);
	case SWITCHTEC_GEN4:
	case SWITCHTEC_GEN5:
	case SWITCHTEC_GEN6: return switchtec_fw_img_write_hdr_gen4(fd, info);
	default:
		errno = EINVAL;
		return -1;
	}
}

struct switchtec_boot_ro {
	uint8_t subcmd;
	uint8_t set_get;
	uint8_t status;
	uint8_t reserved;
};

/**
 * @brief Check if the boot partition is marked as read-only
 * @param[in]  dev	Switchtec device handle
 * @return 1 if the partition is read-only, 0 if it's not or
 * 	a negative value if an error occurred
 */
int switchtec_fw_is_boot_ro(struct switchtec_dev *dev)
{
	struct switchtec_boot_ro subcmd = {
		.subcmd = MRPC_FWDNLD_BOOT_RO,
		.set_get = 0,
	};

	struct {
		uint8_t status;
		uint8_t reserved[3];
	} result;

	int ret;

	if (!switchtec_is_gen3(dev)) {
		errno = ENOTSUP;
		return -1;
	}

	ret = switchtec_cmd(dev, MRPC_FWDNLD, &subcmd, sizeof(subcmd),
			    &result, sizeof(result));

	if (ret == ERR_SUBCMD_INVALID) {
		errno = 0;
		return 0;
	}

	if (ret)
		return ret;

	return result.status;
}

/**
 * @brief Set or clear a boot partition's read-only flag
 * @param[in]  dev	Switchtec device handle
 * @param[in]  ro	Whether to set or clear the read-only flag
 * @return 0 on success, error code on failure
 */
int switchtec_fw_set_boot_ro(struct switchtec_dev *dev,
			     enum switchtec_fw_ro ro)
{
	struct switchtec_boot_ro subcmd = {
		.subcmd = MRPC_FWDNLD_BOOT_RO,
		.set_get = 1,
		.status = ro,
	};

	if (!switchtec_is_gen3(dev)) {
		errno = ENOTSUP;
		return -1;
	}

	return switchtec_cmd(dev, MRPC_FWDNLD, &subcmd, sizeof(subcmd),
			     NULL, 0);
}

/**@}*/
