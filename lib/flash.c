/*
 * Microsemi Switchtec(tm) PCIe Management Library
 * Copyright (c) 2026, Microsemi Corporation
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
 * @defgroup SPI-Flash
 * @brief Library to send read/write/erase MRPC commands to the SPI flash. 
 * 
 * Warning: These commands have direct access to low level firmware SPI 
 * opertions, they can cause device firmware booting issues and can possibly 
 * brick or corrupt the device if used incorrectly. Use only if you understand 
 * what you are doing. (See inc/switchtec/flash.h for more information).
 */

#include "switchtec_priv.h"
#include "switchtec/switchtec.h"
#include "switchtec/flash.h"
#include "switchtec/mrpc.h"
#include "switchtec/endian.h"

#include <string.h>
#include <errno.h>
#include <stdlib.h>

struct spi_flash_erase_in {
	uint8_t  sub_cmd;
	uint8_t  reserved[3];
	uint32_t spi_offset;
};

struct spi_flash_erase_out {
	uint32_t status;
	uint32_t flm_rc;
	uint32_t erased_start;
	uint32_t erased_end;
};

struct spi_flash_get_erase_size_in {
	uint8_t  sub_cmd;
	uint8_t  reserved[3];
	uint32_t spi_offset;
};

struct spi_flash_get_erase_size_out {
	uint32_t status;
	uint32_t erase_size;
};

struct spi_flash_read_in {
	uint8_t  sub_cmd;
	uint8_t  reserved[3];
	uint32_t spi_offset;
	uint32_t read_length;
};

struct spi_flash_write_in_hdr {
	uint8_t  sub_cmd;
	uint8_t  reserved[3];
	uint32_t spi_offset;
	uint32_t data_length;
};

struct spi_flash_write_out {
	uint32_t status;
	uint32_t flm_rc;
};

/* Compile-time guard against wire-layout drift relative to the firmware
 * structs.
 */
_Static_assert(sizeof(struct spi_flash_erase_in) == 8,
	      "spi_flash_erase_in must match firmware's 8-byte wire size");
_Static_assert(sizeof(struct spi_flash_erase_out) == 16,
	      "spi_flash_erase_out must match firmware's 16-byte wire size");
_Static_assert(sizeof(struct spi_flash_get_erase_size_in) == 8,
	      "spi_flash_get_erase_size_in must match firmware's 8-byte wire size");
_Static_assert(sizeof(struct spi_flash_get_erase_size_out) == 8,
	      "spi_flash_get_erase_size_out must match firmware's 8-byte wire size");
_Static_assert(sizeof(struct spi_flash_read_in) == 12,
	      "spi_flash_read_in must match firmware's 12-byte wire size");
_Static_assert(sizeof(struct spi_flash_write_in_hdr) == 12,
	      "spi_flash_write_in_hdr must match firmware's 12-byte wire size");
_Static_assert(sizeof(struct spi_flash_write_out) == 8,
	      "spi_flash_write_out must match firmware's 8-byte wire size");

int switchtec_spi_flash_erase_sector(struct switchtec_dev *dev,
				      uint32_t offset,
				      struct switchtec_spi_flash_erase_result *res)
{
	int ret;
	struct spi_flash_erase_in in = {
		.sub_cmd = SWITCHTEC_SPI_FLASH_ERASE_SECTOR,
		.spi_offset = htole32(offset),
	};
	struct spi_flash_erase_out out;

	ret = switchtec_cmd(dev, MRPC_SPI_FLASH_OP, &in, sizeof(in),
			    &out, sizeof(out));
	if (ret < 0)
		return ret;

	if (res) {
		res->status       = le32toh(out.status);
		res->flm_rc       = le32toh(out.flm_rc);
		res->erased_start = le32toh(out.erased_start);
		res->erased_end   = le32toh(out.erased_end);
	}

	return ret;
}

