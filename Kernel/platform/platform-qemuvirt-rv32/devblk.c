/*
 * VirtIO Block device driver for QEMU virt RISC-V
 *
 * Implements FUZIX block device interface using VirtIO MMIO
 */

#include <kernel.h>
#include <kdata.h>
#include <printf.h>
#include "../../dev/blkdev.h"

#include "config.h"
#include "virtio.h"

/* VirtIO MMIO base addresses for QEMU virt */
#define VIRTIO_MMIO_BASE	0x10001000UL
#define VIRTIO_MMIO_SIZE	0x1000
#define VIRTIO_MMIO_COUNT	8

/* Maximum block devices */
#define MAX_VIRTIO_BLK		4

/* Block size */
#define VIRTIO_BLK_SECTOR	512

/*
 * Per-device state
 */
struct virtio_blk_dev {
	uintptr_t base;			/* MMIO base address */
	uint8_t irq;			/* IRQ number */
	uint64_t capacity;		/* Size in sectors */
	struct virtq *vq;		/* Virtqueue pointer (page-aligned) */
	/* Request state */
	struct virtio_blk_req req;	/* Request header */
	uint8_t status;			/* Status byte from device */
	volatile uint8_t done;		/* Completion flag */
};

static struct virtio_blk_dev blkdevs[MAX_VIRTIO_BLK];
static uint8_t num_blkdevs;

/* Page-aligned virtqueue memory for each device
 * Legacy virtio requires virtqueue to be page-aligned */
static struct virtq virtq_mem[MAX_VIRTIO_BLK] __attribute__((aligned(4096)));

/*
 * Memory barrier
 */
static inline void mb(void)
{
	asm volatile ("fence iorw, iorw" ::: "memory");
}

/*
 * Initialize a virtqueue
 */
static void virtq_init(struct virtq *vq)
{
	int i;

	memset(vq, 0, sizeof(*vq));

	/* Initialize free list */
	for (i = 0; i < VIRTQ_SIZE - 1; i++) {
		vq->desc[i].next = i + 1;
	}
	vq->desc[VIRTQ_SIZE - 1].next = 0xFFFF;
	vq->free_head = 0;
	vq->num_free = VIRTQ_SIZE;
	vq->last_used = 0;
}

/*
 * Allocate a descriptor from free list
 */
static int virtq_alloc_desc(struct virtq *vq)
{
	int idx;

	if (vq->num_free == 0)
		return -1;

	idx = vq->free_head;
	vq->free_head = vq->desc[idx].next;
	vq->num_free--;
	return idx;
}

/*
 * Free a descriptor back to free list
 */
static void virtq_free_desc(struct virtq *vq, int idx)
{
	vq->desc[idx].next = vq->free_head;
	vq->free_head = idx;
	vq->num_free++;
}

/*
 * Initialize a VirtIO MMIO device
 * Returns: device ID if valid, 0 if not present
 */
static uint32_t virtio_mmio_probe(uintptr_t base)
{
	uint32_t magic, version, devid;

	magic = virtio_read32(base, VIRTIO_MMIO_MAGIC_VALUE);
	if (magic != VIRTIO_MMIO_MAGIC)
		return 0;

	version = virtio_read32(base, VIRTIO_MMIO_VERSION);
	if (version != 1 && version != 2)
		return 0;

	devid = virtio_read32(base, VIRTIO_MMIO_DEVICE_ID);
	return devid;
}

/*
 * Initialize VirtIO block device
 */
