/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Sequential reads keep the DOS and Windows updaters within a small fixed buffer. */
#include "voxf.h"

#define UF2_MAGIC 0x0A324655UL
#define UF2_BASE  0x10000000UL
#define BANK_ADDR 0x10010000UL
#define VOX2_TAG  0x32584F56UL

typedef struct {
    uint32_t magic0, magic1, flags, address, length, number, count, family;
    uint32_t data[64];
    uint8_t padding[220];
    uint32_t end;
} Uf2Block;

typedef struct {
    uint32_t size, header;
    uint16_t blocks, app_blocks;
} Image;

static const char read_error[] = "Cannot read the complete firmware file.";
static const char invalid_uf2[] = "Invalid UF2. Use a complete SND2LPT RP2040 image.";
static const char wrong_chip[] = "Firmware architecture does not match detected MCU.";
static const char timeout[] = "LPT handshake timeout. Check the cable and repeat the update.";
static const char write_error[] = "Flash write failed. Keep the power on. Run FLASH again.";

static int read_block(Uf2Block *block, uint16_t index, uint16_t count) {
    return voxf_read(block, sizeof(*block)) && block->magic0 == UF2_MAGIC &&
           block->magic1 == 0x9E5D5157UL && block->end == 0x0AB16F30UL &&
           block->family == 0xE48BFF56UL && block->flags == 0x2000UL &&
           block->length == 256 && block->number == index && block->count == count;
}

/* Check every destination before entering the loader. Only the gap before the bank is valid. */
static const char *inspect(Image *image) {
    Uf2Block block;
    uint16_t i, j;
    uint32_t bank_bytes = 0xFFFFFFFFUL;
    uint32_t next = UF2_BASE;
    int gm = 0;
    image->blocks = image->app_blocks = 0;
    if (image->size < 4 || !voxf_rewind() || !voxf_read(&image->header, 4)) return read_error;
    if (image->header != UF2_MAGIC)
        return image->size <= 65536UL ? 0 : "Use a BIN up to 64 KiB or a full RP2040 UF2.";
    if (image->size > 8388608UL || (image->size & 511u)) return invalid_uf2;
    image->blocks = (uint16_t)(image->size >> 9);
    if (!voxf_rewind()) return read_error;
    for (i = 0; i < image->blocks; ++i) {
        if (!read_block(&block, i, image->blocks)) return invalid_uf2;
        if (i == 0 && (uint16_t)block.data[0] != 0xB500u) return invalid_uf2;
        if (block.address == BANK_ADDR && next < BANK_ADDR && i) next = BANK_ADDR;
        if (block.address != next || next >= UF2_BASE + 4194304UL) return invalid_uf2;
        if (next < BANK_ADDR) {
            ++image->app_blocks;
            for (j = 0; j < 64; j += 2) {
                if (block.data[j] == VOX2_TAG) bank_bytes = block.data[j + 1];
            }
        } else if (next == BANK_ADDR) {
            gm = block.data[0] == 0x42574D47UL; /* GMWB */
        }
        next += 256;
    }
    if (bank_bytes == 0xFFFFFFFFUL) return "Use a new SND2LPT UF2 with the bank updater.";
    if (bank_bytes < 4096UL || bank_bytes > 4194304UL - 65536UL ||
        (bank_bytes + 255u) / 256u != (uint32_t)(image->blocks - image->app_blocks))
        return invalid_uf2;
    /* The Roland bank ends with LA32. Only padding follows the tag. */
    if (!gm && ((bank_bytes & 3u) || block.data[((bank_bytes - 4u) & 255u) >> 2] != 0x3233414CUL))
        return invalid_uf2;
    return 0;
}

static const char *check_target(const Image *image, const uint8_t *info) {
    if ((info[0] ^ info[1] ^ info[2] ^ 0xA5u) != info[3] ||
        info[1] != (info[0] == VOXF_CH32 ? 6 : 7))
        return "Invalid device information from MCU.";
    if (image->blocks) return info[0] == VOXF_RP2040 ? 0 : wrong_chip;
    switch (info[0]) {
    case VOXF_CH32:
        if (image->size > 16384UL) return "Firmware exceeds the CH32V003 16 KiB limit.";
        if ((image->header & 0x7Fu) != 0x6Fu) return wrong_chip;
        break;
    case VOXF_PY32:
        if ((image->header >> 24) != 0x20u) return wrong_chip;
        break;
    case VOXF_RP2040:
        if ((uint16_t)image->header != 0xB500u) return wrong_chip;
        break;
    default:
        return "Unknown MCU.";
    }
    return 0;
}