int switchtec_spi_flash_get_erase_size(struct switchtec_dev *dev,
					uint32_t offset,
					uint32_t *erase_size)
{
	int ret;
	struct spi_flash_get_erase_size_in in = {
		.sub_cmd = SWITCHTEC_SPI_FLASH_GET_ERASE_SIZE,
		.spi_offset = htole32(offset),
	};
	struct spi_flash_get_erase_size_out out;

	ret = switchtec_cmd(dev, MRPC_SPI_FLASH_OP, &in, sizeof(in),
			    &out, sizeof(out));
	if (ret < 0)
		return ret;

	if (erase_size)
		*erase_size = le32toh(out.erase_size);

	return ret;
}

int switchtec_spi_flash_read(struct switchtec_dev *dev, uint32_t offset,
			      size_t len, void *buf)
{
	int ret;
	struct spi_flash_read_in in;
	unsigned char *cbuf = buf;
	size_t total_read = 0;

	while (len) {
		size_t chunk_len = len;
		if (chunk_len > SWITCHTEC_SPI_FLASH_READ_MAX)
			chunk_len = SWITCHTEC_SPI_FLASH_READ_MAX;

		in.sub_cmd = SWITCHTEC_SPI_FLASH_READ;
		in.reserved[0] = in.reserved[1] = in.reserved[2] = 0;
		in.spi_offset = htole32(offset);
		in.read_length = htole32((uint32_t)chunk_len);

		ret = switchtec_cmd(dev, MRPC_SPI_FLASH_OP, &in, sizeof(in),
				    cbuf, chunk_len);
		if (ret)
			return -1;

		offset += chunk_len;
		len -= chunk_len;
		total_read += chunk_len;
		cbuf += chunk_len;
	}

	return (int)total_read;
}

/*
 * Write state shared by switchtec_spi_flash_write() and the write phase of
 * switchtec_spi_flash_download().
 *
 * If the flash is not in ECC mode, the offset and the length of each write
 * must be a multiple of SWITCHTEC_SPI_FLASH_WORD.
 *
 * In ECC mode the firmware stores the data in ECC words of
 * SWITCHTEC_SPI_FLASH_ECC_WORD bytes, so the offset and the length of each
 * write must be a multiple of that size. The offset must already be
 * aligned. If the total length is not, the last write is padded up to the
 * end of its ECC word with the bytes that are currently stored there, so
 * the padding leaves that part of the flash unchanged.
 */
struct spi_flash_writer {
	struct switchtec_dev *dev;
	uint64_t end;
	size_t chunk_max;
	size_t pad_len;
	unsigned char pad[SWITCHTEC_SPI_FLASH_ECC_WORD];
};

/*
 * The firmware reports the erase-sector size in data bytes. In ECC mode
 * every 32 bytes of the flash hold 24 data bytes, so the reported size is
 * 3/4 of a power-of-two sector size. That is the only case in which it is
 * a multiple of 3.
 */
static bool spi_flash_is_ecc(struct switchtec_dev *dev, uint32_t offset)
{
	uint32_t erase_size;

	if (switchtec_spi_flash_get_erase_size(dev, offset, &erase_size))
		return false;

	return erase_size && !(erase_size % 3);
}

static int spi_flash_writer_init(struct spi_flash_writer *w,
				 struct switchtec_dev *dev, uint32_t offset,
				 size_t len)
{
	w->dev = dev;
	w->end = (uint64_t)offset + len;
	w->chunk_max = SWITCHTEC_SPI_FLASH_WRITE_MAX;
	w->pad_len = 0;

	if (!spi_flash_is_ecc(dev, offset)) {
		if (offset % SWITCHTEC_SPI_FLASH_WORD ||
		    len % SWITCHTEC_SPI_FLASH_WORD) {
			errno = EINVAL;
			return -1;
		}
		return 0;
	}

	if (offset % SWITCHTEC_SPI_FLASH_ECC_WORD) {
		errno = EINVAL;
		return -1;
	}

	w->chunk_max = SWITCHTEC_SPI_FLASH_ECC_WRITE_MAX;
	if (len % SWITCHTEC_SPI_FLASH_ECC_WORD)
		w->pad_len = SWITCHTEC_SPI_FLASH_ECC_WORD -
			     len % SWITCHTEC_SPI_FLASH_ECC_WORD;

	return 0;
}