static int virtio_blk_dev_init(struct virtio_blk_dev *dev, uintptr_t base, uint8_t irq)
{
	uint32_t status, queue_size;
	struct virtio_blk_config *cfg;

	dev->base = base;
	dev->irq = irq;

	/* Reset device */
	virtio_write32(base, VIRTIO_MMIO_STATUS, 0);
	mb();

	/* Acknowledge device */
	status = VIRTIO_STATUS_ACKNOWLEDGE;
	virtio_write32(base, VIRTIO_MMIO_STATUS, status);

	/* We know how to drive this device */
	status |= VIRTIO_STATUS_DRIVER;
	virtio_write32(base, VIRTIO_MMIO_STATUS, status);

	/* Read device features - we don't need any special features */
	virtio_write32(base, VIRTIO_MMIO_DEVICE_FEATURES_SEL, 0);
	(void)virtio_read32(base, VIRTIO_MMIO_DEVICE_FEATURES);

	/* We don't need any special features for basic operation */
	virtio_write32(base, VIRTIO_MMIO_DRIVER_FEATURES_SEL, 0);
	virtio_write32(base, VIRTIO_MMIO_DRIVER_FEATURES, 0);

	/* Legacy device: set guest page size */
	virtio_write32(base, VIRTIO_MMIO_GUEST_PAGE_SIZE, 4096);

	/* Features OK (for modern devices) */
	status |= VIRTIO_STATUS_FEATURES_OK;
	virtio_write32(base, VIRTIO_MMIO_STATUS, status);

	/* Set up queue 0 */
	virtio_write32(base, VIRTIO_MMIO_QUEUE_SEL, 0);
	queue_size = virtio_read32(base, VIRTIO_MMIO_QUEUE_NUM_MAX);
	if (queue_size == 0) {
		kprintf("virtio-blk: no queue available\n");
		virtio_write32(base, VIRTIO_MMIO_STATUS, VIRTIO_STATUS_FAILED);
		return -1;
	}
	if (queue_size > VIRTQ_SIZE)
		queue_size = VIRTQ_SIZE;

	/* Initialize our virtqueue (use page-aligned memory) */
	dev->vq = &virtq_mem[num_blkdevs];
	virtq_init(dev->vq);

	/* Configure queue */
	virtio_write32(base, VIRTIO_MMIO_QUEUE_NUM, queue_size);
	virtio_write32(base, VIRTIO_MMIO_QUEUE_ALIGN, 4096);

	/* Set queue page frame number (legacy interface) */
	virtio_write32(base, VIRTIO_MMIO_QUEUE_PFN,
		       (uint32_t)((uintptr_t)dev->vq) / 4096);

	/* Device is ready */
	status |= VIRTIO_STATUS_DRIVER_OK;
	virtio_write32(base, VIRTIO_MMIO_STATUS, status);

	/* Read device config */
	cfg = (struct virtio_blk_config *)(base + VIRTIO_MMIO_CONFIG);
	dev->capacity = cfg->capacity;

	kprintf("virtio-blk: %luMB at 0x%lx IRQ %d\n",
		(unsigned long)(dev->capacity / 2048),
		(unsigned long)base, irq);

	return 0;
}

/*
 * Submit a block request and wait for completion
 */
static int virtio_blk_request(struct virtio_blk_dev *dev,
			      uint32_t type, uint64_t sector,
			      void *buf, uint32_t len)
{
	struct virtq *vq = dev->vq;
	int head, d1, d2, d3;
	uint16_t avail_idx;

	/* Allocate 3 descriptors: header, data, status */
	head = d1 = virtq_alloc_desc(vq);
	if (d1 < 0)
		return -1;
	d2 = virtq_alloc_desc(vq);
	if (d2 < 0) {
		virtq_free_desc(vq, d1);
		return -1;
	}
	d3 = virtq_alloc_desc(vq);
	if (d3 < 0) {
		virtq_free_desc(vq, d1);
		virtq_free_desc(vq, d2);
		return -1;
	}

	/* Set up request header */
	dev->req.type = type;
	dev->req.reserved = 0;
	dev->req.sector = sector;
	dev->status = 0xFF;
	dev->done = 0;

	/* Descriptor 1: request header (device reads) */
	vq->desc[d1].addr = (uintptr_t)&dev->req;
	vq->desc[d1].len = sizeof(struct virtio_blk_req);
	vq->desc[d1].flags = VRING_DESC_F_NEXT;
	vq->desc[d1].next = d2;

	/* Descriptor 2: data buffer */
	vq->desc[d2].addr = (uintptr_t)buf;
	vq->desc[d2].len = len;
	vq->desc[d2].flags = VRING_DESC_F_NEXT;
	if (type == VIRTIO_BLK_T_IN)
		vq->desc[d2].flags |= VRING_DESC_F_WRITE;	/* Device writes to buffer */
	vq->desc[d2].next = d3;

	/* Descriptor 3: status byte (device writes) */
	vq->desc[d3].addr = (uintptr_t)&dev->status;
	vq->desc[d3].len = 1;
	vq->desc[d3].flags = VRING_DESC_F_WRITE;
	vq->desc[d3].next = 0;

	/* Add to available ring */
	mb();
	avail_idx = vq->avail.idx;
	vq->avail.ring[avail_idx % VIRTQ_SIZE] = head;
	mb();
	vq->avail.idx = avail_idx + 1;
	mb();

	/* Notify device */
	virtio_write32(dev->base, VIRTIO_MMIO_QUEUE_NOTIFY, 0);

	/* Wait for completion (polling) */
	while (!dev->done) {
		/* Check used ring */
		mb();
		if (vq->used.idx != vq->last_used) {
			dev->done = 1;
			vq->last_used++;
		}
	}

	/* Free descriptors */
	virtq_free_desc(vq, d1);
	virtq_free_desc(vq, d2);
	virtq_free_desc(vq, d3);

	/* Acknowledge interrupt */
	virtio_write32(dev->base, VIRTIO_MMIO_INTERRUPT_ACK,
		       virtio_read32(dev->base, VIRTIO_MMIO_INTERRUPT_STATUS));

	return (dev->status == VIRTIO_BLK_S_OK) ? 0 : -1;
}

