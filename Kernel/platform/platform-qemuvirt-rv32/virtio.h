/*
 * VirtIO MMIO definitions for QEMU virt RISC-V
 */

#ifndef _VIRTIO_H
#define _VIRTIO_H

#include <kernel.h>

/*
 * VirtIO MMIO register offsets
 */
#define VIRTIO_MMIO_MAGIC_VALUE		0x000
#define VIRTIO_MMIO_VERSION		0x004
#define VIRTIO_MMIO_DEVICE_ID		0x008
#define VIRTIO_MMIO_VENDOR_ID		0x00C
#define VIRTIO_MMIO_DEVICE_FEATURES	0x010
#define VIRTIO_MMIO_DEVICE_FEATURES_SEL	0x014
#define VIRTIO_MMIO_DRIVER_FEATURES	0x020
#define VIRTIO_MMIO_DRIVER_FEATURES_SEL	0x024
#define VIRTIO_MMIO_GUEST_PAGE_SIZE	0x028	/* Legacy only */
#define VIRTIO_MMIO_QUEUE_SEL		0x030
#define VIRTIO_MMIO_QUEUE_NUM_MAX	0x034
#define VIRTIO_MMIO_QUEUE_NUM		0x038
#define VIRTIO_MMIO_QUEUE_ALIGN		0x03C	/* Legacy only */
#define VIRTIO_MMIO_QUEUE_PFN		0x040	/* Legacy only */
#define VIRTIO_MMIO_QUEUE_READY		0x044	/* Modern only */
#define VIRTIO_MMIO_QUEUE_NOTIFY	0x050
#define VIRTIO_MMIO_INTERRUPT_STATUS	0x060
#define VIRTIO_MMIO_INTERRUPT_ACK	0x064
#define VIRTIO_MMIO_STATUS		0x070
#define VIRTIO_MMIO_QUEUE_DESC_LOW	0x080	/* Modern only */
#define VIRTIO_MMIO_QUEUE_DESC_HIGH	0x084	/* Modern only */
#define VIRTIO_MMIO_QUEUE_AVAIL_LOW	0x090	/* Modern only */
#define VIRTIO_MMIO_QUEUE_AVAIL_HIGH	0x094	/* Modern only */
#define VIRTIO_MMIO_QUEUE_USED_LOW	0x0A0	/* Modern only */
#define VIRTIO_MMIO_QUEUE_USED_HIGH	0x0A4	/* Modern only */
#define VIRTIO_MMIO_CONFIG		0x100

/* Magic value */
#define VIRTIO_MMIO_MAGIC		0x74726976	/* "virt" */

/* Device IDs */
#define VIRTIO_DEV_NET			1
#define VIRTIO_DEV_BLK			2
#define VIRTIO_DEV_CONSOLE		3
#define VIRTIO_DEV_RNG			4

/* Status bits */
#define VIRTIO_STATUS_ACKNOWLEDGE	1
#define VIRTIO_STATUS_DRIVER		2
#define VIRTIO_STATUS_DRIVER_OK		4
#define VIRTIO_STATUS_FEATURES_OK	8
#define VIRTIO_STATUS_FAILED		128

/* Feature bits */
#define VIRTIO_F_VERSION_1		(1UL << 32)	/* Modern virtio */

/* Interrupt status bits */
#define VIRTIO_INT_VRING		1
#define VIRTIO_INT_CONFIG		2

/*
 * VirtIO Ring (virtqueue) structures
 */

/* Descriptor flags */
#define VRING_DESC_F_NEXT		1	/* Buffer continues via next */
#define VRING_DESC_F_WRITE		2	/* Buffer is write-only (device writes) */
#define VRING_DESC_F_INDIRECT		4	/* Buffer contains descriptor list */

/* Descriptor entry */
struct vring_desc {
	uint64_t addr;		/* Buffer physical address */
	uint32_t len;		/* Buffer length */
	uint16_t flags;		/* Descriptor flags */
	uint16_t next;		/* Next descriptor if NEXT flag set */
} __attribute__((packed));