static const char *send_page(VoxPacket *packet) {
    VoxReply reply;
    unsigned attempt;
    packet->command = VOXF_PAGE;
    for (attempt = 0; attempt < 3; ++attempt) {
        if (!voxf_exchange(packet, &reply)) return timeout;
        if (reply.bytes[0] == VOXF_OK) return 0;
        if (reply.bytes[0] != VOXF_CHECKSUM) break;
    }
    return write_error;
}

static const char *send_image(const Image *image, VoxPacket *p, uint8_t chip, int app_only) {
    uint16_t i, page_bytes = 1u << p->shift;
    uint16_t blocks = app_only ? image->app_blocks : image->blocks;
    uint16_t app_pages = 2u * image->app_blocks;
    uint16_t pages = blocks ? 2u * blocks : (uint16_t)((image->size + page_bytes - 1u) >> p->shift);
    uint16_t progress_mask = pages > 512 ? 255u : 7u;
    uint32_t left = image->size;
    Uf2Block block;
    VoxReply reply;
    if (!voxf_rewind()) return read_error;
    voxf_progress(chip, 0, pages);
    for (i = 0; i < pages; ++i) {
        const char *error;
        uint16_t j;
        p->page = i;
        if (blocks) {
            if (i == app_pages) {
                p->command = VOXF_BANK;
                p->page = pages - i;
                if (!voxf_exchange(p, &reply)) return timeout;
                if (reply.bytes[0] == VOXF_CAPACITY)
                    return "Flash too small or unknown. Roland needs 2 MiB. GM needs 4 MiB.";
                if (reply.bytes[0] != VOXF_OK) return "The loader rejected the sample bank.";
            }
            if (i >= app_pages) p->page = 512u + i - app_pages;
            if (!(i & 1u) && (!read_block(&block, i >> 1, image->blocks) ||
                block.address != UF2_BASE + ((uint32_t)p->page << 7))) return invalid_uf2;
            for (j = 0; j < 128; ++j) p->data[j] = ((uint8_t *)block.data)[(i & 1u) * 128u + j];
        } else {
            uint16_t n = left > page_bytes ? page_bytes : (uint16_t)left;
            if (!voxf_read(p->data, n)) return read_error;
            left -= n;
            for (j = n; j < page_bytes; ++j) p->data[j] = 0xFF;
        }
        error = send_page(p);
        if (error) return error;
        if (!((i + 1u) & progress_mask) || i + 1u == pages) voxf_progress(chip, i + 1u, pages);
    }
    p->command = VOXF_GO;
    if (!voxf_exchange(p, &reply)) return timeout;
    if (reply.bytes[0] == VOXF_VERIFY) return write_error;
    return reply.bytes[0] == VOXF_OK ? 0 : "Pages checked. No valid restart reply.";
}

const char *voxf_flash(uint32_t file_size) {
    Image image;
    VoxPacket packet = {0};
    VoxReply reply;
    const char *error;
    int upgraded = 0;
    image.size = file_size;
    error = inspect(&image);
    if (error) return error;
    for (;;) {
        int upgrade = 0;
        packet.command = VOXF_ENTER;
        if (!voxf_exchange(&packet, &reply)) return "Cannot start the loader. Stop playback and check the driver.";
        voxf_delay();
        packet.command = VOXF_CLEAR;
        if (!voxf_exchange(&packet, &reply)) error = timeout;
        voxf_delay();
        packet.command = VOXF_INFO;
        if (!error && !voxf_exchange(&packet, &reply)) error = "No LPT loader reply. Check port, cable and firmware.";
        if (!error) error = check_target(&image, reply.bytes);
        if (!error) {
            packet.shift = reply.bytes[1];
            /* A v1 board must start the new application before it can receive a bank. */
            upgrade = image.blocks > image.app_blocks && !(reply.bytes[2] & VOXF_BANKS);
            if (upgrade && upgraded) error = "The new bank loader did not start.";
            else error = send_image(&image, &packet, reply.bytes[0], upgrade);
        }
        packet.command = VOXF_END;
        voxf_exchange(&packet, &reply);
        if (error || !upgrade) return error;
        upgraded = 1;
        voxf_delay();
        voxf_delay();
        voxf_delay();
    }
}