/*
 * FUZIX blkdev transfer callback
 * Uses global blk_op structure
 */
static uint_fast8_t virtio_blk_transfer(void)
{
	struct virtio_blk_dev *dev;
	uint32_t type;
	uint16_t i;
	int ret;

	/* Get device from blkdev driver_data */
	if (blk_op.blkdev->driver_data >= num_blkdevs)
		return 0;

	dev = &blkdevs[blk_op.blkdev->driver_data];
	type = blk_op.is_read ? VIRTIO_BLK_T_IN : VIRTIO_BLK_T_OUT;

	/* Transfer each sector */
	for (i = 0; i < blk_op.nblock; i++) {
		ret = virtio_blk_request(dev, type,
					 blk_op.lba + i,
					 blk_op.addr + i * VIRTIO_BLK_SECTOR,
					 VIRTIO_BLK_SECTOR);
		if (ret != 0)
			return 0;
	}

	return 1;	/* Success */
}

/*
 * Initialize all VirtIO block devices
 */
void virtio_blk_init(void)
{
	uintptr_t base;
	uint8_t irq;
	uint32_t devid;
	int i;
	blkdev_t *blk;

	num_blkdevs = 0;

	/* Scan all VirtIO MMIO slots */
	for (i = 0; i < VIRTIO_MMIO_COUNT && num_blkdevs < MAX_VIRTIO_BLK; i++) {
		base = VIRTIO_MMIO_BASE + i * VIRTIO_MMIO_SIZE;
		irq = i + 1;	/* IRQs start at 1 for QEMU virt */

		devid = virtio_mmio_probe(base);
		if (devid == VIRTIO_DEV_BLK) {
			if (virtio_blk_dev_init(&blkdevs[num_blkdevs], base, irq) == 0) {
				/* Register with FUZIX blkdev layer */
				blk = blkdev_alloc();
				if (blk) {
					blk->driver_data = num_blkdevs;
					blk->transfer = virtio_blk_transfer;
					blk->flush = NULL;
					blk->drive_lba_count = blkdevs[num_blkdevs].capacity;
					blkdev_scan(blk, 0);
				}
				num_blkdevs++;
			}
		}
	}

	if (num_blkdevs == 0) {
		kprintf("virtio-blk: no devices found\n");
	}
}

/*
 * Handle VirtIO block interrupt
 */
void virtio_blk_interrupt(void)
{
	int i;
	struct virtio_blk_dev *dev;
	uint32_t status;

	for (i = 0; i < num_blkdevs; i++) {
		dev = &blkdevs[i];
		status = virtio_read32(dev->base, VIRTIO_MMIO_INTERRUPT_STATUS);
		if (status) {
			virtio_write32(dev->base, VIRTIO_MMIO_INTERRUPT_ACK, status);
			dev->done = 1;
		}
	}
}