/* Read the bytes that pad the last write. Call this after any erase. */
static int spi_flash_writer_read_pad(struct spi_flash_writer *w)
{
	if (!w->pad_len)
		return 0;

	if (switchtec_spi_flash_read(w->dev, (uint32_t)w->end, w->pad_len,
				     w->pad) < 0)
		return -1;

	return 0;
}

static int spi_flash_writer_chunk(struct spi_flash_writer *w,
				  uint32_t offset, size_t len,
				  const void *buf)
{
	int ret;
	unsigned char wbuf[sizeof(struct spi_flash_write_in_hdr) +
			    SWITCHTEC_SPI_FLASH_WRITE_MAX];
	struct spi_flash_write_in_hdr *hdr =
		(struct spi_flash_write_in_hdr *)wbuf;
	struct spi_flash_write_out out;
	size_t data_len = len;

	memcpy(wbuf + sizeof(*hdr), buf, len);

	/*
	 * chunk_max is a multiple of the ECC word, so the last chunk has the
	 * same remainder as the total length and still fits in chunk_max
	 * after padding.
	 */
	if ((uint64_t)offset + len == w->end && w->pad_len) {
		memcpy(wbuf + sizeof(*hdr) + len, w->pad, w->pad_len);
		data_len += w->pad_len;
	}

	hdr->sub_cmd = SWITCHTEC_SPI_FLASH_WRITE;
	hdr->reserved[0] = hdr->reserved[1] = hdr->reserved[2] = 0;
	hdr->spi_offset = htole32(offset);
	hdr->data_length = htole32((uint32_t)data_len);

	ret = switchtec_cmd(w->dev, MRPC_SPI_FLASH_OP, wbuf,
			    sizeof(*hdr) + data_len, &out, sizeof(out));
	if (ret)
		return -1;

	return 0;
}

int switchtec_spi_flash_write(struct switchtec_dev *dev, uint32_t offset,
			       size_t len, const void *buf)
{
	struct spi_flash_writer w;
	const unsigned char *cbuf = buf;
	size_t total_wrote = 0;

	if (!len)
		return 0;

	if (spi_flash_writer_init(&w, dev, offset, len) ||
	    spi_flash_writer_read_pad(&w))
		return -1;

	while (len) {
		size_t chunk_len = len;

		if (chunk_len > w.chunk_max)
			chunk_len = w.chunk_max;

		if (spi_flash_writer_chunk(&w, offset, chunk_len, cbuf))
			return -1;

		offset += chunk_len;
		len -= chunk_len;
		total_wrote += chunk_len;
		cbuf += chunk_len;
	}

	return (int)total_wrote;
}

int switchtec_spi_flash_write_check(struct switchtec_dev *dev, uint32_t offset,
				     size_t len)
{
	struct spi_flash_writer w;

	return spi_flash_writer_init(&w, dev, offset, len);
}