/* Available ring */
struct vring_avail {
	uint16_t flags;
	uint16_t idx;
	uint16_t ring[];
} __attribute__((packed));

/* Used ring element */
struct vring_used_elem {
	uint32_t id;		/* Descriptor chain head index */
	uint32_t len;		/* Bytes written by device */
} __attribute__((packed));

/* Used ring */
struct vring_used {
	uint16_t flags;
	uint16_t idx;
	struct vring_used_elem ring[];
} __attribute__((packed));

/*
 * VirtIO queue structure
 *
 * Legacy virtio memory layout:
 * - Descriptors at offset 0 (16 bytes each)
 * - Available ring follows (4 + 2*n bytes)
 * - Used ring at next page boundary (8 + 8*n bytes)
 */
#define VIRTQ_SIZE	16	/* Number of descriptors */

/* Calculate sizes for legacy layout */
#define VIRTQ_DESC_SIZE		(VIRTQ_SIZE * sizeof(struct vring_desc))	/* 256 */
#define VIRTQ_AVAIL_SIZE	(4 + VIRTQ_SIZE * 2 + 2)	/* 38 bytes */
#define VIRTQ_USED_SIZE		(4 + VIRTQ_SIZE * 8 + 2)	/* 134 bytes */
#define VIRTQ_AVAIL_END		(VIRTQ_DESC_SIZE + VIRTQ_AVAIL_SIZE)
#define VIRTQ_USED_OFFSET	4096	/* Used ring must be page-aligned for legacy */

struct virtq {
	/* Descriptor table at offset 0 */
	struct vring_desc desc[VIRTQ_SIZE];

	/* Available ring immediately follows descriptors */
	struct {
		uint16_t flags;
		uint16_t idx;
		uint16_t ring[VIRTQ_SIZE];
		uint16_t used_event;
	} avail;

	/* Padding to align used ring to 4096-byte boundary */
	uint8_t _pad[VIRTQ_USED_OFFSET - VIRTQ_DESC_SIZE - sizeof(struct { uint16_t f; uint16_t i; uint16_t r[VIRTQ_SIZE]; uint16_t e; })];

	/* Used ring at page boundary (offset 4096) */
	struct {
		uint16_t flags;
		uint16_t idx;
		struct vring_used_elem ring[VIRTQ_SIZE];
		uint16_t avail_event;
	} used;

	/* Driver state (not shared with device) */
	uint16_t free_head;
	uint16_t num_free;
	uint16_t last_used;
};

/*
 * VirtIO MMIO access helpers
 */
static inline uint32_t virtio_read32(uintptr_t base, uint32_t offset)
{
	return *(volatile uint32_t *)(base + offset);
}

static inline void virtio_write32(uintptr_t base, uint32_t offset, uint32_t val)
{
	*(volatile uint32_t *)(base + offset) = val;
}

/*
 * VirtIO block device request types
 */
#define VIRTIO_BLK_T_IN			0	/* Read */
#define VIRTIO_BLK_T_OUT		1	/* Write */
#define VIRTIO_BLK_T_FLUSH		4	/* Flush */
#define VIRTIO_BLK_T_GET_ID		8	/* Get device ID */

/* Block request status */
#define VIRTIO_BLK_S_OK			0
#define VIRTIO_BLK_S_IOERR		1
#define VIRTIO_BLK_S_UNSUPP		2

/* Block request header */
struct virtio_blk_req {
	uint32_t type;		/* Request type */
	uint32_t reserved;
	uint64_t sector;	/* Starting sector (512 bytes each) */
} __attribute__((packed));

/* Block device config (at VIRTIO_MMIO_CONFIG) */
struct virtio_blk_config {
	uint64_t capacity;	/* Size in 512-byte sectors */
	uint32_t size_max;
	uint32_t seg_max;
	struct {
		uint16_t cylinders;
		uint8_t heads;
		uint8_t sectors;
	} geometry;
	uint32_t blk_size;	/* Block size (usually 512) */
} __attribute__((packed));

/*
 * Function prototypes
 */
void virtio_blk_init(void);
void virtio_blk_interrupt(void);

#endif /* _VIRTIO_H */