int switchtec_spi_flash_download(struct switchtec_dev *dev, FILE *fimg,
				  uint32_t offset, size_t len,
				  bool erase, bool verify,
				  void (*erase_progress_callback)(int cur, int tot),
				  void (*write_progress_callback)(int cur, int tot),
				  void (*verify_progress_callback)(int cur, int tot))
{
	int ret;
	uint64_t range_end;	/* offset + len, as uint64_t to avoid
				 * uint32_t wraparound while checking it */
	uint32_t sector_size;
	uint64_t sector_start, sector_end_excl;
	uint32_t sector;
	int total_sectors, sectors_done;
	unsigned char *wbuf, *rbuf, *fbuf;
	size_t done;
	struct spi_flash_writer w;

	if (!len) {
		errno = EINVAL;
		return -1;
	}

	range_end = (uint64_t)offset + (uint64_t)len;
	if (range_end > switchtec_spi_flash_get_size(dev)) {
		errno = EINVAL;
		return -1;
	}

	/* Check the ECC alignment before anything is erased */
	if (spi_flash_writer_init(&w, dev, offset, len))
		return -1;

	/* Phase 1: Erase */
	if (erase) {
		ret = switchtec_spi_flash_get_erase_size(dev, offset,
							 &sector_size);
		if (ret)
			return ret;
		if (!sector_size) {
			errno = EIO;
			return -1;
		}

		sector_start = (uint64_t)offset -
			       ((uint64_t)offset % sector_size);
		/* Round (range_end - 1) up to the next sector boundary
		 * range_end is already known to be inside the flash
		 * above, and len is non-zero, so range_end - 1 cannot
		 * underflow.
		 */
		sector_end_excl = ((range_end - 1) / sector_size + 1) *
				   sector_size;

		total_sectors = (int)((sector_end_excl - sector_start) /
				      sector_size);
		sectors_done = 0;

		for (sector = (uint32_t)sector_start;
		     sector < sector_end_excl;
		     sector += sector_size) {
			ret = switchtec_spi_flash_erase_sector(dev, sector,
								NULL);
			if (ret)
				return ret;

			sectors_done++;
			if (erase_progress_callback)
				erase_progress_callback(sectors_done,
							 total_sectors);
		}
	}

	/* Phase 2: Write */
	if (spi_flash_writer_read_pad(&w))
		return -1;

	if (fseek(fimg, 0, SEEK_SET) != 0)
		return -1;

	wbuf = malloc(w.chunk_max);
	if (!wbuf)
		return -1;

	done = 0;
	while (done < len) {
		size_t chunk_len = len - done;

		if (chunk_len > w.chunk_max)
			chunk_len = w.chunk_max;

		if (fread(wbuf, 1, chunk_len, fimg) != chunk_len) {
			free(wbuf);
			return -1;
		}

		ret = spi_flash_writer_chunk(&w, offset + (uint32_t)done,
					     chunk_len, wbuf);
		if (ret) {
			free(wbuf);
			return -1;
		}

		done += chunk_len;
		if (write_progress_callback)
			write_progress_callback((int)done, (int)len);
	}
	free(wbuf);

	if (!verify)
		return 0;

	/* Phase 3: Read */
	if (fseek(fimg, 0, SEEK_SET) != 0)
		return -1;

	rbuf = malloc(SWITCHTEC_SPI_FLASH_READ_MAX);
	fbuf = malloc(SWITCHTEC_SPI_FLASH_READ_MAX);
	if (!rbuf || !fbuf) {
		free(rbuf);
		free(fbuf);
		return -1;
	}

	done = 0;
	while (done < len) {
		size_t chunk_len = len - done;
		if (chunk_len > SWITCHTEC_SPI_FLASH_READ_MAX)
			chunk_len = SWITCHTEC_SPI_FLASH_READ_MAX;

		if (fread(fbuf, 1, chunk_len, fimg) != chunk_len) {
			free(rbuf);
			free(fbuf);
			return -1;
		}

		ret = switchtec_spi_flash_read(dev, offset + (uint32_t)done,
					       chunk_len, rbuf);
		if (ret < 0) {
			free(rbuf);
			free(fbuf);
			return -1;
		}

		if (memcmp(rbuf, fbuf, chunk_len) != 0) {
			free(rbuf);
			free(fbuf);
			return SWITCHTEC_SPI_FLASH_VERIFY_MISMATCH;
		}

		done += chunk_len;
		if (verify_progress_callback)
			verify_progress_callback((int)done, (int)len);
	}

	free(rbuf);
	free(fbuf);
	return 0;
}